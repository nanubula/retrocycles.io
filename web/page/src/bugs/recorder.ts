// The flight recorder for bug reports: what happened in the last minutes, in memory only. Nothing here leaves
// the device: a report (report.ts) copies it when the player sends one. Pure, no DOM at import (tests/bugRecorder.test.ts);
// watch.ts feeds it from the client and the page.
//
// Kinds (the platform's contract): log an engine line (a player's chat line as "[chat line]" only), state a
// change of the client's state as a short difference, screen a change of the page's screen with its reason, key a key or
// button that is not a game key (turn and brake keys: a count per second only), display the window, its pixels and
// fullscreen, perf the frame rate and the ping once a second, note anything else.
import type { AaPlayer, AaState } from "../aa/types";
import { sortEcho, sortRoomDirect, stripCodes } from "../chat/sort";

export type BugKind = "log" | "state" | "screen" | "key" | "display" | "perf" | "note";

export interface BugEvent {
  t: number; // Date.now()
  k: BugKind;
  m: string; // one line, at most LINE_MAX characters
  d?: Record<string, unknown>; // small
}

export const KEEP_EVENTS = 3000;
export const KEEP_MS = 5 * 60 * 1000;
export const LINE_MAX = 500;

// The value of a secret, removed: a private room's ticket rides on the signalling URL the engine prints ("?ticket=..."),
// a sign-in's code or token on others. A name is a secret when one of its parts (split on "_", "-", "." and where a lower
// case letter meets an upper case one) is one of SECRET_WORDS (api_key, client_secret, session_id, X-Amz-Signature,
// apiKey, sessionId) or the whole name ends in "token" (loginToken);
// keyboard, codec, author, passive, signal stay readable. Found in a URL's query or fragment, also URL-encoded
// (%3Fticket%3D...), as a JSON member ("ticket":"..."), and as name=value at a line's start or after a blank; in that
// last form the bare names key and code stay (the engine's own "key=Escape" and exit codes). One pass by hand, no
// regular expression: a line can be very long (the console joins a room's text until a line end). The desktop client's
// ring does the same (src/tools/tConsole.cpp tRecentLines::Scrub)
const SECRET_WORDS = new Set(["key", "secret", "session", "signature", "sig", "pass", "password", "auth", "otp", "ticket", "code"]);
const REMOVED = "[removed]";

export function isSecretName(name: string, bare = false): boolean {
  // camelCase parts too (apiKey, sessionId): a part ends where a lower case letter meets an upper case one
  const n = name.replace(/([a-z])([A-Z])/g, "$1_$2").toLowerCase();
  if (!n) return false;
  if (n.endsWith("token")) return true;
  if (bare && (n === "key" || n === "code")) return false;
  return n.split(/[_.-]/).some((part) => SECRET_WORDS.has(part));
}

const isNameChar = (c: string) => /[A-Za-z0-9_.-]/.test(c);
const isBlank = (c: string) => c === " " || c === "\t" || c === "\n" || c === "\r" || c === "\f" || c === "\v";

// the URL-encoded delimiters: "?", "&", "#" and "="
function encodedAt(text: string, i: number, hex: string[]): boolean {
  return text[i] === "%" && i + 2 < text.length && hex.includes(text.slice(i + 1, i + 3).toUpperCase());
}

// where a value after "=" ends: & # ; a blank, a quote, ")" or an encoded & or #
function valueEnd(text: string, i: number): number {
  let j = i;
  while (j < text.length) {
    const c = text[j];
    if (c === "&" || c === "#" || c === ";" || c === '"' || c === "'" || c === ")" || isBlank(c) || encodedAt(text, j, ["26", "23"])) break;
    j++;
  }
  return j;
}

