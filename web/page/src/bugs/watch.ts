// What feeds the flight recorder (recorder.ts) on a running page: the client's lines, state, frame rate and ping
// (watchClient), and the page's keys, buttons and display (watchPage). One recorder per page load, in memory only; a
// report (BugReport.tsx) reads it. App.tsx names the reasons of its screen changes through screenWhy.
import type { Aa, AaConsoleEvent, AaErrorEvent, AaPlayer, AaState } from "../aa/types";
import { hostLagRing, isDesktop } from "../aa/host/interface";
import { isTextField } from "../keyboard";
import { stripCodes } from "../chat/sort";
import { CHAT_LINE, ChatMask, KeyCounter, Ring, ScreenTrail, gameKeyKind, keyNamed, routeShape, stateDiff, type BugKind } from "./recorder";
import { LAG_STORE_KEY, mergeSaved, parseLagRing, readStore, storeText, type LagRing, type LagSnapshot, type LagStore } from "./lagLens";

export const recorder = new Ring();
export const screens = new ScreenTrail(recorder);
const chat = new ChatMask();
const keyCounts = new KeyCounter();

export function record(k: BugKind, m: string, d?: Record<string, unknown>) {
  recorder.add(k, m, d);
}

// the reason for the page's next screen change ("home: game menu Leave"): recorder.ts ScreenTrail
// unplanned: not the player's choice (recorder.ts ScreenTrail.why)
export function screenWhy(reason: string, fallback = false, unplanned = false) {
  screens.why(reason, fallback, unplanned);
}

// the reasons waiting are void: the page goes on to another room by itself (Quick Play's next try)
export function screenWhyForget() {
  screens.forget();
}

// App.tsx's screen, each time it changes
export function noteScreen(screen: string) {
  screens.change(screen);
}

// a line the runtime printed (Module.print: BROWSER:, PAGE:, MENU:, HUD: lines). A debug build prints the console there
// too: a chat line is masked as in the console's copy
export function recordPrint(text: string) {
  for (const line of text.split(/\r?\n/)) {
    if (!line.trim()) continue;
    recorder.add("log", chat.isChat(line, players) ? CHAT_LINE : line);
  }
}

let players: AaPlayer[] = [];

// the client's events, from its `ready`
export function watchClient(aa: Aa): () => void {
  let last: AaState | null = null;
  const offs: Array<() => void> = [];
  const on = (type: string, fn: (e: never) => void) => offs.push(aa.on(type, fn));
  on("chat", (e: { line?: string; text?: string }) => {
    if (e) chat.noteChat(String(e.line ?? e.text ?? ""));
  });
  // the desktop client keeps the console's lines itself (src/tools/tConsole.h tRecentLines), also while the page is
  // closed in a game; the report asks for them (hostBugInfo)
  if (!isDesktop())
    on("console", (e: AaConsoleEvent) => {
      if (!e || typeof e.text !== "string") return;
      const raw = typeof e.line === "string" ? e.line : e.text;
      for (const line of raw.split(/\r?\n/)) {
        if (!stripCodes(line).trim()) continue;
        recorder.add("log", chat.isChat(line, players) ? CHAT_LINE : stripCodes(line));
      }
    });
  on("state", (s: AaState) => {
    players = Array.isArray(s.players) ? s.players : [];
    const diff = stateDiff(last, s);
    last = s;
    if (diff) recorder.add("state", diff);
  });
  on("error", (e: AaErrorEvent) => recorder.add("note", "client error: " + stripCodes(String(e?.text ?? ""))));
  on("menuOpen", () => recorder.add("note", "client: menuOpen (the game's menu key)"));
  // the lag lens kept a snapshot (a death the client did not expect, the LAG_SNAPSHOT key): onto the device for the next
  // report
  on("lagSnapshot", (e: { why?: string }) => {
    recorder.add("note", "lag snapshot saved (" + String(e?.why ?? "?") + ")");
    void keepLagSnapshots(aa);
  });
  // once a second: the frame rate and the ping the client has, and the game keys' counts
  const timer = window.setInterval(() => {
    let s: AaState | null = null;
    try {
      s = aa.getState();
    } catch {
      s = null;
    }
    const fps = s?.fps ?? null;
    const ping = s?.ping ?? null;
    recorder.add("perf", `fps ${fps === null ? "-" : Math.round(fps)} ping ${ping === null ? "-" : Math.round(ping) + " ms"}`, { fps, ping });
    const counts = keyCounts.flush();
    if (counts) recorder.add("key", counts.m, counts.d);
  }, 1000);
  watchKeys(aa, offs);
  return () => {
    offs.forEach((off) => off());
    window.clearInterval(timer);
  };
}

