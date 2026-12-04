// Clips: the rules with no storage, no fetch and no React, so the tests run them
// alone (tests/clips.test.ts). A clip is a pointer into one round: the round, from and to (seconds on
// the round file's clock), the camera, a title. The platform keeps the round while a clip uses it.
// - The window: 1 to 60 seconds; CLIP in the viewer starts on the last seconds up to now, as many
//   as the clip key keeps in a game (Settings, SECONDS KEPT).
// - The platform's answers are read here (readClips, readClipInfo, readTronstats): a field of the
//   wrong kind is left out, a clip without its token or times is dropped.
// - The camera (Clips v2, as tronstats clips have it: one camera for the whole clip): FOLLOW a player (its
//   record id, and its name for a round where the id is not known), AUTO (the viewer's auto camera) or FREE, saved
//   as "spot" (a view the player flew the free camera to: the eye, the point it looks at, the field of view).
//   ARENA, ORBIT and WIDE (clips saved before) play as AUTO.
// - A FOLLOW made with "Use my own camera" on (Settings, REPLAYS) keeps a copy of its maker's camera settings as its
//   `view` (ClipView): the camera mode, the field of view, the custom and glance values. Every viewer plays the clip
//   with it, whatever their own setting is; without one it is the replay's stock camera. Older pages drop the view and
//   play a plain FOLLOW.

import { pickupModeOf, type PickupMatch, type PickupMode } from "./pickupModel";

export const CLIP_MIN = 1;
export const CLIP_MAX = 60;
export const TITLE_MAX = 80;
export const DEVICE_ROUND_MAX = 2 * 1024 * 1024; // a device round's upload (.rcgr)

// view: a player's own view, the game camera as that player had it; only where the viewer may load it, else
// played as FOLLOW on the same player
export type ClipCam = "follow" | "auto" | "spot" | "view";
export const CLIP_CAMS: readonly ClipCam[] = ["follow", "view", "auto", "spot"];
export const NAME_MAX = 64;
const PLACE_MAX = 100000; // grid units: the engine's own limit on a place

export type Point = [number, number, number];

export interface ClipCamera {
  cam: ClipCam;
  player?: number; // FOLLOW, VIEW: a record id
  name?: string; // FOLLOW, VIEW: the player's name (the round's player of that name where the id is not known: a tronstats clip's focus)
  eye?: Point; // SPOT: where the camera stands
  target?: Point; // SPOT: the point it looks at
  fov?: number; // SPOT: degrees
  view?: ClipView; // FOLLOW: its maker's own camera settings
}

// the game's cameras that follow a cycle, by the names replayCamera takes
export type ViewMode = "custom" | "inside" | "follow" | "smart" | "server" | "smartin";
export const VIEW_MODES: readonly ViewMode[] = ["custom", "inside", "follow", "smart", "server", "smartin"];

// a player's own camera settings, as a clip keeps them (the Camera settings tab's rows: START_CAM_1, START_FOV_1, the
// CAMERA_CUSTOM_* and CAMERA_GLANCE_* rows, CAMERA_IN_TURN_SPEED). The pitches are the game's slopes (a tilt of
// 30 degrees down is -0.577). The glances are the glance camera's place, not glances made in the match
export interface ClipView {
  mode: ViewMode;
  fov: number;
  back: number;
  rise: number;
  backSpeed: number;
  riseSpeed: number;
  pitch: number;
  turn: number;
  turn180: number;
  zoom: number;
  gBack: number;
  gRise: number;
  gBackSpeed: number;
  gRiseSpeed: number;
  gPitch: number;
  inTurn: number;
}

type ViewNumber = Exclude<keyof ClipView, "mode">;

// each value's game setting and range (the platform takes the same ranges: ClipEndpoints.cs). A value outside its range
// is set to the nearest end when a player's settings are read; the platform refuses a view with one
export const VIEW_FIELDS: ReadonlyArray<{ key: ViewNumber; setting: string; engine: string; min: number; max: number }> = [
  { key: "fov", setting: "START_FOV_1", engine: "fov", min: 30, max: 160 },
  { key: "back", setting: "CAMERA_CUSTOM_BACK", engine: "back", min: 0, max: 100 },
  { key: "rise", setting: "CAMERA_CUSTOM_RISE", engine: "rise", min: 0, max: 100 },
  { key: "backSpeed", setting: "CAMERA_CUSTOM_BACK_FROMSPEED", engine: "back_speed", min: 0, max: 3 },
  { key: "riseSpeed", setting: "CAMERA_CUSTOM_RISE_FROMSPEED", engine: "rise_speed", min: 0, max: 3 },
  { key: "pitch", setting: "CAMERA_CUSTOM_PITCH", engine: "pitch", min: -60, max: 60 },
  { key: "turn", setting: "CAMERA_CUSTOM_TURN_SPEED", engine: "turn", min: 0, max: 100 },
  { key: "turn180", setting: "CAMERA_CUSTOM_TURN_SPEED_180", engine: "turn_180", min: 0, max: 20 },
  { key: "zoom", setting: "CAMERA_CUSTOM_ZOOM", engine: "zoom", min: 0, max: 5 },
  { key: "gBack", setting: "CAMERA_GLANCE_BACK", engine: "glance_back", min: 0, max: 100 },
  { key: "gRise", setting: "CAMERA_GLANCE_RISE", engine: "glance_rise", min: 0, max: 100 },
  { key: "gBackSpeed", setting: "CAMERA_GLANCE_BACK_FROMSPEED", engine: "glance_back_speed", min: 0, max: 3 },
  { key: "gRiseSpeed", setting: "CAMERA_GLANCE_RISE_FROMSPEED", engine: "glance_rise_speed", min: 0, max: 3 },
  { key: "gPitch", setting: "CAMERA_GLANCE_PITCH", engine: "glance_pitch", min: -60, max: 60 },
  { key: "inTurn", setting: "CAMERA_IN_TURN_SPEED", engine: "in_turn", min: 0, max: 200 }
];