export function scrubSecrets(text: string): string {
  let out = "";
  let i = 0;
  const n = text.length;
  while (i < n) {
    const c = text[i];
    // a JSON member: "name": "value"
    if (c === '"') {
      let k = i + 1;
      while (k < n && isNameChar(text[k])) k++;
      if (k > i + 1 && text[k] === '"') {
        let m = k + 1;
        while (m < n && isBlank(text[m])) m++;
        if (text[m] === ":") {
          m++;
          while (m < n && isBlank(text[m])) m++;
          if (text[m] === '"' && isSecretName(text.slice(i + 1, k))) {
            let e = m + 1;
            while (e < n && text[e] !== '"') e++;
            out += text.slice(i, m + 1) + REMOVED;
            i = e;
            continue;
          }
        }
      }
    }
    // a URL's parameter after ? & ; # (or encoded ? & #), or name=value at the start or after a blank
    let start = -1;
    let bare = false;
    if (c === "?" || c === "&" || c === ";" || c === "#") start = i + 1;
    else if (encodedAt(text, i, ["3F", "26", "23"])) start = i + 3;
    else if ((i === 0 || isBlank(text[i - 1])) && isNameChar(c)) {
      start = i;
      bare = true;
    }
    if (start >= 0) {
      let k = start;
      while (k < n && isNameChar(text[k])) k++;
      const sep = text[k] === "=" ? 1 : !bare && encodedAt(text, k, ["3D"]) ? 3 : 0;
      if (k > start && sep && isSecretName(text.slice(start, k), bare)) {
        const v = k + sep;
        out += text.slice(i, v) + REMOVED;
        i = valueEnd(text, v);
        continue;
      }
    }
    out += c;
    i++;
  }
  return out;
}

// a line or a data string longer than this is cut before it is scrubbed: no event keeps more (oneLine)
const SCRUB_MAX = 4 * LINE_MAX;

// every string in an event's small data, the same way
function scrubData(value: unknown): unknown {
  if (typeof value === "string") return scrubSecrets(value.slice(0, SCRUB_MAX));
  if (Array.isArray(value)) return value.map(scrubData);
  if (value && typeof value === "object") return Object.fromEntries(Object.entries(value).map(([k, v]) => [k, scrubData(v)]));
  return value;
}

export function oneLine(text: string, max = LINE_MAX): string {
  const line = text.replace(/[\u0000-\u001f\u007f]+/g, " ").trim();
  return line.length > max ? line.slice(0, max - 1) + "…" : line;
}

// the ring: at most KEEP_EVENTS events of the last KEEP_MS, oldest first
export class Ring {
  private list: BugEvent[] = [];
  constructor(
    private readonly now: () => number = Date.now,
    private readonly keep = KEEP_EVENTS,
    private readonly keepMs = KEEP_MS
  ) {}

  add(k: BugKind, m: string, d?: Record<string, unknown>): BugEvent {
    // scrubbed before oneLine joins the lines: a secret's value ends at a line's end
    const e: BugEvent = { t: this.now(), k, m: oneLine(scrubSecrets(m.slice(0, SCRUB_MAX))) };
    if (d) e.d = scrubData(d) as Record<string, unknown>;
    this.list.push(e);
    this.trim(e.t);
    return e;
  }

  private trim(now: number) {
    let drop = Math.max(0, this.list.length - this.keep);
    while (drop < this.list.length && this.list[drop].t < now - this.keepMs) drop++;
    if (drop > 0) this.list.splice(0, drop);
  }

  // a copy, oldest first, none older than KEEP_MS
  events(): BugEvent[] {
    this.trim(this.now());
    return this.list.map((e) => ({ ...e, ...(e.d ? { d: { ...e.d } } : {}) }));
  }

  clear() {
    this.list = [];
  }
}

// ---- chat lines out ---------------------------------------------------------------------------------------------------
// A chat line comes as the API's `chat` event and then once more as a `console` line with the same text (chat/useChat.ts).
// The recorder keeps the console's lines; those a chat event announced, the room's direct messages and the copy of the
// player's own whisper (chat/sort.ts) become "[chat line]". By default no player's words.
// A chat event's text is never used up and never ages out: a debug build prints each line twice, and the console holds
// back a line that repeats and prints it with " (N times)" after it only when another line comes, however late
// (src/tools/tConsole.cpp Print). The last CHAT_KEEP different chat lines are kept, a repeat moved to the end; the line
// held is always among them, since any other line printed ends the hold.

export const CHAT_LINE = "[chat line]";
const CHAT_KEEP = 50;

