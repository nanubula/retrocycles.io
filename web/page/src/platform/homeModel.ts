// What plays behind the home menu, the pure part: GET /v1/home's answer read strictly, the copy kept
// for the next start, and the choice between them. The answer is the attract scene, or a list of segments of recorded
// rounds with the pack that holds them; the page does not know what the list is (an event's highlights, a best-of).
// Any other kind, a bad answer and an answer past its `until` are the scene.

export interface HomeSegment {
  id: string;
  round: string; // the round's member name in the pack
  t0: number; // seconds in the round, on the replay player's clock
  t1: number;
  focus: string | null; // the in-game name of the player to follow
  line: string; // finished text: shown as it is
  watch: string | null; // a page path that opens the round in the replay viewer
  // what the camera shows (contract amendment 11); an older answer has none of them: the camera's own choice
  kind: SegmentKind | null;
  view: "follow" | "static" | null;
  beats: Beat[];
}

// amendment 14 added zone_push, last_two, round_kill and center; amendment 18 defense_hold, sweep_save and comeback;
// torpedo: one team all driving straight from spawn at the other base at the round's start
export const SEGMENT_KINDS = ["cut", "hole", "gank", "multi_kill", "last_alive", "conquest", "game_win", "close_finish", "game_end", "zone_push", "last_two", "round_kill", "center", "defense_hold", "sweep_save", "comeback", "torpedo"] as const;
export type SegmentKind = (typeof SEGMENT_KINDS)[number];
// the beats the camera knows by name; another word (a new one of the platform's: "center") is a beat all the same, its
// place and players shown
export const BEAT_WHAT = ["kill", "death", "hole", "enter", "conquest", "cut"] as const;
export type BeatWhat = (typeof BEAT_WHAT)[number] | (string & {});

// a thing to show in a segment: when (the replay clock), what, who does it (plain names), to whom, where (arena units)
export interface Beat {
  t: number;
  what: BeatWhat;
  who: string | null;
  target: string | null;
  x: number;
  y: number;
  alive?: [number, number]; // amendment 17: attackers and defenders alive at its time (not used yet)
}

export interface SegmentsBackground {
  kind: "segments";
  id: string; // changes when anything in the answer changes
  title: string;
  endLine: string;
  link: string; // where the line on the home screen goes
  until: number; // unix seconds; 0: no time limit
  pack: string; // the pack's URL (root-relative, as a match's PackUrl, or absolute)
  segments: HomeSegment[];
}

export type HomeBackground = { kind: "scene" } | SegmentsBackground;

export const SCENE: HomeBackground = { kind: "scene" };

const MAX_SEGMENTS = 64;
const MAX_TEXT = 300;
const MAX_SEGMENT_SECONDS = 120;
const MAX_BEATS = 8;
const BEAT_SLACK = 10; // seconds a beat may lie outside its segment's t0..t1 (a run-up, a fall just after)

const text = (v: unknown, max = MAX_TEXT): v is string => typeof v === "string" && v.length <= max;
const filled = (v: unknown, max = MAX_TEXT): v is string => text(v, max) && v.trim().length > 0;
const num = (v: unknown): v is number => typeof v === "number" && Number.isFinite(v);
// a page path ("/tournaments/x"), or a URL of the web
const pathOrUrl = (v: unknown): v is string => filled(v, 2000) && ((v.startsWith("/") && !v.startsWith("//")) || /^https:\/\/[^\s]+$/i.test(v));

const nameOrNull = (v: unknown): v is string | null | undefined => v === undefined || v === null || filled(v, 100);

function beatOf(raw: unknown): Beat | null {
  if (!raw || typeof raw !== "object") return null;
  const b = raw as Record<string, unknown>;
  if (!num(b.t) || !num(b.x) || !num(b.y) || typeof b.what !== "string" || !/^[a-z][a-z_]{0,29}$/.test(b.what) || !nameOrNull(b.who) || !nameOrNull(b.target)) return null;
  if (Math.abs(b.x) > 100000 || Math.abs(b.y) > 100000) return null;
  const alive = b.alive === undefined || b.alive === null ? undefined : Array.isArray(b.alive) && b.alive.length === 2 && b.alive.every((n) => num(n) && n >= 0 && n <= 1000) ? ([b.alive[0], b.alive[1]] as [number, number]) : null;
  if (alive === null) return null;
  return { t: b.t, what: b.what as BeatWhat, who: typeof b.who === "string" ? b.who : null, target: typeof b.target === "string" ? b.target : null, x: b.x, y: b.y, ...(alive ? { alive } : {}) };
}

