// The desktop client's end of the bridge. The page runs unchanged in a webview over the native game
// window; there is no wasm. aa_api.js (the same file as in the browser) is given a Module whose cwrap() returns the
// functions below instead of the wasm's exports, so every call and event of web/wasm/API.md means what it means there.
//
// The messages are strings: to the game a JSON array ["aa_set_config", "NAME", "1"]; from the game "<type>\n<json>".
// Nothing blocks, so the queries that must answer at once (getConfig, getBindings, getState...) answer from a mirror:
// the game sends all of it at the start (_boot) and what changes after that (_state, _config, _bindings, _teams,
// _cycle, _replay, _keys), and a call the page makes changes the mirror right away. Arguments can hold passwords and login
// tokens: they are never logged here.
//
// A replay's record file goes to the game as bytes (Module.__aaBytes, aa_api.js): on Windows through a WebView2 shared
// buffer the game makes for it (host_buffer, then aa_replay_bytes once it is written), elsewhere as base64 in one
// message. Messages after it wait until it is sent, so the game sees every call in the page's order.
import type { EmscriptenModule } from "../types";
import { desktopCanPlay } from "./desktopAddress";
import { hostKeyNow } from "../../keyboard";
import { masterNote, type MasterListener, type MasterServer } from "./interface";
import type { CommunityServer } from "../../platform/communityList";
import { heldRoundEvent } from "../../platform/heldModel";
import { heldSeen } from "../../platform/heldGame";
import { HeldValues } from "../holds";

interface ConfigItem {
  name: string;
  value: string;
  savable: boolean;
  writable: boolean;
  saved?: string; // held: the value user.cfg keeps (the game's holds, the replay's and the scene's too)
}

interface Binding {
  keysym: number;
  keyName: string;
  action: string;
  player: number;
}

interface SharedBufferEvent {
  getBuffer(): ArrayBuffer;
  additionalData: unknown;
}

interface WebviewBridge {
  postMessage(message: string): void;
  addEventListener(type: "message", fn: (e: { data: unknown }) => void): void;
  addEventListener(type: "sharedbufferreceived", fn: (e: SharedBufferEvent) => void): void;
  releaseBuffer?(buffer: ArrayBuffer): void;
}

// a record file as base64 (one message where there are no shared buffers)
function base64(data: Uint8Array): string {
  let text = "";
  for (let i = 0; i < data.length; i += 0x8000) text += String.fromCharCode(...data.subarray(i, i + 0x8000));
  return btoa(text);
}

function bridge(): WebviewBridge {
  return (window as unknown as { chrome: { webview: WebviewBridge } }).chrome.webview;
}

const IN_SESSION = /^(connecting|syncing|playing|fetching|local)$/;
const IN_GAME = /^(syncing|playing|fetching|local)$/;