export type ClipKind = "room" | "pickup" | "device" | "tournament";

// where a clip comes from, as POST /v1/clips takes it
export type ClipOrigin =
  // recordId (room and device): the player's own record id in the round, never sent; a PLAYER'S VIEW clip on it is their
  // own view, which publishing shares in that clip
  | { kind: "room"; roundId: number; recordId?: number | null }
  | { kind: "pickup"; matchId: string; round: number }
  | { kind: "tournament"; file: string } // the round's fileUrl (tournamentOrigin)
  // recordId: the player's own record id in the round; view: the round's view file on this device, uploaded
  // with the clip (the platform keeps the player's own view only while their setting is on)
  | { kind: "device"; mode: string | null; server: string; startedAt: number; bytes: () => Promise<ArrayBuffer | null>; recordId?: number | null; view?: () => Promise<ArrayBuffer | null> };

export interface ClipWindow {
  from: number;
  to: number;
}

// a tournament clip's match: its two teams (as the event has them now) and their rosters' names
export interface ClipTeam {
  name: string;
  tag: string;
  colour: string; // #rrggbb
  roster: string[];
}

export interface ClipMatch {
  a: ClipTeam;
  b: ClipTeam;
}

// GET /v1/me/clips: one of the player's clips
export interface MyClip {
  id: string;
  token: string;
  url: string;
  kind: ClipKind;
  title: string;
  from: number;
  to: number;
  camera: ClipCamera;
  createdAt: number; // unix seconds
  mode: string | null;
  startedAt: number | null;
  place: string;
  players: string[];
  pickupMatchId: string | null;
}

// GET /v1/clips/by-token/{token}: a clip as anyone with the link sees it
export interface ClipInfo {
  id: string | null; // the clip's number (its link's campaign, clips.ts clipLink); null: a platform that does not say it
  title: string;
  kind: ClipKind;
  from: number;
  to: number;
  camera: ClipCamera;
  createdAt: number;
  by: string | null;
  mode: string | null;
  startedAt: number | null;
  place: string;
  pack: string | null; // the pack's version (?v=)
  round: { roundId: number } | { pickup: { matchId: string; round: number } } | { tournament: { file: string } } | null;
  match: ClipMatch | null; // a tournament clip's teams; null for any other clip, and when the event shows none
  // the clip's pack is its window only, and the whole round is still there (GET .../round) or gone. null: an older
  // platform, whose clip pack is the whole round
  rest: boolean | null;
  // the record ids whose own view this viewer may load (GET .../views): the clip's player's, or none
  views: number[];
}

// GET /v1/me/tronstats-clips
export interface TronstatsClip {
  id: string;
  title: string;
  mode: string | null;
  kills: number | null;
  createdAt: number | null;
  seconds: number | null;
  focus: string | null;
  tronstatsUrl: string;
  pickup: { matchId: string; round: number; from: number; to: number } | null;
  published: boolean; // false: on tronstats only its owner sees it (this list is the owner's alone)
}

export interface TronstatsClips {
  linked: boolean;
  nickname: string | null;
  clips: TronstatsClip[];
}

// ---- the window ---------------------------------------------------------------------------------

const tenth = (x: number) => Math.round(x * 10) / 10;
const clamp = (x: number, lo: number, hi: number) => Math.max(lo, Math.min(hi, x));

// CLIP pressed at `now` in a round of `length` seconds: the last `seconds` up to now (at least 1 s, inside the round)
export function defaultWindow(now: number, length: number, seconds: number): ClipWindow {
  const len = Math.max(0, length);
  const to = clamp(Math.max(now, Math.min(len, CLIP_MIN)), 0, len);
  const from = Math.max(0, to - seconds);
  return fitWindow({ from, to }, len);
}

// a window kept inside the round and 1 to 60 s long (a round shorter than 1 s: the whole round)
export function fitWindow(w: ClipWindow, length: number): ClipWindow {
  const len = Math.max(0, length);
  let from = clamp(Math.min(w.from, w.to), 0, len);
  let to = clamp(Math.max(w.from, w.to), 0, len);
  if (to - from > CLIP_MAX) to = from + CLIP_MAX;
  if (to - from < CLIP_MIN) {
    to = Math.min(len, from + CLIP_MIN);
    from = Math.max(0, to - CLIP_MIN);
  }
  return { from: tenth(from), to: tenth(to) };
}