function segmentOf(raw: unknown): HomeSegment | null {
  if (!raw || typeof raw !== "object") return null;
  const s = raw as Record<string, unknown>;
  if (!filled(s.id, 100) || !filled(s.round, 300) || !num(s.t0) || !num(s.t1) || !text(s.line)) return null;
  if (s.t0 < 0 || s.t1 <= s.t0 || s.t1 - s.t0 > MAX_SEGMENT_SECONDS) return null;
  if (s.focus !== undefined && s.focus !== null && !filled(s.focus, 100)) return null;
  if (s.watch !== undefined && s.watch !== null && !pathOrUrl(s.watch)) return null;
  // the camera's data: a kind the page does not know is a multi kill (amendment 11); a view only follow or static;
  // the beats in time order, at most 8
  if (s.kind !== undefined && s.kind !== null && !filled(s.kind, 40)) return null;
  if (s.view !== undefined && s.view !== null && s.view !== "follow" && s.view !== "static") return null;
  const beats: Beat[] = [];
  if (s.beats !== undefined && s.beats !== null) {
    if (!Array.isArray(s.beats) || s.beats.length > MAX_BEATS) return null;
    for (const raw of s.beats) {
      const b = beatOf(raw);
      if (!b || (beats.length && b.t < beats[beats.length - 1].t)) return null;
      // a beat far from its window would have the camera walk a path for ever
      if (b.t < s.t0 - BEAT_SLACK || b.t > s.t1 + BEAT_SLACK) return null;
      beats.push(b);
    }
  }
  const kind = typeof s.kind === "string" ? (SEGMENT_KINDS.includes(s.kind as SegmentKind) ? (s.kind as SegmentKind) : "multi_kill") : null;
  const view = s.view === "follow" || s.view === "static" ? s.view : null;
  return { id: s.id, round: s.round, t0: s.t0, t1: s.t1, focus: typeof s.focus === "string" ? s.focus : null, line: s.line, watch: typeof s.watch === "string" ? s.watch : null, kind, view, beats };
}

// the answer's background, read strictly: one fault anywhere is the scene
export function parseHome(data: unknown): HomeBackground {
  if (!data || typeof data !== "object") return SCENE;
  const b = (data as { background?: unknown }).background;
  if (!b || typeof b !== "object") return SCENE;
  const x = b as Record<string, unknown>;
  if (x.kind !== "segments") return SCENE;
  if (!filled(x.id, 200) || !filled(x.title) || !text(x.endLine) || !pathOrUrl(x.link) || !num(x.until) || x.until < 0 || !pathOrUrl(x.pack)) return SCENE;
  if (!Array.isArray(x.segments) || x.segments.length === 0 || x.segments.length > MAX_SEGMENTS) return SCENE;
  const segments: HomeSegment[] = [];
  for (const raw of x.segments) {
    const s = segmentOf(raw);
    if (!s) return SCENE;
    segments.push(s);
  }
  return { kind: "segments", id: x.id, title: x.title, endLine: x.endLine, link: x.link, until: x.until, pack: x.pack, segments };
}

// the background as it holds at `now` (unix seconds): past its `until`, the scene
export function currentAt(bg: HomeBackground | null, now: number): HomeBackground {
  if (!bg || bg.kind !== "segments") return SCENE;
  return bg.until > 0 && now >= bg.until ? SCENE : bg;
}

// what plays: the platform's answer when it came (also the scene), else the copy from an earlier start while it holds
export function chooseBackground(stored: HomeBackground | null, fresh: HomeBackground | "failed" | null, now: number): HomeBackground {
  if (fresh && fresh !== "failed") return currentAt(fresh, now);
  return currentAt(stored, now);
}

// ---- the copy for the next start ----

export const STORE_KEY = "rc.homeBackground";

export interface KeyStore {
  getItem(key: string): string | null;
  setItem(key: string, value: string): void;
  removeItem(key: string): void;
}

// the kept answer, read as strictly as a fresh one; nothing (or the scene) when none holds
export function readStored(store: KeyStore | null, now: number): HomeBackground | null {
  try {
    const raw = store?.getItem(STORE_KEY);
    if (!raw) return null;
    const bg = currentAt(parseHome(JSON.parse(raw)), now);
    if (bg.kind === "scene") store?.removeItem(STORE_KEY);
    return bg.kind === "scene" ? null : bg;
  } catch {
    return null;
  }
}

// keep a good answer (in the answer's own form); the scene keeps nothing
export function writeStored(store: KeyStore | null, bg: HomeBackground): void {
  try {
    if (bg.kind === "segments") store?.setItem(STORE_KEY, JSON.stringify({ background: bg }));
    else store?.removeItem(STORE_KEY);
  } catch {
    // blocked or full storage: the next start asks again
  }
}

// ---- playing a list ----

export const LEAD_IN = 1; // seconds of a segment's round shown before its t0
export const END_LINE_MS = 4000;
// the end line's time over the last segment's round, `left` seconds of it still to play: END_LINE_MS, less when the
// round ends before it and the fade (`fade` ms) are over, so the picture moves until the fade
export const endLineMs = (left: number, fade: number) => Math.max(0, Math.min(END_LINE_MS, left * 1000 - fade));

// the list pauses only while the page is hidden (a hidden tab, a minimized window): a window without the focus, seen
// beside another, plays on (the desktop client's the same)
export const reelPaused = (visibility: string) => visibility === "hidden";

// where a segment's play starts and stops in its round
export function windowOf(s: Pick<HomeSegment, "t0" | "t1">, length?: number): { from: number; to: number } {
  const to = length !== undefined && length > 0 ? Math.min(s.t1, length) : s.t1;
  return { from: Math.max(0, Math.min(s.t0 - LEAD_IN, to)), to };
}

// the segment after `i` that the pack holds, in a loop; null when it holds none
export function nextPlayable(segments: HomeSegment[], has: (round: string) => boolean, i: number): number | null {
  for (let k = 1; k <= segments.length; k++) {
    const j = (i + k) % segments.length;
    if (has(segments[j].round)) return j;
  }
  return null;
}