// ---- the lag lens (lagLens.ts) -----------------------------------------------------------------------------------------

// the game's ring now and the snapshots it kept; null without an answer (an older game)
export async function readLagRing(aa: Aa | null): Promise<LagRing | null> {
  if (isDesktop()) return parseLagRing(await hostLagRing());
  try {
    return aa?.getLagRing ? parseLagRing(aa.getLagRing()) : null;
  } catch {
    return null;
  }
}

function lagStore(): LagStore {
  try {
    return readStore(window.localStorage.getItem(LAG_STORE_KEY));
  } catch {
    return { saved: [], sentUpTo: 0 };
  }
}

function writeLagStore(store: LagStore) {
  try {
    window.localStorage.setItem(LAG_STORE_KEY, storeText(store));
  } catch {
    // no storage: the game's own copies (the last two) are still there while it runs
  }
}

async function keepLagSnapshots(aa: Aa) {
  const ring = await readLagRing(aa);
  if (!ring) return;
  const store = lagStore();
  writeLagStore({ saved: mergeSaved(store.saved, ring.saved, store.sentUpTo), sentUpTo: store.sentUpTo });
}

// the snapshots a report sends: the device's and the game's, none a report took before
export function lagSnapshots(ring: LagRing | null): LagSnapshot[] {
  const store = lagStore();
  return mergeSaved(store.saved, ring?.saved ?? [], store.sentUpTo);
}

// a report took the snapshots up to this one: no other report sends them
export function lagSent(upTo: number) {
  if (upTo <= 0) return;
  const store = lagStore();
  writeLagStore({ saved: store.saved.filter((s) => s.at > upTo), sentUpTo: Math.max(store.sentUpTo, upTo) });
}

// ---- keys and buttons ----------------------------------------------------------------------------------------------------

// who has a key: the page (a text field, a menu marked data-aa-keys="page", the desktop client's page, which gets only the
// keys the game window gives it), the browser (Escape out of fullscreen), else the game (web/wasm/sdl_shim.cpp)
function takenBy(e: KeyboardEvent): string {
  if (isDesktop()) return "page";
  const el = document.activeElement as HTMLElement | null;
  if (isTextField(el) || el?.closest?.('[data-aa-keys="page"]')) return "page";
  if (e.code === "Escape" && document.fullscreenElement) return "browser";
  return "engine";
}

function watchKeys(aa: Aa, offs: Array<() => void>) {
  let bound = new Map<string, string>();
  let boundAt = -1;
  const actionOf = (code: string): string | null => {
    const now = performance.now();
    if (boundAt < 0 || now - boundAt > 2000) {
      boundAt = now;
      bound = new Map();
      try {
        for (const b of aa.getBindings()) if (b.code && !bound.has(b.code)) bound.set(b.code, b.action);
      } catch {
        // no key map: no key is a game key
      }
    }
    return bound.get(code) ?? null;
  };
  let lastKey: { code: string; d: Record<string, unknown>; at: number } | null = null;
  const down = (e: KeyboardEvent) => {
    const by = takenBy(e);
    const action = actionOf(e.code);
    const kind = action ? gameKeyKind(action) : null;
    // a turn or brake key is never named, whoever took it (a menu's focus included); a letter typed into a text field
    // is no turn: neither named (keyNamed) nor counted
    if (kind) {
      if (!e.repeat && !isTextField(e.target)) keyCounts.count(kind);
      return;
    }
    if (!keyNamed(e.code, isTextField(e.target))) return;
    // a held key: its repeats counted on its own event
    const at = performance.now();
    if (e.repeat && lastKey && lastKey.code === e.code && at - lastKey.at < 1500) {
      lastKey.d.repeats = Number(lastKey.d.repeats ?? 0) + 1;
      lastKey.at = at;
      return;
    }
    const d: Record<string, unknown> = { code: e.code || "(none)", key: e.key, by, ...(action ? { action } : {}), ...(e.repeat ? { repeat: true } : {}) };
    const mods = [e.ctrlKey && "Ctrl", e.altKey && "Alt", e.shiftKey && "Shift", e.metaKey && "Meta"].filter(Boolean).join("+");
    if (mods) d.mods = mods;
    recorder.add("key", `${mods ? mods + "+" : ""}${e.code || "(no code) " + e.keyCode} to ${by}`, d);
    lastKey = { code: e.code, d, at };
  };
  window.addEventListener("keydown", down, true);
  offs.push(() => window.removeEventListener("keydown", down, true));
}