// one handle moved to `t`: the other stays; the moved one stops at 1 s from it and at 60 s
export function moveEdge(w: ClipWindow, edge: "from" | "to", t: number, length: number): ClipWindow {
  const len = Math.max(0, length);
  if (edge === "from") {
    const from = clamp(t, Math.max(0, w.to - CLIP_MAX), Math.max(0, w.to - CLIP_MIN));
    return { from: tenth(from), to: w.to };
  }
  const to = clamp(t, Math.min(len, w.from + CLIP_MIN), Math.min(len, w.from + CLIP_MAX));
  return { from: w.from, to: tenth(to) };
}

// the whole window moved by `d` seconds, its length kept, inside the round
export function shiftWindow(w: ClipWindow, d: number, length: number): ClipWindow {
  const span = w.to - w.from;
  const from = clamp(w.from + d, 0, Math.max(0, length - span));
  return { from: tenth(from), to: tenth(from + span) };
}

export function clipSeconds(w: ClipWindow): number {
  return Math.max(0, tenth(w.to - w.from));
}

// the viewer's track for a clip alone: its length, the time in it, and the events inside it, from the clip's start
export function clipTrack<E extends { t: number }>(w: ClipWindow, time: number, events: readonly E[]): { length: number; time: number; events: E[] } {
  const length = clipSeconds(w);
  return {
    length,
    time: Math.max(0, Math.min(length, time - w.from)),
    events: events.filter((e) => e.t >= w.from && e.t <= w.to).map((e) => ({ ...e, t: e.t - w.from }))
  };
}

// where a round's record begins to move: its first cycle's first state. 0 unless the recording player joined well after
// the start (their record has the cycles standing still until then)
export function recordLead(paths: ReadonlyMap<number, readonly number[]> | null | undefined): number {
  let first = Infinity;
  for (const p of paths?.values() ?? []) if (p.length) first = Math.min(first, p[0]);
  return Number.isFinite(first) && first > 5 ? tenth(first) : 0;
}

// the preview's loop: where the clock goes when it leaves the window (null: it stays)
export function loopSeek(time: number, w: ClipWindow, atEnd: boolean): number | null {
  if (time < w.from - 0.25 || time >= w.to || (atEnd && time >= w.to - 0.05)) return w.from;
  return null;
}

// ---- the camera -----------------------------------------------------------------------------------

// the cameras of clips saved before, as the nearest one now: the views of the whole arena play as AUTO
const OLD_CAMS: Record<string, ClipCam> = { arena: "auto", orbit: "auto", wide: "auto" };

const pointOf = (v: unknown): Point | null =>
  Array.isArray(v) && v.length === 3 && v.every((x) => typeof x === "number" && Number.isFinite(x) && Math.abs(x) <= PLACE_MAX) ? [v[0], v[1], v[2]] : null;

// a saved view as the platform keeps it: every value there and in its range, else none (a plain FOLLOW)
export function readView(v: unknown): ClipView | null {
  if (!v || typeof v !== "object") return null;
  const o = v as Record<string, unknown>;
  if (typeof o.mode !== "string" || !(VIEW_MODES as readonly string[]).includes(o.mode)) return null;
  const out = { mode: o.mode as ViewMode } as ClipView;
  for (const f of VIEW_FIELDS) {
    const x = o[f.key];
    if (typeof x !== "number" || !Number.isFinite(x) || x < f.min || x > f.max) return null;
    out[f.key] = x;
  }
  return out;
}

// START_CAM_1's number as a camera that follows a cycle (eCamera.h eCamMode; the free camera follows none: custom)
const START_MODES: Record<string, ViewMode> = { "0": "inside", "1": "custom", "3": "follow", "4": "smart", "5": "server", "6": "smartin" };

// a player's own camera settings as a view (get: a game setting's value, null when the client has none); the values
// to three places, each moved into its range
export function viewOfSettings(get: (name: string) => string | null): ClipView {
  const out = { mode: START_MODES[(get("START_CAM_1") ?? "").trim()] ?? "custom" } as ClipView;
  for (const f of VIEW_FIELDS) {
    const raw = get(f.setting);
    const n = raw === null || raw.trim() === "" ? NaN : Number(raw);
    const x = Number.isFinite(n) ? n : f.key === "fov" ? 90 : f.min;
    out[f.key] = Math.round(Math.max(f.min, Math.min(f.max, x)) * 1000) / 1000 + 0;
  }
  return out;
}

// REPLAY_CAMERA_VIEW's value (eCamera.cpp): "<key>=<number>" entries split by ";"; "" for the replay's stock camera
export function viewSetting(v: ClipView | null | undefined): string {
  if (!v) return "";
  return VIEW_FIELDS.map((f) => f.engine + "=" + v[f.key]).join(";");
}