export function startDesktop(module: EmscriptenModule): void {
  const webview = bridge();
  // for the stylesheets: the parts that move a borderless window (shell.css)
  document.documentElement.dataset.desktop = "";
  // what goes to the game, in order: a message, or a record file's bytes (which may wait for its shared buffer)
  type Out = string | { id: number; kind: "load" | "views" | "info"; data: Uint8Array };
  const out: Out[] = [];
  let sharedBuffers = false; // _caps: the game makes shared buffers
  let listsMaster = false; // _caps: the game takes the classic list from the page (host_master_list)
  let pingsMaster = false; // _caps: the game asks one server of the list again (host_master "ping host:port")
  let bufferFor = 0; // the bytes whose buffer the game is making
  const bytesWaiting = new Map<number, { kind: "load" | "views" | "info"; data: Uint8Array }>();
  const pump = () => {
    while (!bufferFor && out.length) {
      const x = out.shift()!;
      if (typeof x === "string") webview.postMessage(x);
      else if (sharedBuffers) {
        bufferFor = x.id;
        bytesWaiting.set(x.id, x);
        webview.postMessage(JSON.stringify(["host_buffer", x.id, x.data.length]));
      } else webview.postMessage(JSON.stringify(["aa_replay_b64", x.id, x.kind, base64(x.data)]));
    }
  };
  const send = (...args: unknown[]) => {
    out.push(JSON.stringify(args));
    pump();
  };
  // the shared buffer for bufferFor's bytes: written, given back, and the game reads it
  webview.addEventListener("sharedbufferreceived", (e) => {
    const id = Number((e.additionalData as { id?: number } | null)?.id);
    const job = bytesWaiting.get(id);
    const buffer = e.getBuffer();
    if (job && buffer.byteLength >= job.data.length) {
      new Uint8Array(buffer).set(job.data);
      webview.releaseBuffer?.(buffer);
      webview.postMessage(JSON.stringify(["aa_replay_bytes", id, job.kind, job.data.length]));
    } else webview.releaseBuffer?.(buffer);
    bytesWaiting.delete(id);
    if (bufferFor === id) bufferFor = 0;
    pump();
  });
  let nextBytes = 1;
  const infoWaiting = new Map<number, (json: string) => void>();
  (module as unknown as { __aaBytes(kind: "load" | "views" | "info", data: Uint8Array): number | Promise<string> }).__aaBytes = (kind, data) => {
    const id = nextBytes++;
    // a copy: the page may reuse its buffer before the bytes go
    out.push({ id, kind, data: data.slice() });
    if (kind === "load" || kind === "views") {
      pump();
      return 1;
    }
    const answer = new Promise<string>((resolve) => infoWaiting.set(id, resolve));
    pump();
    return answer;
  };

  let stateText = "{}";
  let state: { state?: string; netstate?: number; players?: unknown[] } = {};
  let cycleText = "null";
  let bindings: Binding[] = [];
  let actionsText = "[]";
  let votesText = "[]";
  let teamsText = "[]";
  // the replay as the game said it last (_replay), with what the page asked for since
  let replay: Record<string, unknown> | null = null;
  let replayText = "null";
  const replayPatch = (patch: Record<string, unknown>) => {
    if (!replay) return;
    replay = { ...replay, ...patch };
    replayText = JSON.stringify(replay);
  };
  const config = new Map<string, ConfigItem>();
  // the page's holds ("" the page, "profile" a settings profile) as the game stacks them (tConfItemBase::Hold), so the
  // export (the account sync's copy) and getConfig's `saved` answer before the game says; the game's own word (an
  // item's `saved` in _boot and _config) goes first, as it knows the replay's and the scene's holds too
  const holds = new HeldValues();
  let holdVersion = 0; // _boot: 2 when the game ends holds in any order and restores (aa_hold_version)
  const setLive = (key: string, value: string) => {
    const item = config.get(key);
    if (item) config.set(key, { ...item, value });
  };
  const savedOf = (item: ConfigItem) => item.saved ?? holds.saved(item.name);
  // a game start puts the page's held values back and ends their holds (gBrowserConnect, gBrowserStartLocal); a
  // profile's stay
  const endPageHolds = () => {
    for (const [key, value] of holds.releaseKind("", true)) setLive(key, value);
  };
  // the key names with the player's layout (gKeyLayout.h): from the boot, and again when the layout changes (_keys). Two
  // names with one number keep the first for the number
  const symOfCode = new Map<string, number>();
  const codeOfSym = new Map<number, string>();
  const setKeys = (keys: Array<[string, number]>) => {
    symOfCode.clear();
    codeOfSym.clear();
    for (const [code, sym] of keys) {
      symOfCode.set(code, sym);
      if (!codeOfSym.has(sym)) codeOfSym.set(sym, code);
    }
  };

  const setState = (text: string) => {
    stateText = text;
    state = JSON.parse(text);
  };
  const emit = (type: string, json: string) => (module as unknown as { __aaEmit?(t: string, j: string): void }).__aaEmit?.(type, json);
  const optimistic = (patch: Record<string, unknown>) => {
    state = { ...state, ...patch };
    stateText = JSON.stringify(state);
  };
  const applyConfig = (items: ConfigItem[]) => {
    for (const item of items) config.set(item.name, item);
  };
  const inGame = () => state.netstate === 2;

  // the functions aa_api.js takes from cwrap(): the wasm's exports by the same names
  const exports: Record<string, (...a: never[]) => unknown> = {
    aa_connect: (url: string, ice: string) => {
      if (IN_SESSION.test(state.state ?? "")) {
        emit("error", JSON.stringify({ text: "connect: refused (a session is running)" }));
        return 0;
      }
      if (!desktopCanPlay(url)) {
        emit("error", JSON.stringify({ text: "connect: refused (the desktop client plays over UDP; this address has no UDP path)" }));
        return 0;
      }
      send("aa_connect", url, ice);
      endPageHolds();
      optimistic({ state: "connecting", url, reason: "" });
      return 1;
    },
    aa_disconnect: () => send("aa_disconnect"),
    aa_start_local: () => {
      send("aa_start_local");
      endPageHolds();
      optimistic({ state: "local", url: "", reason: "" });
      return 1;
    },
    aa_stop_local: () => send("aa_stop_local"),
    aa_scene: (k: number) => {
      send("aa_scene", k);
      return 1;
    },
    aa_scene_stop: () => send("aa_scene_stop"),
    // replays (API.md "Replays"); replayLoad and replayInfo are __aaBytes. The answers that cannot wait for the game
    // (follow, camera, view) say yes: a camera the game cannot take stays as it was
    aa_replay_play: () => {
      send("aa_replay_play");
      replayPatch({ playing: true });
    },
    aa_replay_pause: () => {
      send("aa_replay_pause");
      replayPatch({ playing: false });
    },
    aa_replay_seek: (t: number) => {
      send("aa_replay_seek", t);
      const length = Number(replay?.length ?? 0);
      replayPatch({ time: Math.max(0, Math.min(length, t)), gameTime: Number(replay?.start ?? 0) + Math.max(0, Math.min(length, t)) });
    },
    aa_replay_speed: (x: number) => {
      send("aa_replay_speed", x);
      replayPatch({ speed: Math.max(1 / 16, Math.min(16, x)) });
    },
    aa_replay_step: (s: number) => {
      send("aa_replay_step", s);
      const length = Number(replay?.length ?? 0);
      const t = Math.max(0, Math.min(length, Number(replay?.time ?? 0) + s));
      replayPatch({ playing: false, time: t, gameTime: Number(replay?.start ?? 0) + t });
    },
    aa_replay_state: () => replayText,
    aa_replay_follow: (id: number) => {
      send("aa_replay_follow", id);
      replayPatch({ follow: id });
      return 1;
    },
    aa_replay_camera: (what: string) => {
      send("aa_replay_camera", what);
      return 1;
    },
    aa_replay_close: () => {
      send("aa_replay_close");
      replay = null;
      replayText = "null";
    },
    aa_replay_view: (spec: string) => {
      send("aa_replay_view", spec);
      return 1;
    },
    aa_replay_fly: (hasMove: number, forward: number, right: number, up: number, yaw: number, pitch: number, fast: number) =>
      send("aa_replay_fly", hasMove, forward, right, up, yaw, pitch, fast),
    aa_replay_glance: (key: number, down: number) => {
      send("aa_replay_glance", key, down);
      return 1;
    },
    // the round being recorded as it is now: it comes back as a recordRound event (running true)
    aa_record_flush: () => send("aa_record_flush"),
    aa_get_state: () => stateText,
    aa_get_players: () => JSON.stringify(state.players ?? []),
    aa_get_cycle: () => cycleText,
    // the lag lens: the game answers host_lag_ring (interface.ts hostLagRing); no mirror
    aa_get_lag_ring: () => "null",
    aa_turn: (dir: number, count: number) => {
      send("aa_turn", dir, count);
      return count;
    },
    aa_brake: (on: number) => {
      send("aa_brake", on);
      return 1;
    },
    aa_chat: (text: string) => {
      if (!inGame()) {
        emit("error", JSON.stringify({ text: "chat: not in a game" }));
        return 0;
      }
      send("aa_chat", text);
      return 1;
    },
    aa_set_chatting: (on: number) => send("aa_set_chatting", on),
    aa_set_chat_utf8: (on: number) => send("aa_set_chat_utf8", on),
    aa_set_page_scores: (on: number) => send("aa_set_page_scores", on),
    aa_console: (line: string) => {
      send("aa_console", line);
      return line ? 1 : 0;
    },
    aa_get_config: (name: string) => {
      const item = config.get(name.toUpperCase());
      return item ? JSON.stringify({ ...item, saved: savedOf(item), requiredLevel: "Owner" }) : "null";
    },
    aa_set_config: (name: string, value: string) => {
      const key = name.toUpperCase();
      const item = config.get(key);
      if (!item) {
        emit("error", JSON.stringify({ text: "setConfig: unknown item " + key }));
        return 0;
      }
      config.set(key, { ...item, value });
      send("aa_set_config", key, value);
      return 1;
    },
    aa_list_config: (prefix: string) => {
      const start = prefix.toUpperCase();
      return JSON.stringify(Array.from(config.values()).filter((i) => i.name.startsWith(start)));
    },
    aa_save_config: () => send("aa_save_config"),
    // an older game does not know these: it ignores them (and saves what the page set, as before)
    aa_hold_config: (name: string, kind?: string) => {
      const key = name.toUpperCase();
      const item = config.get(key);
      if (!item) return 0;
      const k = kind === "profile" ? "profile" : "";
      holds.hold(key, k, item.value);
      send("aa_hold_config", key, k);
      return 1;
    },
    // restore: an older game (holdVersion 0) ignores it, and aa_api.js's restoreConfig set the value itself
    aa_release_config: (name: string, kind?: string, restore?: number) => {
      const key = name.toUpperCase();
      const k = kind === "profile" ? "profile" : "";
      const back = holds.release(key, k, !!restore && holdVersion >= 2);
      if (back !== null) setLive(key, back);
      send("aa_release_config", key, k, restore ? 1 : 0);
    },
    aa_restore_holds: (kind: string) => {
      const k = kind === "profile" ? "profile" : "";
      for (const [key, value] of holds.releaseKind(k, true)) setLive(key, value);
      send("aa_restore_holds", k);
    },
    aa_hold_version: () => holdVersion,
    aa_get_bindings: () => JSON.stringify(bindings),
    aa_get_actions: () => actionsText,
    aa_set_binding: (action: string, player: number, sym: number) => {
      bindings = bindings.filter((b) => b.keysym !== sym);
      bindings.push({ keysym: sym, keyName: codeOfSym.get(sym) ?? String(sym), action, player });
      send("aa_set_binding", action, player, sym);
      return 1;
    },
    aa_unbind: (sym: number) => {
      bindings = bindings.filter((b) => b.keysym !== sym);
      send("aa_unbind", sym);
      return 1;
    },
    aa_keysym_from_code: (code: string) => symOfCode.get(code) ?? 0,
    aa_code_from_keysym: (sym: number) => codeOfSym.get(sym) ?? "",
    aa_get_votes: () => votesText,
    aa_vote: (id: number, accept: number) => {
      send("aa_vote", id, accept);
      return 1;
    },
    aa_get_teams: () => teamsText,
    aa_join_team: (id: number) => {
      send("aa_join_team", id);
      return inGame() ? 1 : 0;
    },
    aa_create_team: () => {
      send("aa_create_team");
      return inGame() ? 1 : 0;
    },
    aa_set_spectating: (on: number) => {
      send("aa_set_spectating", on);
      return 1;
    },
    aa_login: (id: string) => {
      send("aa_login", id);
      return inGame() ? 1 : 0;
    },
    aa_auth: (name: string, password: string) => {
      send("aa_auth", name, password);
      return 1;
    },
    aa_auth_cancel: () => {
      send("aa_auth_cancel");
      return 1;
    },
    aa_auth_keep: (name: string, password: string, keep: number) => {
      send("aa_auth_keep", name, password, keep);
      return 1;
    },
    aa_auth_stored: () => {
      send("aa_auth_stored");
      return 1;
    },
    aa_forget_logins: () => {
      send("aa_forget_logins");
      return 1;
    },
    aa_platform_login: (token: string) => {
      send("aa_platform_login", token);
      return token ? 1 : 0;
    },
    // user.cfg's shape, from the mirror: what the game would write, minus what it keeps only in the file
    aa_export_config: () => {
      let text = "";
      for (const item of config.values()) if (item.savable) text += item.name + " " + (savedOf(item) ?? item.value) + "\n";
      for (const b of bindings) text += "KEYBOARD " + b.keysym + " PLAYER_BIND " + b.action + " " + b.player + "\n";
      return text;
    },
    aa_import_config: (text: string) => {
      send("aa_import_config", text);
      return text ? 1 : 0;
    }
  };
  (module as unknown as { cwrap(name: string): unknown }).cwrap = (name: string) => exports[name] ?? (() => 0);
  // aa_api.js calls recordFlush only where the export is there (an older wasm build has none)
  (module as unknown as { _aa_record_flush: unknown })._aa_record_flush = exports.aa_record_flush;
  // sound is the game's own: nothing to unlock
  (module as unknown as { __aaAudio: unknown }).__aaAudio = { context: { state: "running" }, unlock() {} };

  // ---- the keys: who has them -------------------------------------------------------------------------------------

  // what the browser's client asks before it takes a key (sdl_shim.cpp TextFieldFocused)
  const pageWantsKeys = (): boolean => {
    const element = document.activeElement as HTMLElement | null;
    // a click on a part of a sheet that takes no focus (its text, a gap between rows) leaves the focus on the body:
    // the sheet is still open, and the keys and the mouse stay with it
    if (!element || element === document.body) return openSheet() || pressedPanel();
    if (element.isContentEditable) return true;
    if (/^(INPUT|TEXTAREA|SELECT)$/.test(element.tagName)) return true;
    return !!element.closest?.('[data-aa-keys="page"]') || openSheet() || pressedPanel();
  };
  // a sheet that takes the keys (data-aa-keys), or any modal panel the page opens (aria-modal: the Profile, its sign-in,
  // Friends, Settings), also one opened from a choice for the mouse while the game kept the keys (the team step's sign-in)
  const openSheet = (): boolean => {
    for (const sheet of document.querySelectorAll<HTMLElement>('[data-aa-keys="page"], [aria-modal="true"]')) if (sheet.getClientRects().length > 0) return true;
    return false;
  };
  // Any panel the player pressed in (the Profile's sign-in, a dialog, a sheet that is not marked): the keys and the mouse
  // stay with the page while it is open, whatever has the focus. Only a press on the game itself (the page's empty
  // ground: html, body, the root, the game frame's layers) gives them back. A choice for the mouse over the game
  // ([data-aa-pointer], the team step) never takes the keys
  let panel: HTMLElement | null = null;
  const GROUND = new Set(["HTML", "BODY"]);
  const panelOf = (target: EventTarget | null): HTMLElement | null => {
    let el = target instanceof HTMLElement ? target : null;
    if (!el || el.closest('[data-aa-pointer="page"]')) return null;
    // the outermost element under the press that is not a full-screen layer
    let found: HTMLElement | null = null;
    for (; el && !GROUND.has(el.tagName) && el.id !== "root"; el = el.parentElement) {
      const r = el.getBoundingClientRect();
      if (r.width < window.innerWidth * 0.98 || r.height < window.innerHeight * 0.98) found = el;
    }
    return found;
  };
  const pressedPanel = (): boolean => {
    if (panel && (!panel.isConnected || panel.getClientRects().length === 0)) panel = null;
    return !!panel;
  };
  document.addEventListener("pointerdown", (e) => {
    // with the mouse only (the team step) the game has the keys: a press there gives the page none
    panel = keysSaid ? panelOf(e.target) : null;
    window.setTimeout(sayKeys, 0);
  }, true);
  let keysSaid = false;
  // what the page holds over a running game without the keys: 2 a choice for the mouse ([data-aa-pointer="page"], the
  // team bar: the game keeps the keys), 1 a screen ([data-aa-show="page"], the login at a join), 0 nothing. The game
  // shows the page for them (gBrowserDesktop.cpp host_show)
  let showSaid = 0;
  const shown = (selector: string): boolean => {
    for (const el of document.querySelectorAll<HTMLElement>(selector)) if (el.getClientRects().length > 0) return true;
    return false;
  };
  const sayKeys = () => {
    const show = shown('[data-aa-pointer="page"]') ? 2 : shown('[data-aa-show="page"]') ? 1 : 0;
    if (show !== showSaid) {
      showSaid = show;
      send("host_show", show);
    }
    const now = pageWantsKeys();
    if (now === keysSaid) return;
    keysSaid = now;
    send("host_keys", now ? 1 : 0);
  };
  document.addEventListener("focusin", () => {
    sayKeys();
    flushHeld();
  });
  window.addEventListener("keyup", (e) => {
    if (!e.isTrusted && e.target === window) {
      const sym = symOfCode.get(e.code);
      if (sym) send("host_key", sym, 0);
    }
  }, true);
  // whether the webview itself takes the page for hidden: a line for the tests
  document.addEventListener("visibilitychange", () => send("host_log", "visibility " + document.visibilityState));
  document.addEventListener("focusout", () => window.setTimeout(sayKeys, 0));
  // and again and again: while the game window has the system focus, focus() in the page fires no focusin (the Esc
  // menu's SETTINGS: the menu's focusout gives the keys to the game, then the sheet takes the focus unseen)
  window.setInterval(sayKeys, 150);
  // a hidden page's timers may run seldom: what shows over the game is said as the page changes
  let showQueued = false;
  new MutationObserver(() => {
    if (showQueued) return;
    showQueued = true;
    queueMicrotask(() => {
      showQueued = false;
      sayKeys();
    });
  }).observe(document.documentElement, { subtree: true, childList: true, attributes: true, attributeFilter: ["hidden", "class", "data-aa-pointer", "data-aa-show"] });

  // A key asked for a page element (the chat key, Esc): the game hands the keys over at once, but the element
  // comes a few ms later. What the player types in between waits here and goes to the element when it has the focus.
  let heldUntil = 0;
  let holdTimer = 0;
  let held: Array<{ key: string; code: string; shiftKey?: boolean; ctrlKey?: boolean; altKey?: boolean; metaKey?: boolean }> = [];
  const holdKeys = () => {
    heldUntil = performance.now() + 600;
    window.clearTimeout(holdTimer);
    holdTimer = window.setTimeout(() => {
      // nothing took the focus: the page closed something, the keys go back to the game
      heldUntil = 0;
      held = [];
      keysSaid = !pageWantsKeys();
      sayKeys();
    }, 600);
    // a fresh hold tells the game too, in case a message said the keys were back
  };
  // the element takes the focus in steps (a menu's first row after its frame): the keys wait for it to settle
  let settleTimer = 0;
  const flushHeld = () => {
    if (!heldUntil || !pageWantsKeys()) return;
    window.clearTimeout(settleTimer);
    settleTimer = window.setTimeout(replayHeld, 120);
  };
  const replayHeld = () => {
    if (!heldUntil || !pageWantsKeys()) return;
    heldUntil = 0;
    window.clearTimeout(holdTimer);
    const keys = held;
    held = [];
    const target = document.activeElement as HTMLElement;
    const textField = /^(INPUT|TEXTAREA)$/.test(target.tagName) || target.isContentEditable;
    for (const k of keys) {
      if (textField && k.key.length === 1 && !k.ctrlKey && !k.altKey && !k.metaKey) document.execCommand("insertText", false, k.key);
      else target.dispatchEvent(new KeyboardEvent("keydown", { ...k, bubbles: true, cancelable: true }));
    }
  };
  // Shift+Esc quits the game from anywhere, as it does in a game (gArmagetron.cpp, the boss key): the home screen, a
  // menu, an open panel. The game quits at once there too, so no question here
  window.addEventListener(
    "keydown",
    (e) => {
      if (!e.isTrusted || e.key !== "Escape" || !e.shiftKey || e.ctrlKey || e.altKey || e.metaKey) return;
      e.preventDefault();
      e.stopImmediatePropagation();
      send("host_quit");
    },
    true
  );
  window.addEventListener(
    "keydown",
    (e) => {
      // a key the page itself presses for the game (Training's pause): the game has no window listener here
      if (!e.isTrusted && e.target === window) {
        const sym = symOfCode.get(e.code);
        if (sym) send("host_key", sym, 1);
        return;
      }
      // in a game a key that gets here while no field or sheet has the focus is on its way to one: the game gave up
      // the keys because the element was asked for (the message about it may still be behind this key)
      if (!e.isTrusted) return;
      if (!heldUntil && (pageWantsKeys() || !IN_GAME.test(state.state ?? ""))) return;
      if (!heldUntil) holdKeys();
      flushHeld();
      e.preventDefault();
      e.stopImmediatePropagation();
      held.push({ key: e.key, code: e.code, shiftKey: e.shiftKey, ctrlKey: e.ctrlKey, altKey: e.altKey, metaKey: e.metaKey });
    },
    true
  );

  // ---- messages from the game -------------------------------------------------------------------------------------

  webview.addEventListener("message", (e) => {
    const text = String(e.data);
    const at = text.indexOf("\n");
    const type = at < 0 ? text : text.slice(0, at);
    const json = at < 0 ? "{}" : text.slice(at + 1);
    switch (type) {
      case "_boot": {
        const boot = JSON.parse(json);
        setState(JSON.stringify(boot.state));
        applyConfig(boot.config);
        holdVersion = Number(boot.holdVersion) || 0;
        bindings = boot.bindings;
        actionsText = JSON.stringify(boot.actions);
        votesText = JSON.stringify(boot.votes);
        setKeys(boot.keys);
        module.onRuntimeInitialized?.();
        return;
      }
      case "_keys":
        setKeys(JSON.parse(json));
        return;
      case "_state":
        setState(json);
        return;
      case "_config":
        applyConfig(JSON.parse(json));
        return;
      case "_bindings":
        bindings = JSON.parse(json);
        return;
      case "_teams":
        teamsText = json;
        return;
      case "_cycle":
        cycleText = json;
        return;
      case "_caps":
        sharedBuffers = !!(JSON.parse(json) as { sharedBuffers?: boolean }).sharedBuffers;
        listsMaster = !!(JSON.parse(json) as { masterList?: boolean }).masterList;
        pingsMaster = !!(JSON.parse(json) as { masterPing?: boolean }).masterPing;
        return;
      case "_replay":
        replay = JSON.parse(json);
        replayText = json;
        return;
      case "_replayInfo": {
        const { id, info } = JSON.parse(json) as { id: number; info: unknown };
        infoWaiting.get(id)?.(JSON.stringify(info));
        infoWaiting.delete(id);
        return;
      }
      case "_bufferFailed": {
        // no shared buffer: the bytes go as base64
        const id = Number((JSON.parse(json) as { id?: number }).id);
        const job = bytesWaiting.get(id);
        bytesWaiting.delete(id);
        if (job) webview.postMessage(JSON.stringify(["aa_replay_b64", id, job.kind, base64(job.data)]));
        if (bufferFor === id) bufferFor = 0;
        pump();
        return;
      }
      case "_key":
        // what the game window got before the focus reached the webview, in order; out of a game every key is the page's
        if (hostKeyNow({ pageKeys: pageWantsKeys(), inGame: IN_GAME.test(state.state ?? ""), holding: !!heldUntil })) {
          const k = JSON.parse(json);
          const target = (document.activeElement as HTMLElement | null) ?? document.body;
          if (/^(INPUT|TEXTAREA)$/.test(target.tagName) && k.key.length === 1) document.execCommand("insertText", false, k.key);
          else target.dispatchEvent(new KeyboardEvent("keydown", { ...k, bubbles: true, cancelable: true }));
        } else {
          if (!heldUntil) holdKeys();
          held.push(JSON.parse(json));
          flushHeld();
        }
        return;
      case "_master": {
        // {busy, servers, master}: busy while the master server is asked or the servers polled; master, how the last ask
        // of the master servers failed (gBrowserDesktop.cpp)
        const m = JSON.parse(json) as { busy?: boolean; servers?: MasterServer[]; master?: string } | MasterServer[];
        if (Array.isArray(m)) masterListener?.(m, false, null);
        else masterListener?.(m.servers ?? [], !!m.busy, masterNote(m.master));
        return;
      }
      case "_heldRound": {
        // a round the game recorded while the page was closed (platform/heldGame.ts): kept as any recordRound, once
        const held = heldRoundEvent(JSON.parse(json), heldSeen());
        if (held) emit("recordRound", JSON.stringify(held.round));
        return;
      }
      case "_heldMarks":
      case "_bugInfo":
      case "_lagRing":
      case "_session":
      case "_clip":
      case "_signin":
      case "_context":
      case "_cockpits":
      case "_displays":
      case "_viewer":
        return; // interface.ts
      case "state":
        setState(json);
        break;
      case "players":
        state = { ...state, players: JSON.parse(json).players };
        stateText = JSON.stringify(state);
        break;
      case "votes":
        votesText = JSON.stringify(JSON.parse(json).votes);
        break;
      case "menuOpen":
      case "chatOpen":
      case "consoleOpen":
        holdKeys();
        break;
    }
    emit(type, json);
  });

  // the page's other parts send in the same order (desktopVideo.ts)
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.send = send;

  // the classic server list (interface.ts)
  let masterListener: MasterListener | null = null;
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.requestMaster = (fn: MasterListener, refresh = false) => {
    masterListener = fn;
    send("host_master", refresh ? "refresh" : "");
  };
  // the platform's list first (interface.ts requestMasterServers): the saved list while it comes, then the list itself,
  // which the game takes as a master's and polls. Only a game that says so (_caps masterList)
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.canListMaster = () => listsMaster;
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.showSavedMaster = (fn: MasterListener) => {
    masterListener = fn;
    send("host_master", "saved");
  };
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.listMaster = (fn: MasterListener, servers: CommunityServer[]) => {
    masterListener = fn;
    send("host_master_list", JSON.stringify(servers));
  };
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.canPingMaster = () => pingsMaster;
  (window as unknown as { __rcDesktop: Record<string, unknown> }).__rcDesktop.pingMaster = (host: string, port: number) =>
    send("host_master", "ping " + host + ":" + port);

  // errors go where a tester can read them
  window.addEventListener("error", (e) => send("host_log", String(e.message)));
  window.addEventListener("unhandledrejection", (e) => send("host_log", "rejection: " + String(e.reason)));

  send("host_ready");
}