// ---- the page: buttons, display, history -------------------------------------------------------------------------------

function displayFacts(canvas: HTMLCanvasElement | null) {
  const rect = canvas?.getBoundingClientRect();
  return {
    width: window.innerWidth,
    height: window.innerHeight,
    dpr: window.devicePixelRatio || 1,
    canvasWidth: canvas?.width ?? 0,
    canvasHeight: canvas?.height ?? 0,
    cssWidth: rect ? Math.round(rect.width) : 0,
    cssHeight: rect ? Math.round(rect.height) : 0,
    fullscreen: !!document.fullscreenElement
  };
}

export function currentDisplay(canvas: HTMLCanvasElement | null) {
  return displayFacts(canvas);
}

function recordDisplay(canvas: HTMLCanvasElement | null, why: string) {
  const f = displayFacts(canvas);
  recorder.add(
    "display",
    `${why}: window ${f.width}x${f.height} dpr ${f.dpr} canvas ${f.canvasWidth}x${f.canvasHeight} css ${f.cssWidth}x${f.cssHeight} fullscreen ${f.fullscreen ? "on" : "off"}`,
    { ...f, hudStyle: localStorageValue("rc.hudStyle") }
  );
}

function localStorageValue(key: string): string | null {
  try {
    return window.localStorage.getItem(key);
  } catch {
    return null;
  }
}

export function watchPage(canvas: HTMLCanvasElement | null): () => void {
  const offs: Array<() => void> = [];
  const listen = (target: EventTarget, type: string, fn: (e: Event) => void, capture = false) => {
    target.addEventListener(type, fn, capture);
    offs.push(() => target.removeEventListener(type, fn, capture));
  };
  recordDisplay(canvas, "start");
  let resizeTimer = 0;
  listen(window, "resize", () => {
    window.clearTimeout(resizeTimer);
    resizeTimer = window.setTimeout(() => recordDisplay(canvas, "resize"), 300);
  });
  listen(document, "fullscreenchange", () => recordDisplay(canvas, "fullscreen"));
  // the pixel ratio (a zoom, another screen)
  let dprQuery: MediaQueryList | null = null;
  const watchDpr = () => {
    dprQuery = window.matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`);
    const changed = () => {
      dprQuery?.removeEventListener("change", changed);
      recordDisplay(canvas, "pixel ratio");
      watchDpr();
    };
    dprQuery.addEventListener("change", changed);
  };
  if (typeof window.matchMedia === "function") watchDpr();
  // mouse buttons past the three (back and forward: the browser's history, and the game's right button, which may turn):
  // counted with the game keys, never named or timed
  listen(
    window,
    "mousedown",
    (e) => {
      if ((e as MouseEvent).button > 2) keyCounts.count("mouse");
    },
    true
  );
  listen(window, "popstate", () => recorder.add("note", "history: back or forward (" + routeShape(location.pathname) + ")"));
  listen(document, "visibilitychange", () => recorder.add("note", "page " + (document.hidden ? "hidden" : "shown")));
  listen(window, "blur", () => recorder.add("note", "window lost the focus"));
  listen(window, "focus", () => recorder.add("note", "window got the focus"));
  // controllers: the browser client reads none, so each button is named; polled only while one is connected
  let padTimer = 0;
  const pressed = new Map<number, boolean[]>();
  const poll = () => {
    const pads = navigator.getGamepads ? Array.from(navigator.getGamepads()) : [];
    let any = false;
    for (const pad of pads) {
      if (!pad) continue;
      any = true;
      const was = pressed.get(pad.index) ?? [];
      const now = pad.buttons.map((b) => b.pressed);
      now.forEach((p, i) => {
        if (p && !was[i]) recorder.add("key", `controller ${pad.index} button ${i}`, { code: `Pad${pad.index}:${i}`, by: "none" });
      });
      pressed.set(pad.index, now);
    }
    if (!any) {
      window.clearInterval(padTimer);
      padTimer = 0;
    }
  };
  listen(window, "gamepadconnected", (e) => {
    const pad = (e as GamepadEvent).gamepad;
    recorder.add("note", `controller ${pad.index} connected: ${pad.id} (${pad.buttons.length} buttons)`);
    if (!padTimer) padTimer = window.setInterval(() => !document.hidden && poll(), 100);
  });
  listen(window, "gamepaddisconnected", (e) => recorder.add("note", `controller ${(e as GamepadEvent).gamepad.index} disconnected`));
  return () => {
    offs.forEach((off) => off());
    window.clearTimeout(resizeTimer);
    if (padTimer) window.clearInterval(padTimer);
  };
}