// a camera from its parts, as the platform keeps it: a SPOT without its eye and target is AUTO, a name is cut to NAME_MAX
export function clipCameraOf(cam: string, o: { player?: number | null; name?: string | null; eye?: unknown; target?: unknown; fov?: number | null; view?: unknown } = {}): ClipCamera {
  const c: ClipCam = (CLIP_CAMS as readonly string[]).includes(cam) ? (cam as ClipCam) : OLD_CAMS[cam] ?? "auto";
  if (c === "view") {
    // VIEW: its player only; the player's own camera comes from the view file, not a saved copy
    const out: ClipCamera = { cam: "view" };
    if (o.player !== null && o.player !== undefined && Number.isInteger(o.player) && o.player >= 0 && o.player <= 65535) out.player = o.player;
    const name = typeof o.name === "string" ? o.name.trim().slice(0, NAME_MAX) : "";
    if (name) out.name = name;
    return out;
  }
  if (c === "follow") {
    const out: ClipCamera = { cam: "follow" };
    if (o.player !== null && o.player !== undefined && Number.isInteger(o.player) && o.player >= 0 && o.player <= 65535) out.player = o.player;
    const name = typeof o.name === "string" ? o.name.trim().slice(0, NAME_MAX) : "";
    if (name) out.name = name;
    const view = readView(o.view);
    if (view) out.view = view;
    return out;
  }
  if (c === "spot") {
    const eye = pointOf(o.eye);
    const target = pointOf(o.target);
    if (!eye || !target || (eye[0] === target[0] && eye[1] === target[1] && eye[2] === target[2])) return { cam: "auto" };
    const out: ClipCamera = { cam: "spot", eye, target };
    if (typeof o.fov === "number" && Number.isFinite(o.fov) && o.fov >= 10 && o.fov <= 150) out.fov = Math.round(o.fov * 10) / 10;
    return out;
  }
  return { cam: "auto" };
}

// PLAYER'S VIEW on the maker's own cycle ("My POV"): publishing the clip shares their view in it with anyone who has
// the link (the platform's ReplayViews gives it for the clip's window only)
export function isOwnPov(cam: ClipCam, follow: number | null, origin: ClipOrigin | null | undefined): boolean {
  return cam === "view" && follow !== null && (origin?.kind === "room" || origin?.kind === "device") && origin.recordId === follow;
}

// ---- the requests ---------------------------------------------------------------------------------

export function cleanTitle(title: string): string {
  return title.replace(/\s+/g, " ").trim().slice(0, TITLE_MAX);
}

// a pickup match's id as the platform gave it: its digits as a number
function matchIdValue(id: string): string | number {
  return /^\d{1,15}$/.test(id) ? Number(id) : id;
}

// POST /v1/clips: the JSON body (a device round: the `clip` part, its round goes as the `round` part)
export function clipBody(origin: ClipOrigin, w: ClipWindow, camera: ClipCamera, title: string): Record<string, unknown> {
  const base = { from: w.from, to: w.to, camera, title: cleanTitle(title) };
  if (origin.kind === "room") return { room: { roundId: origin.roundId }, ...base };
  if (origin.kind === "pickup") return { pickup: { matchId: matchIdValue(origin.matchId), round: origin.round }, ...base };
  if (origin.kind === "tournament") return { tournament: { file: origin.file }, ...base };
  const recordId = origin.recordId !== null && origin.recordId !== undefined && origin.recordId >= 0 ? { recordId: origin.recordId } : {};
  return { device: { mode: origin.mode, server: origin.server, startedAt: origin.startedAt, ...recordId }, ...base };
}

