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

export const CLIP_MIN = 1;
export const CLIP_MAX = 60;
export const TITLE_MAX = 80;
export const DEVICE_ROUND_MAX = 2 * 1024 * 1024; // a device round's upload (.rcgr)

export type ClipCam = "follow" | "auto" | "spot";
export const CLIP_CAMS: readonly ClipCam[] = ["follow", "auto", "spot"];
export const NAME_MAX = 64;
const PLACE_MAX = 100000; // grid units: the engine's own limit on a place

export type Point = [number, number, number];

export interface ClipCamera {
  cam: ClipCam;
  player?: number; // FOLLOW: a record id
  name?: string; // FOLLOW: the player's name (the round's player of that name where the id is not known: a tronstats clip's focus)
  eye?: Point; // SPOT: where the camera stands
  target?: Point; // SPOT: the point it looks at
  fov?: number; // SPOT: degrees
}

export type ClipKind = "room" | "pickup" | "device" | "tournament";

// where a clip comes from, as POST /v1/clips takes it
export type ClipOrigin =
  | { kind: "room"; roundId: number }
  | { kind: "pickup"; matchId: string; round: number }
  | { kind: "tournament"; file: string } // the round's fileUrl (tournamentOrigin)
  | { kind: "device"; mode: string | null; server: string; startedAt: number; bytes: () => Promise<ArrayBuffer | null> };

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

// a camera from its parts, as the platform keeps it: a SPOT without its eye and target is AUTO, a name is cut to NAME_MAX
export function clipCameraOf(cam: string, o: { player?: number | null; name?: string | null; eye?: unknown; target?: unknown; fov?: number | null } = {}): ClipCamera {
  const c: ClipCam = (CLIP_CAMS as readonly string[]).includes(cam) ? (cam as ClipCam) : OLD_CAMS[cam] ?? "auto";
  if (c === "follow") {
    const out: ClipCamera = { cam: "follow" };
    if (o.player !== null && o.player !== undefined && Number.isInteger(o.player) && o.player >= 0 && o.player <= 65535) out.player = o.player;
    const name = typeof o.name === "string" ? o.name.trim().slice(0, NAME_MAX) : "";
    if (name) out.name = name;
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
  return { device: { mode: origin.mode, server: origin.server, startedAt: origin.startedAt }, ...base };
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
  return clipCameraOf(str(o.cam) ?? "auto", { player: num(o.player), name: str(o.name), eye: o.eye, target: o.target, fov: num(o.fov) });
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
    rest: typeof o.rest === "boolean" ? o.rest : null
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
    clips.push({ id, title: str(x.title) ?? "", mode: str(x.mode), kills: num(x.kills), createdAt: num(x.createdAt), seconds: num(x.seconds), focus: str(x.focus), tronstatsUrl: url, pickup });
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
  kind: "room" | "device"; // room: one of our rooms recorded it (the device's copy is looked for too)
  serverId: string | null; // the platform's room
  server: string; // its name
  address: string; // the signalling URL
  self: string | null; // the player's name then (colour codes taken out): FOLLOW's first choice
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
    out.push({ id, at, gameTime, seconds, kind: o.kind === "device" ? "device" : "room", serverId: str(o.serverId), server: str(o.server) ?? "", address: str(o.address) ?? "", self: str(o.self), ...(num(o.round) !== null ? { round: num(o.round) } : {}) });
  }
  return out.sort((p, q) => q.at - p.at).slice(0, DRAFT_MAX);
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

// what the clip key says in a game (components/ClipNote.tsx). gt: the game time; since: the game time from which the game
// is recorded (the round's start where our rooms record it), null: it is not recorded now
export type ClipSay =
  | { kind: "kept"; seconds: number; short: "round" | "recording" | null; last?: boolean } // short: fewer than asked, the round or the recording is younger; last: the end of the round before
  | { kind: "wait" } // recorded, but no round runs
  | { kind: "off" } // not recorded: the key again turns the recording on
  | { kind: "on" }; // turned on

export function clipSay(gt: number | null, recorded: boolean, since: number | null, seconds: number): ClipSay {
  if (!recorded) return { kind: "off" };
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