export class ChatMask {
  private recent: string[] = [];

  // the `chat` event's line (with or without colour codes)
  noteChat(line: string) {
    const text = stripCodes(line).trim();
    if (!text) return;
    this.recent = this.recent.filter((r) => r !== text).slice(-(CHAT_KEEP - 1));
    this.recent.push(text);
  }

  // a console line (with its colour codes) is a player's words; players: the room's (the copy of the player's own
  // private message starts with the player's own name, chat/sort.ts sortEcho)
  isChat(raw: string, players: AaPlayer[] = []): boolean {
    const text = stripCodes(raw).trim();
    if (!text) return false;
    if (this.recent.some((r) => text === r || text.startsWith(r + " "))) return true;
    if (sortRoomDirect(raw, 0)) return true;
    return players.length > 0 && sortEcho(raw, players, 0) !== null;
  }
}

// a page's path as its route only: the first part, every other part as [id] ("/replay/<share token>" -> "/replay/[id]")
export function routeShape(path: string): string {
  const parts = path.split("/").filter(Boolean);
  return "/" + parts.map((p, i) => (i === 0 ? p : "[id]")).join("/");
}

// ---- the client's state as a short difference ------------------------------------------------------------------------

// a server's address without its query (a private room's ticket rides there)
export function serverOf(url: string): string {
  return url.replace(/[?#].*$/, "");
}

// what of the state is told: the session's fields, not the ping, the clock or the frame rate (perf has those)
function stateFields(s: AaState): Record<string, string> {
  return {
    state: s.state,
    reason: s.reason ? oneLine(stripCodes(s.reason), 120) : "",
    url: serverOf(s.url || ""),
    netstate: String(s.netstate),
    synced: String(s.synced),
    auth: String(s.authPending),
    scene: String(s.sceneState) + (s.sceneTransitioning ? "+" : ""),
    resource: s.resource ?? "",
    players: String(Array.isArray(s.players) ? s.players.length : 0)
  };
}

// "state: connecting -> playing, synced: false -> true"; "" when nothing told changed
export function stateDiff(before: AaState | null, after: AaState): string {
  const b = before ? stateFields(before) : null;
  const a = stateFields(after);
  const parts: string[] = [];
  for (const key of Object.keys(a)) {
    const was = b ? b[key] : "";
    if (was === a[key]) continue;
    parts.push(b ? `${key}: ${was || "-"} -> ${a[key] || "-"}` : `${key}: ${a[key] || "-"}`);
  }
  return parts.join(", ");
}

// ---- the page's screens and why they changed ----------------------------------------------------------------------------
// Every path that sends the player to Home, Leave or a menu names itself first (App.tsx screenWhy): "home: game menu Leave",
// "home: disconnected: Connection timed out". The reason's head is the screen it leads to: "home" any screen out of a game,
// "game" a game screen, "menu" the game's menu, "settings" a Settings sheet; any other head fits any screen. A fallback
// reason (the client's own "home: disconnected: <why>") is taken only when no other one fits. A change no reason names
// says so.

const REASON_MS = 20000;
export const NO_REASON = "no reason given";

export function isGameScreen(screen: string): boolean {
  return screen.startsWith("game") || screen === "local_game";
}

function fits(head: string, screen: string): boolean {
  if (head === "home") return !isGameScreen(screen);
  if (head === "game") return isGameScreen(screen);
  if (head === "menu") return screen === "game_menu";
  if (head === "settings") return screen.endsWith("settings");
  return true;
}

export class ScreenTrail {
  private pending: Array<{ reason: string; at: number; fallback: boolean; unplanned: boolean }> = [];
  private screen = "";
  private lastExit: { planned: boolean; at: number; reason: string } | null = null;
  constructor(private readonly ring: Ring, private readonly now: () => number = Date.now) {}

  // the reason for the next change that fits it. unplanned: not the player's choice (the room did not answer, the connection
  // was lost); a way out of a game with such a reason, or none, makes the report's context.unplanned
  why(reason: string, fallback = false, unplanned = false) {
    const at = this.now();
    this.pending = this.pending.filter((p) => at - p.at < REASON_MS);
    this.pending.push({ reason: oneLine(reason, 200), at, fallback, unplanned });
  }

  // the reasons still waiting are void (the page goes on to another room: Quick Play's next try)
  forget() {
    this.pending = this.pending.filter((p) => p.reason.split(":")[0].trim() !== "home");
  }

  current(): string {
    return this.screen;
  }

  // the page's screen now (App.tsx's `screen`, the same names as analytics'): an event when it changed
  change(screen: string) {
    if (screen === this.screen) return;
    const from = this.screen;
    this.screen = screen;
    const at = this.now();
    this.pending = this.pending.filter((p) => at - p.at < REASON_MS);
    let reason = NO_REASON;
    let unplanned = true;
    // into a game: a way home named before it began is not this game's
    if (isGameScreen(screen) && !isGameScreen(from)) this.pending = this.pending.filter((p) => p.reason.split(":")[0].trim() !== "home");
    for (const fallback of [false, true]) {
      let i = this.pending.length - 1;
      while (i >= 0 && !(this.pending[i].fallback === fallback && fits(this.pending[i].reason.split(":")[0].trim(), screen))) i--;
      if (i < 0) continue;
      reason = this.pending[i].reason;
      unplanned = this.pending[i].unplanned;
      // the client's reason went with the player's own: both are used up
      this.pending = this.pending.filter((p, j) => j !== i && !(fallback === false && p.fallback && fits(p.reason.split(":")[0].trim(), screen)));
      break;
    }
    // a way out of a game passes the connecting screen of its mode on its way home: the same reason
    if (reason === NO_REASON && from.startsWith("connecting_") && !isGameScreen(screen) && this.lastExit && at - this.lastExit.at < REASON_MS) reason = "the same way out: " + this.lastExit.reason;
    if (isGameScreen(from) && !isGameScreen(screen)) this.lastExit = { planned: !unplanned && reason !== NO_REASON, at, reason };
    this.ring.add("screen", `${from || "-"} -> ${screen}: ${reason}`, { from, to: screen, reason });
  }

  // the last way out of a game, in the recorder's minutes, was not the player's choice
  unplanned(): boolean {
    return !!this.lastExit && !this.lastExit.planned && this.now() - this.lastExit.at < KEEP_MS;
  }
}

// ---- keys ---------------------------------------------------------------------------------------------------------------
// Turn and brake keys (the player's CYCLE_* bindings) are counted, one count a second, and never named or timed: nothing
// here helps rebuild a player's input. Every other key and button is kept with its code and who took it.

export function gameKeyKind(action: string): "turn" | "brake" | "move" | null {
  if (/^CYCLE_TURN_/.test(action)) return "turn";
  if (/^CYCLE_BRAKE/.test(action)) return "brake";
  if (/^CYCLE_/.test(action)) return "move";
  return null;
}

export type CountedKind = "turn" | "brake" | "move" | "mouse";

export class KeyCounter {
  private counts = { turn: 0, brake: 0, move: 0, mouse: 0 };

  // mouse: a mouse button the game may bind (the browser client takes DOM buttons 3 and 4 as its right button,
  // web/wasm/sdl_shim.cpp), counted as game input
  count(kind: CountedKind) {
    this.counts[kind]++;
  }

  // once a second: the counts since the last flush, or null for none
  flush(): { m: string; d: Record<string, number> } | null {
    const c = this.counts;
    this.counts = { turn: 0, brake: 0, move: 0, mouse: 0 };
    if (!c.turn && !c.brake && !c.move && !c.mouse) return null;
    const d: Record<string, number> = {};
    const words: string[] = [];
    for (const k of ["turn", "brake", "move", "mouse"] as const)
      if (c[k]) {
        d[k] = c[k];
        words.push(`${c[k]} ${k}`);
      }
    return { m: "game keys in 1 s: " + words.join(", "), d };
  }
}

// a key the recorder may name: in a text field only the keys that do something there besides typing
export function keyNamed(code: string, inTextField: boolean): boolean {
  if (!inTextField) return true;
  return code === "Escape" || code === "Enter" || code === "NumpadEnter" || code === "Tab" || /^F\d{1,2}$/.test(code) || code === "";
}