// a tournament replay's round as POST /v1/clips takes it: its fileUrl (/tournament-replays/<folder>/<name>/<file>; a live
// event's round has the address of its place in its game's pack), from the root whatever the platform's address before
// it; null: not a tournament round's file (a chat, a pack, another viewer's round)
export function tournamentOrigin(fileUrl: string): ClipOrigin | null {
  const m = /^(?:https?:\/\/[^/]+)?(\/tournament-replays\/[^/?#]+\/[^/?#]+\/[^/?#]+)$/.exec(fileUrl);
  return m && !/\.(?:rcgp|jsonl)$/.test(m[1]) ? { kind: "tournament", file: m[1] } : null;
}

// ---- the answers ----------------------------------------------------------------------------------

const str = (v: unknown): string | null => (typeof v === "string" ? v : null);
const num = (v: unknown): number | null => (typeof v === "number" && Number.isFinite(v) ? v : null);
const idOf = (v: unknown): string | null => (typeof v === "string" && v ? v : typeof v === "number" && Number.isFinite(v) ? String(v) : null);
const kindOf = (v: unknown): ClipKind | null => (v === "room" || v === "pickup" || v === "device" || v === "tournament" ? v : null);

export function readCamera(v: unknown): ClipCamera {
  const o = v && typeof v === "object" ? (v as Record<string, unknown>) : {};
  return clipCameraOf(str(o.cam) ?? "auto", { player: num(o.player), name: str(o.name), eye: o.eye, target: o.target, fov: num(o.fov), view: o.view });
}

// from and to as a window, or null when they are not one
function windowOf(o: Record<string, unknown>): ClipWindow | null {
  const from = num(o.from);
  const to = num(o.to);
  if (from === null || to === null || from < 0 || to <= from) return null;
  return { from, to };
}

export function readClip(v: unknown): MyClip | null {
  if (!v || typeof v !== "object") return null;
  const o = v as Record<string, unknown>;
  const id = idOf(o.id);
  const token = str(o.token);
  const w = windowOf(o);
  if (!id || !token || !w) return null;
  return {
    id,
    token,
    url: str(o.url) ?? "/clip/" + token,
    kind: kindOf(o.kind) ?? "room",
    title: str(o.title) ?? "",
    ...w,
    camera: readCamera(o.camera),
    createdAt: num(o.createdAt) ?? 0,
    mode: str(o.mode),
    startedAt: num(o.startedAt),
    place: str(o.place) ?? "",
    players: Array.isArray(o.players) ? o.players.filter((p): p is string => typeof p === "string") : [],
    pickupMatchId: idOf(o.pickupMatchId)
  };
}

export function readClips(v: unknown): MyClip[] {
  const list = v && typeof v === "object" ? (v as { clips?: unknown }).clips : null;
  if (!Array.isArray(list)) return [];
  return list.map(readClip).filter((c): c is MyClip => c !== null);
}

const PLAIN_TEAM_COLOUR = "#2b333f"; // a team with no colour of its own (marks.ts PLAIN_COLOUR)

function readClipTeam(v: unknown): ClipTeam | null {
  if (!v || typeof v !== "object") return null;
  const o = v as Record<string, unknown>;
  const name = str(o.name);
  const colour = str(o.colour);
  if (!name) return null;
  return {
    name,
    tag: str(o.tag) ?? "",
    colour: colour && /^#[0-9a-f]{6}$/i.test(colour) ? colour : PLAIN_TEAM_COLOUR,
    roster: Array.isArray(o.roster) ? o.roster.filter((x): x is string => typeof x === "string") : []
  };
}

export function readClipInfo(v: unknown): ClipInfo | null {
  if (!v || typeof v !== "object") return null;
  const o = v as Record<string, unknown>;
  const w = windowOf(o);
  if (!w) return null;
  let round: ClipInfo["round"] = null;
  const r = o.round && typeof o.round === "object" ? (o.round as Record<string, unknown>) : null;
  if (r) {
    const roundId = num(r.roundId);
    const p = r.pickup && typeof r.pickup === "object" ? (r.pickup as Record<string, unknown>) : null;
    const matchId = p ? idOf(p.matchId) : null;
    const n = p ? num(p.round) : null;
    const tour = r.tournament && typeof r.tournament === "object" ? str((r.tournament as Record<string, unknown>).file) : null;
    if (matchId && n !== null) round = { pickup: { matchId, round: n } };
    else if (tour) round = { tournament: { file: tour } };
    else if (roundId !== null) round = { roundId };
  }
  return {
    id: idOf(o.id),
    title: str(o.title) ?? "",
    kind: kindOf(o.kind) ?? (round && "pickup" in round ? "pickup" : "room"),
    ...w,
    camera: readCamera(o.camera),
    createdAt: num(o.createdAt) ?? 0,
    by: str(o.by),
    mode: str(o.mode),
    startedAt: num(o.startedAt),
    place: str(o.place) ?? "",
    pack: idOf(o.pack),
    round,
    match: readClipMatch(o.match),
    rest: typeof o.rest === "boolean" ? o.rest : null,
    views: Array.isArray(o.views) ? o.views.filter((x): x is number => Number.isInteger(x) && x >= 0) : []
  };
}

// both teams, or none: one known side would name the other by its record
function readClipMatch(v: unknown): ClipMatch | null {
  if (!v || typeof v !== "object") return null;
  const a = readClipTeam((v as Record<string, unknown>).a);
  const b = readClipTeam((v as Record<string, unknown>).b);
  return a && b ? { a, b } : null;
}

const TRONSTATS = /^https:\/\/tronstats\.gg\//;

export function readTronstats(v: unknown): TronstatsClips {
  const o = v && typeof v === "object" ? (v as Record<string, unknown>) : {};
  const linked = o.linked === true;
  const clips: TronstatsClip[] = [];
  for (const c of Array.isArray(o.clips) ? o.clips : []) {
    if (!c || typeof c !== "object") continue;
    const x = c as Record<string, unknown>;
    const id = idOf(x.id);
    const url = str(x.tronstatsUrl);
    // only a link to tronstats itself opens from the page
    if (!id || !url || !TRONSTATS.test(url)) continue;
    let pickup: TronstatsClip["pickup"] = null;
    const p = x.pickup && typeof x.pickup === "object" ? (x.pickup as Record<string, unknown>) : null;
    if (p) {
      const matchId = idOf(p.matchId);
      const round = num(p.round);
      const w = windowOf(p);
      if (matchId && round !== null && w) pickup = { matchId, round, ...w };
    }
    clips.push({ id, title: str(x.title) ?? "", mode: str(x.mode), kills: num(x.kills), createdAt: num(x.createdAt), seconds: num(x.seconds), focus: str(x.focus), tronstatsUrl: url, pickup, published: x.published !== false });
  }
  return { linked, nickname: linked ? str(o.nickname) : null, clips: linked ? clips : [] };
}

// ---- drafts (Clips v2) -----------------------------------------------------------------------------
// The clip key in a game marks a draft: the last seconds up to the press in the round that plays. It is kept on this
// device (liveClips.ts) until the player opens it in Replays, Clips, sets the camera and saves it. A draft names
// the game, not its round file (the room uploads the round when it ends; this device's recording comes at the round's
// end too): when it opens, the round is the one that ran at the press, and the window ends at the press's game time.

export const DRAFT_MAX = 40;
export const DRAFT_DAYS = 8; // the rooms keep a player's games 7 days

export interface ClipDraft {
  id: string;
  at: number; // ms, the press
  gameTime: number; // the round's game time at the press (the record's clock is game time less its start)
  seconds: number; // kept before the press
  kind: "room" | "device" | "pickup"; // room: one of our rooms recorded it; pickup: a pickup server, whose matches the
  // platform keeps (Replays, pickup matches); the device's copy is looked for too
  serverId: string | null; // the platform's room
  mode?: PickupMode | null; // pickup: the server's mode, which its match is looked for in
  server: string; // its name
  address: string; // the signalling URL
  self: string | null; // the player's name then (colour codes taken out): FOLLOW's first choice
  follow?: string | null; // the name of the player the camera followed then, a spectator's or a dead player's: before self
  round?: number | null; // this device's recording of the round: its unixTime (else the round is found by the press)
}

// the stored list read back: drafts of the wrong shape and old ones left out, newest first, at most DRAFT_MAX
export function readDrafts(v: unknown, now: number): ClipDraft[] {
  if (!Array.isArray(v)) return [];
  const out: ClipDraft[] = [];
  for (const x of v) {
    if (!x || typeof x !== "object") continue;
    const o = x as Record<string, unknown>;
    const id = str(o.id);
    const at = num(o.at);
    const gameTime = num(o.gameTime);
    const seconds = num(o.seconds);
    if (!id || at === null || gameTime === null || seconds === null || seconds <= 0) continue;
    if (at > now + 60_000 || now - at > DRAFT_DAYS * 86_400_000) continue;
    const kind = o.kind === "device" ? "device" : o.kind === "pickup" ? "pickup" : "room";
    const mode = o.mode === "fort" || o.mode === "tst" || o.mode === "sbt" ? o.mode : null;
    out.push({ id, at, gameTime, seconds, kind, serverId: str(o.serverId), server: str(o.server) ?? "", address: str(o.address) ?? "", self: str(o.self), ...(str(o.follow) ? { follow: str(o.follow) } : {}), ...(num(o.round) !== null ? { round: num(o.round) } : {}), ...(kind === "pickup" ? { mode } : {}) });
  }
  return out.sort((p, q) => q.at - p.at).slice(0, DRAFT_MAX);
}

// a pickup server's mode by its name (the pickup servers say "#pickup", then their mode: "| Fort |", "| TST |",
// "| SBT |"); null for any other server, and for a mode the pickup matches do not have (2s)
export function pickupServerMode(name: string): PickupMode | null {
  const n = name.toLowerCase();
  if (!n.includes("#pickup")) return null;
  const rest = n.slice(n.indexOf("#pickup") + 7);
  if (/\bsbt\b|sumobar/.test(rest)) return "sbt";
  if (/\btst\b|team ?sumo/.test(rest)) return "tst";
  if (/\bfort\b|fortress/.test(rest)) return "fort";
  return null;
}

// the pickup match a pickup draft was pressed in: its mode, running at the press (a minute either way: the log's clock),
// with the player among its players (their name at the press); -1 for none
export function pickupAtPress(matches: readonly PickupMatch[], at: number, mode: PickupMode | null | undefined, self: string | null): number {
  const key = (s: string) => s.replace(/0x[0-9a-fA-F]{6}/g, "").trim().toLowerCase();
  const me = self ? key(self) : null;
  return matches.findIndex(
    (m) =>
      m.startedAt * 1000 - 60_000 <= at &&
      at <= m.endedAt * 1000 + 60_000 &&
      (!mode || pickupModeOf(m.mode ?? m.room) === mode || pickupModeOf(m.room.replace(/^pickup /i, "")) === mode) &&
      (!me || m.teams.some((t) => t.players.some((p) => key(p) === me)))
  );
}

// the round that ran at the press: [startedAt, endedAt] in ms, the latest that started before it; else one a moment off
// (the room ends a round a little after its last event, the clocks differ a little); -1 for none
export function roundAtPress(rounds: readonly { startedAt: number; endedAt: number }[], at: number): number {
  const pick = (early: number, late: number) => {
    let best = -1;
    rounds.forEach((r, i) => {
      if (r.startedAt - early <= at && at <= r.endedAt + late && (best < 0 || r.startedAt >= rounds[best].startedAt)) best = i;
    });
    return best;
  };
  const exact = pick(0, 0);
  return exact >= 0 ? exact : pick(1000, 3000);
}

// who a press is of (App.tsx, the draft): the local player, and the player the camera followed then when that was
// another (getState().watching: a spectator's, or a dead player's), whom the clip FOLLOWs first; the game's names
// diedInWindow: the player's own death is less than the clip's seconds before the press (they are in the clip): the clip
// follows them, not the teammate or the killer the camera went to
export function pressNames(players: readonly { id: number; name: string; local: boolean }[], watching: number | null | undefined, diedInWindow = false): { self: string | null; follow: string | null } {
  if (diedInWindow) watching = null;
  const me = players.find((p) => p.local);
  const watched = watching === null || watching === undefined ? undefined : players.find((p) => p.id === watching && !p.local);
  return { self: me ? me.name : null, follow: watched ? watched.name : null };
}

// what the clip key says in a game (components/ClipNote.tsx). gt: the game time; since: the game time from which the game
// is recorded (the round's start where our rooms record it), null: it is not recorded now
export type ClipSay =
  | { kind: "kept"; seconds: number; short: "round" | "recording" | null; last?: boolean; pickup?: boolean } // pickup: in Replays once the pickup match is over; short: fewer than asked, the round or the recording is younger; last: the end of the round before
  | { kind: "wait"; why?: NotRecording } // recorded, but no round is now; why: the game says why (absent: it does not, or the round is too new)
  | { kind: "off" } // not recorded: the key again turns the recording on
  | { kind: "on" } // turned on
  | { kind: "local" }; // a game on this computer (Training): the client records network games only

export type NotRecording = "off" | "between" | "dropped"; // getState().recordWhy

export function clipSay(gt: number | null, recorded: boolean, since: number | null, seconds: number, why?: NotRecording | null): ClipSay {
  if (!recorded) return { kind: "off" };
  if (since === null && why) return { kind: "wait", why };
  if (gt === null || since === null || gt - Math.max(0, since) < CLIP_MIN) return { kind: "wait" };
  // from the round's GO: the countdown is recorded too, but is no part of the round to the player
  const have = gt - Math.max(0, since);
  if (have >= seconds) return { kind: "kept", seconds, short: null };
  return { kind: "kept", seconds: Math.max(1, Math.floor(have)), short: since < 1 ? "round" : "recording" };
}

// the key in the first moments of a round (or in its countdown) means the end of the round before, where a few seconds ago
// one ended that is recorded
export const LAST_ROUND_MS = 12_000;
// recording: a round is recorded now (between two rounds none is, and gt is still the old round's)
export function clipLastRound(gt: number | null, recording: boolean, ended: { start: number; end: number; at: number } | null, now: number, seconds: number): ClipSay | null {
  if (!ended || now - ended.at > LAST_ROUND_MS || (recording && gt !== null && gt >= 3)) return null;
  const have = ended.end - Math.max(0, ended.start);
  return have >= CLIP_MIN ? { kind: "kept", seconds: Math.min(seconds, Math.max(1, Math.floor(have))), short: null, last: true } : null;
}

// what a press is made of (App.tsx; on the desktop client a press with the page closed too, heldModel.ts): the game's
// state at the press (getState(): gametime, recordSince, recordUnix, recordWhy), where the game is recorded, and the
// round that ended last while this device recorded
export interface PressFacts {
  now: number; // ms, the press
  gt: number | null;
  room: boolean; // one of our rooms records the game
  device: boolean; // this device records it (Recent games)
  pickup?: PickupMode | null; // a pickup server (pickupServerMode): its matches are recorded, in this mode
  seconds: number; // SECONDS KEPT
  ended: { unixTime: number; start: number; end: number; at: number } | null;
  recordSince?: number | null; // undefined: an older client, which says nothing of it
  recordUnix?: number | null;
  recordWhy?: NotRecording | null;
  offBefore: boolean; // the press before said "off": this one turns the recording on
}

// the draft's place: the room, its name, the address, the names at the press (colour codes taken out)
export interface PressPlace {
  serverId: string | null;
  server: string;
  address: string;
  self: string | null;
  follow: string | null;
}

// what a press says, its draft (without its id) where it keeps one, whether it turns this device's recording on
// (turnOn, the page's setting) and whether the game's RECORD_LOCAL must be set again (recordConfig)
export function clipPress(f: PressFacts, place: PressPlace): { say: ClipSay; draft: Omit<ClipDraft, "id"> | null; turnOn: boolean; recordConfig: boolean } {
  let say: ClipSay;
  let turnOn = false;
  let recordConfig = false;
  // where the game is recorded elsewhere (one of our rooms, a pickup match): from the round's start
  const elsewhere = f.room || !!f.pickup;
  if (!elsewhere && !f.device && f.offBefore) {
    turnOn = true;
    say = { kind: "on" };
  } else {
    // an older client says nothing of when its recording began: the round's start
    const since = f.device ? (f.recordSince === undefined ? 0 : f.recordSince) : null;
    // the longer one, where both record
    say =
      (f.device ? clipLastRound(f.gt, since !== null, f.ended, f.now, f.seconds) : null) ??
      clipSay(f.gt, elsewhere || f.device, elsewhere ? Math.min(0, since ?? 0) : since, f.seconds, elsewhere ? null : f.recordWhy);
    // the page's choice is on and the game's setting is off (it never got it): on again now
    recordConfig = say.kind === "wait" && say.why === "off";
  }
  const last = say.kind === "kept" && say.last ? f.ended : null;
  const draft: Omit<ClipDraft, "id"> | null =
    say.kind === "kept" && (last || f.gt !== null)
      ? {
          at: f.now,
          gameTime: last ? last.end : f.gt ?? 0,
          round: last ? last.unixTime : f.device ? f.recordUnix ?? null : null,
          seconds: say.seconds,
          // the room's copy first; this device's (at once, exact) before a pickup match's (when the match is in Replays)
          kind: last ? "device" : f.room ? "room" : f.device || !f.pickup ? "device" : "pickup",
          ...(f.pickup && !f.room && !f.device && !last ? { mode: f.pickup } : {}),
          serverId: place.serverId,
          server: place.server,
          address: place.address,
          self: place.self,
          ...(place.follow === null ? {} : { follow: place.follow })
        }
      : null;
  // a pickup match's draft: the clip is there once the match is in Replays
  if (draft?.kind === "pickup" && say.kind === "kept") say = { ...say, pickup: true };
  return { say, draft, turnOn, recordConfig };
}

// the draft's window on its round's clock: up to the press (game time less the record's start), its seconds before
export function draftWindow(d: Pick<ClipDraft, "gameTime" | "seconds">, start: number, length: number): ClipWindow {
  const to = Math.max(0, Math.min(length, d.gameTime - start));
  return fitWindow({ from: to - Math.min(CLIP_MAX, d.seconds), to }, length);
}

// ---- the video ------------------------------------------------------------------------------------
// Two choices, at 60 frames a second: the resolution (540p, 720p, 1080p, 1440p; drawn at that size, not
// scaled up) and a size limit (under 10 MB, under 100 MB, none). The bitrate comes from the clip's length so the file
// keeps under the limit, a fifth of it kept back (the encoder ran about 8% over its target), and never above the
// resolution's ceiling, so a short clip gets no absurd bitrate. No limit is for a video edit: its
// own, higher ceiling. Below a resolution's floor the
// picture breaks up: the CLIP panel then suggests a lower one (betterRes), and never changes it alone.
// 2160p only on the desktop client and only where the GPU's encoder takes it (desktopVideo.ts):
// its numbers scale from 1440p's as the others do (the ceiling with the pixels to the power 0.8, the floor with the
// pixels), no limit about 150 Mbit/s. Not offered elsewhere (offeredRes).

export type VideoRes = "540p" | "720p" | "1080p" | "1440p" | "2160p";
export type VideoLimit = "10" | "100" | "none";
export interface VideoChoice {
  res: VideoRes;
  limit: VideoLimit;
}

export const VIDEO_RES: readonly VideoRes[] = ["540p", "720p", "1080p", "1440p", "2160p"];
export const VIDEO_LIMITS: readonly VideoLimit[] = ["10", "100", "none"];
export const VIDEO_FPS = 60;
export const VIDEO_USE = 0.8; // the share of a limit the bitrate aims at
export const RES_SPEC: Record<VideoRes, { w: number; h: number; ceiling: number; floor: number; free: number }> = {
  "540p": { w: 960, h: 540, ceiling: 6_000_000, floor: 0, free: 15_000_000 },
  "720p": { w: 1280, h: 720, ceiling: 12_000_000, floor: 4_000_000, free: 25_000_000 },
  "1080p": { w: 1920, h: 1080, ceiling: 24_000_000, floor: 9_000_000, free: 50_000_000 },
  "1440p": { w: 2560, h: 1440, ceiling: 38_000_000, floor: 16_000_000, free: 80_000_000 },
  "2160p": { w: 3840, h: 2160, ceiling: 72_000_000, floor: 36_000_000, free: 150_000_000 }
};

// the resolutions a panel offers: 2160p only where the encoder said yes to it
export function offeredRes(support: Record<VideoRes, boolean> | null): VideoRes[] {
  return VIDEO_RES.filter((r) => r !== "2160p" || support?.[r] === true);
}
export const LIMIT_BYTES: Record<Exclude<VideoLimit, "none">, number> = { "10": 10_000_000, "100": 100_000_000 };
export const VIDEO_DEFAULT: VideoChoice = { res: "1080p", limit: "100" };

// bits a second for a clip of this length (1 to 60 s)
export function videoBitrate(c: VideoChoice, seconds: number): number {
  const ceiling = RES_SPEC[c.res].ceiling;
  if (c.limit === "none") return RES_SPEC[c.res].free;
  const len = Math.max(CLIP_MIN, Math.min(CLIP_MAX, seconds));
  return Math.floor(Math.min(ceiling, (LIMIT_BYTES[c.limit] * 8 * VIDEO_USE) / len));
}

// the file a choice makes, in bytes, about: the encoder runs a little over its target (5% measured)
export const VIDEO_OVER = 1.05;
export function videoBytes(c: VideoChoice, seconds: number): number {
  return (videoBitrate(c, seconds) * Math.max(0, seconds) * VIDEO_OVER) / 8;
}

export function isVideoRes(v: unknown): v is VideoRes {
  return v === "540p" || v === "720p" || v === "1080p" || v === "1440p" || v === "2160p";
}

export function isVideoLimit(v: unknown): v is VideoLimit {
  return v === "10" || v === "100" || v === "none";
}

// the resolution that looks better than the chosen one at this limit and length: the highest lower one whose bitrate
// is at its floor (else the lowest), among those the browser encodes; null when the chosen one is at its floor
export function betterRes(c: VideoChoice, seconds: number, can: (r: VideoRes) => boolean = () => true): VideoRes | null {
  if (videoBitrate(c, seconds) >= RES_SPEC[c.res].floor) return null;
  const lower = VIDEO_RES.slice(0, VIDEO_RES.indexOf(c.res)).filter(can);
  if (!lower.length) return null;
  return [...lower].reverse().find((r) => videoBitrate({ res: r, limit: c.limit }, seconds) >= RES_SPEC[r].floor) ?? lower[0];
}

// the setting saved before the two choices: BEST and SMALL
export function legacyVideo(v: string | null): VideoChoice | null {
  return v === "best" ? { res: "1440p", limit: "100" } : v === "small" ? { res: "720p", limit: "10" } : null;
}

// ---- files ----------------------------------------------------------------------------------------

// a file name from a title: letters, digits and dashes, never empty
export function fileStem(title: string, fallback: string): string {
  const s = title
    .normalize("NFKD")
    .replace(/[̀-ͯ]/g, "")
    .replace(/[^A-Za-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "")
    .slice(0, 48)
    .toLowerCase();
  return s || fallback;
}
