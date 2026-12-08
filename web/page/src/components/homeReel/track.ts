// The home menu's list of segments: the camera of a segment with beats, set every frame: still shots, moves only when
// they are steady and slow, as for a viewer on a couch; close enough to see the action past the names, and follow cams.
// - A follow segment with its player in the round (a cut, a defense hold, a comeback, a game win: every kind but the
//   holes and ganks) is a chase camera on the player's cycle while it lives (planChase), planned from the round's paths.
//   The game's own chase moves the player too much from side to side, at times off the screen. So the point looked at
//   is always straight ahead of the cycle (it stays
//   in the middle of the picture across; only the world turns round it), the eye is farther back and higher, and the
//   heading turns slowly (under CHASE_TURN degrees a second, smoothed). Near a beat of its own with another player (the
//   kill, the cut's victim) it eases out a little and toward the other one, the player still near the middle, and back.
//   After the player's crash it holds on the place, then pulls back slowly.
// - A center attack or a torpedo (CUSTOM_KINDS: one run into the other base) is the game's custom camera on the cycle instead
//   (planCustom): a fixed offset behind and above it, turning with
//   it, looking at the cycle (so it too stays in the middle across). It reads the speed of one straight run best; a
//   segment with turns and a victim to show is better seen from the chase, higher and wider.
// - Other segments are still views, fitted to the action near the moment (the beat's players over the 3 s before it,
//   not their whole way since the segment's start), from a low angle. A segment's beats are shown in at most two still
//   views. A static segment is one still view with a slow push in.
// - Between the two views (and from one segment to the next one of the same round when their windows are close: the
//   player then plays straight through, no fade) the camera travels: a near view by one glide, a far one by pulling back
//   to a wide view that holds both, holding it a moment, and pushing in. Every leg eases in and out (at rest at both
//   ends) and keeps under the caps: the eye MOVE_CAP units a second, the aim AIM_CAP degrees a second, the distance
//   ZOOM_CAP of itself a second. A move is never sped up to fit: without the time it needs, the wide view is held instead
//   (inside a segment, for the whole segment; between segments, the fade as before). Two places farther apart than one
//   wide view holds (it would show an empty dark arena) are the last choice: a cut. A chase or a custom camera is never
//   joined to the segment before or after (the fade).
// - No view of an empty place: a view also holds the beat's players on their way to it, and the second view comes once
//   the first has stayed its time, so it shows its players coming. A segment about a base keeps the action at the base
//   (its beats and the cycles near them) in one view all through.
// - The compass direction of a still view does not follow a cycle's heading: a view looks one way all through (only
//   the chase and the custom camera turn, with their cycle).
// Poses: the point looked at on the floor (c), the heading of the look on the floor (yaw, radians), the angle down
// (pitch, radians) and the eye's distance from the point (d).
import type { Beat } from "../../platform/homeModel";
import type { ShotSpec } from "../tournaments/history/replay/director";
import { BASE_KINDS, BEAT_FOV, freeBox, approachPoints, atBase, baseOf, basePoints, beatPoints, fitPose, groupBeats, lookOf, posAlong, type BeatRound, type Picture } from "./beats";
import { headingAt } from "./camera";

export type P = [number, number];
export type V3 = [number, number, number];

export interface Pose {
  c: P;
  yaw: number;
  pitch: number;
  d: number;
}

export const MOVE_CAP = 18; // units a second: the eye's fastest
export const AIM_CAP = 11; // degrees a second: the aim's fastest
export const ZOOM_CAP = 0.15; // of the distance a second: the zoom's fastest
export const LEG_LEAST = 1.5; // seconds: no leg is quicker ...
export const MOVE_LEAST = 2.5; // ... and no move
export const WIDE_HOLD = 0.8; // seconds the wide view is held between pulling back and pushing in
export const NEAR = 45; // units between two looks: one glide, no pull back
const ARRIVE = 0.7; // seconds: the second view is there this long before its beat ...
const LATEST = 0.1; // ... and this long at the latest
const STAY = 1.5; // the first view stays this long past its last beat when there is room ...
const STAY_LEAST = 0.5; // ... and this long at least (the crash, the explosion)
const PUSH = 0.94; // a static view ends this much of its first distance away (at the view that holds it all)
const PITCH_STATIC = 42;
const PITCH_FOLLOW = 38;
const WIDE_MOST = 200; // units between a segment's beats: one wide view holds them no farther apart
const STATIC_SPREAD = 130; // units: a static segment's beats spread wider are two views
const BASE_NEAR = 25; // units past a base's ring: what a view of the base holds of the players coming
const BASE_ACTION = 30; // units from a beat at a base: the cycles in the base this near are in its view
export const APPROACH = 3; // seconds of a beat's players on their way to it that a still view holds
const APPROACH_REACH = 60; // units from the beat's place: no farther
// the follow cameras (planChase, planCustom)
export const STILL_KINDS: ReadonlySet<string> = new Set(["hole", "gank", "last_two", "zone_push"]); // still views always
// the game's custom camera (planCustom): a center attack, a torpedo (one team's run at the other base, seen from it)
export const CUSTOM_KINDS: ReadonlySet<string> = new Set(["center", "torpedo"]);
const CHASE_LEAST = 2; // seconds of the player alive in the window: less is a still view
const CHASE_STEP = 1 / 30; // seconds between the planned poses
const CHASE_LEAD = 6; // units ahead of the cycle: the point looked at
const CHASE_BACK = 34; // units on the floor from the eye to the point looked at ...
const CHASE_HIGH = 15; // ... and the eye's height
const TRAVEL_BACK = 1.6; // seconds: the heading is the cycle's travel from this long before ...
const TRAVEL_AHEAD = 0.6; // ... to this long after
export const CHASE_TURN = 28; // degrees a second: the heading's fastest
const CHASE_SMOOTH = 0.7; // seconds: the heading's smoothing (one sigma), before and after the cap
const CHASE_SETTLE = 0.3; // seconds: the last smoothing of the angles and the distance (one sigma)
const CHASE_ROUND = 0.12; // seconds: the last smoothing of the point looked at (a turn's corner rounded, one sigma)
const CHASE_PAD = 2; // seconds planned before and after the window (the smoothing's edges)
const WIDEN_REACH = 45; // units from the player: a beat of its own this near, with another player, widens the chase
const WIDEN_IN = [1.6, 0.6]; // seconds before the beat: the widening starts, is full
const WIDEN_OUT = [0.8, 2]; // seconds after it: the widening starts to go, is gone
const WIDEN_BY = 0.6; // the distance grows by this share at the full widening ...
const WIDEN_PITCH = 6; // ... and the angle down by these degrees
const KEEP = 0.12; // of the free part's half width: the widened view keeps the player this near the middle at most
const AFTER_WAIT = 0.6; // seconds after the crash: the camera holds on its place (the explosion), then ...
export const AFTER_GLIDE = 2.5; // ... pulls back over this long ...
const AFTER_BY = 0.5; // ... by this share of its distance ...
const AFTER_PITCH = 10; // ... and these degrees steeper
const AFTER_REACH = 90; // units from the crash: the beats after it that the custom camera's view after it holds
const AFTER_CUT = 0.8; // seconds: the custom camera's glide to that view
const PITCH_AFTER = 34; // degrees: that view's angle down ...
const AFTER_NEAR = 20; // ... its least distance ...
const AFTER_MOST = 60; // ... and its most
const TRAVEL = 1.2; // seconds: the way a cycle goes is its travel over this long
// the move in on the entry (withEntry)
export const ENTRY_KINDS: ReadonlySet<string> = new Set(["hole", "gank"]); // kinds whose opening view may reframe
const ENTRY_LEAD = 0.3; // seconds before the first team going in: the reframe starts
const ENTRY_JOIN = 1.5; // seconds after the first going in: others going in near it are part of the entry ...
const ENTRY_NEAR = 40; // ... within this many units of it
const ACTION_REACH = 60; // units from the first going in: the next beat after it (the kill, the conquest) is its action
export const ENTRY_SHARE = 0.4; // the reframe moves the point looked at this share of the way to the action's middle ...
export const ENTRY_SHIFT_MOST = 20; // ... this many units at most ...
const ENTRY_SHIFT_SHARE = 0.15; // ... and no more than this share of the view's distance
export const ENTRY_NEARER = [0.92, 0.96, 1, 1.08, 1.16, 1.25]; // the reframe's distance, as shares of the opening's: the
// nearest that holds the action comfortably and the ones who went in in the picture (wider only when they go far)
export const IN_FRAME = 0.85; // in the picture: within this share of the free part from its middle, each way
const AFTER_STEP = 0.25; // seconds between the places of the ones who went in that the reframe holds
// comfortably in the picture: within these shares of the free part from its middle, across and up (across is what the
// eye follows: a kill at 0.41 across reads better a little more in the middle)
export const COMFORT = [0.35, 0.6];

export function poseOf(eye: V3, target: V3): Pose {
  const dx = target[0] - eye[0], dy = target[1] - eye[1], dz = target[2] - eye[2];
  return { c: [target[0], target[1]], yaw: Math.atan2(dy, dx), pitch: Math.atan2(-dz, Math.hypot(dx, dy) || 1e-6), d: Math.hypot(dx, dy, dz) };
}

export function eyeOf(p: Pose): { eye: V3; target: V3 } {
  const flat = p.d * Math.cos(p.pitch);
  return { eye: [p.c[0] - Math.cos(p.yaw) * flat, p.c[1] - Math.sin(p.yaw) * flat, p.d * Math.sin(p.pitch)], target: [p.c[0], p.c[1], 0] };
}

const TAU = Math.PI * 2;
export const angleTo = (a: number, b: number) => {
  let d = (b - a) % TAU;
  if (d > Math.PI) d -= TAU;
  if (d < -Math.PI) d += TAU;
  return d;
};
// at rest at both ends, no jolt (speed and acceleration zero there); its speed is above half its peak only in the
// middle third
export const ease = (u: number) => {
  const x = u <= 0 ? 0 : u >= 1 ? 1 : u;
  return x * x * x * (x * (x * 6 - 15) + 10);
};

// the pose at share e (eased already) of the way from a to b: look point, heading, angle down and distance together
export function blend(a: Pose, b: Pose, e: number): Pose {
  return {
    c: [a.c[0] + (b.c[0] - a.c[0]) * e, a.c[1] + (b.c[1] - a.c[1]) * e],
    yaw: a.yaw + angleTo(a.yaw, b.yaw) * e,
    pitch: a.pitch + (b.pitch - a.pitch) * e,
    d: Math.exp(Math.log(a.d) + (Math.log(b.d) - Math.log(a.d)) * e)
  };
}

const dirOf = (p: Pose): V3 => [Math.cos(p.pitch) * Math.cos(p.yaw), Math.cos(p.pitch) * Math.sin(p.yaw), -Math.sin(p.pitch)];

// the shortest a leg from a to b may take: its eye, its aim and its zoom at their fastest (on the eased path, sampled)
// under the caps, and LEG_LEAST at least
export function legSeconds(a: Pose, b: Pose): number {
  const N = 96;
  let eye = 0, aim = 0, zoom = 0;
  let last = blend(a, b, 0);
  let lastEye = eyeOf(last).eye, lastDir = dirOf(last);
  for (let k = 1; k <= N; k++) {
    const du = 1 / N;
    const p = blend(a, b, ease(k / N));
    const e = eyeOf(p).eye, d = dirOf(p);
    eye = Math.max(eye, Math.hypot(e[0] - lastEye[0], e[1] - lastEye[1], e[2] - lastEye[2]) / du);
    const dot = Math.max(-1, Math.min(1, d[0] * lastDir[0] + d[1] * lastDir[1] + d[2] * lastDir[2]));
    aim = Math.max(aim, (Math.acos(dot) * 180) / Math.PI / du);
    zoom = Math.max(zoom, Math.abs(Math.log(p.d / last.d)) / du);
    last = p;
    lastEye = e;
    lastDir = d;
  }
  return Math.max(LEG_LEAST, eye / MOVE_CAP, aim / AIM_CAP, zoom / Math.log(1 + ZOOM_CAP));
}

// a move from a to b: a glide when they are near, else out to the wide view w, held, and in to b
export interface Move {
  legs: { a: Pose; b: Pose; seconds: number }[];
  hold: number; // the wide view's hold, between the two legs
  seconds: number;
}

export function moveOf(a: Pose, b: Pose, wide: Pose | null): Move {
  // near: within about a view's width of each other (a pan), or 45 units
  const near = Math.hypot(b.c[0] - a.c[0], b.c[1] - a.c[1]) <= Math.max(NEAR, Math.min(a.d, b.d) * 0.8) || !wide;
  if (near) {
    const s = Math.max(MOVE_LEAST, legSeconds(a, b));
    return { legs: [{ a, b, seconds: s }], hold: 0, seconds: s };
  }
  const out = legSeconds(a, wide), back = legSeconds(wide, b);
  return { legs: [{ a, b: wide, seconds: out }, { a: wide, b, seconds: back }], hold: WIDE_HOLD, seconds: out + WIDE_HOLD + back };
}

// where a move started at `start` is at t
export function movePose(m: Move, start: number, t: number): Pose {
  let u = t - start;
  const [l1, l2] = m.legs;
  if (u <= l1.seconds || !l2) return blend(l1.a, l1.b, ease(u / l1.seconds));
  u -= l1.seconds + m.hold;
  if (u <= 0) return l1.b;
  return blend(l2.a, l2.b, ease(u / l2.seconds));
}

export interface Track {
  a: Pose; // the first view
  b: Pose | null; // the second view (after the move), or the static push in's end
  move: Move | null;
  from: number; // the move's start (the push in's: the segment's start)
  to: number; // its end
  kind: "still" | "push" | "move" | "cut" | "chase" | "custom";
  wide: boolean; // the view is the wide one (no room for a slow move)
  join?: { from: Pose; move: Move; start: number }; // played straight on from the segment before: the move into this one
  entry?: Entry; // the move in on the entry (withEntry), and the view held after it
  chase?: Chase; // kind "chase"
  custom?: Custom; // kind "custom"
}

// a chase camera's poses, one every `step` seconds from `start`
export interface Chase {
  start: number;
  step: number;
  poses: Pose[];
}

export function chasePose(ch: Chase, t: number): Pose {
  const n = ch.poses.length;
  const k = (t - ch.start) / ch.step;
  if (k <= 0) return ch.poses[0];
  if (k >= n - 1) return ch.poses[n - 1];
  const i = Math.floor(k);
  return blend(ch.poses[i], ch.poses[i + 1], k - i);
}

// the game's custom camera on the player's cycle, then still views (poses), each from its time on, glided into over
// `blend` seconds
export interface CustomPart {
  from: number;
  pose: Pose | null; // null: the custom camera
  blend: number;
}
export interface Custom {
  player: number;
  parts: CustomPart[];
}

export const customPart = (c: Custom, t: number): CustomPart => {
  let k = 0;
  for (let i = 0; i < c.parts.length; i++) if (c.parts[i].from <= t) k = i;
  return c.parts[k];
};

// the reframe on the entry: from `start`, one move `seconds` long to `pose`, held to the end
export interface Entry {
  start: number;
  seconds: number;
  pose: Pose;
}

// where a floor point is drawn in a pose, as fitPose places it: across from the free part's middle (in the picture's
// half widths), and up (in its half heights)
export function screenOf(p: Pose, pic: Picture, q: P): [number, number] {
  const dir: P = [Math.cos(p.yaw), Math.sin(p.yaw)];
  const rel: P = [q[0] - p.c[0], q[1] - p.c[1]];
  const v = rel[0] * dir[0] + rel[1] * dir[1], u = rel[0] * dir[1] - rel[1] * dir[0];
  const aspect = pic.aspect > 0 ? pic.aspect : 16 / 9;
  const xmul = Math.max(aspect / 1.5, 1) * Math.tan((BEAT_FOV * Math.PI) / 360), ymul = xmul / aspect;
  const depth = v * Math.cos(p.pitch) + p.d;
  if (depth <= 1e-3) return [Infinity, Infinity];
  return [u / (depth * xmul), (v * Math.sin(p.pitch)) / (depth * ymul)];
}

// every point comfortably in the free part of the picture (COMFORT of it from its middle, across and up), or with
// `share` [across, up] given, within that share
export function comfortable(p: Pose, pic: Picture, pts: P[], share: readonly number[] = COMFORT): boolean {
  const b = freeBox(pic);
  const ym = (b.yt + b.yb) / 2, yh = (b.yt - b.yb) / 2;
  return pts.every((q) => {
    const [x, y] = screenOf(p, pic, q);
    return Math.abs(x) <= b.xt * share[0] && Math.abs(y - ym) <= yh * share[1];
  });
}

export function poseAt(track: Track, t: number): Pose {
  const e = track.entry;
  if (e && t > e.start) return blend(poseAt({ ...track, entry: undefined }, e.start), e.pose, ease((t - e.start) / e.seconds));
  if (track.kind === "chase" && track.chase) return chasePose(track.chase, t);
  if (track.kind === "custom" && track.custom) return customPart(track.custom, t).pose ?? track.a; // (the camera itself: the engine's)
  if (track.kind === "push" && track.b) return blend(track.a, track.b, ease((t - track.from) / Math.max(1e-6, track.to - track.from)));
  if (track.kind === "cut" && track.b) return t < track.from ? track.a : track.b;
  if (track.kind === "move" && track.move) return t <= track.from ? track.a : t >= track.to ? track.move.legs[track.move.legs.length - 1].b : movePose(track.move, track.from, t);
  return track.a;
}

const mean = (ps: P[]): P => [ps.reduce((s, p) => s + p[0], 0) / ps.length, ps.reduce((s, p) => s + p[1], 0) / ps.length];

// a wide view that holds the places, looking the way given
export function wideOf(points: P[], look: P, pic: Picture): Pose {
  const f = fitPose(points, look, PITCH_FOLLOW, pic, BEAT_FOV);
  return poseOf(f.eye, f.target);
}

// the floor direction a pose looks
export const lookDir = (p: Pose): P => [Math.cos(p.yaw), Math.sin(p.yaw)];

// the segment's camera from its beats and its view (contract amendments 11 and 14), the kind only a hint, so a new kind
// needs nothing here: static one view for all the beats with the slow push in (beats far apart: as follow); follow the
// beats in at most two still views joined by one slow move, else one wide still view
// one compass direction for the whole segment: the first view's (or `look`, the segment before's, played straight on)
// and one distance: the farther of its two views' (or `least`, the segment before's), so a move between them is a pan,
// not a zoom
// A view is never of an empty place: it also holds the beat's players on their way to it over the APPROACH seconds before
// it (approachPoints), and the move to the second view starts once the first has stayed its time, so the second view shows
// its players coming. A segment about a base (BASE_KINDS) with all its beats at the base is one view of the action at
// the base (its beats and the cycles near them, not the whole ring), a death near it seen in that view (not a view of its
// own).
// A follow segment whose player (`focus`, the round's id) is in the round and alive for CHASE_LEAST of the window, of a
// kind not in STILL_KINDS: the chase camera (planChase) in place of all of that, or for a kind in CUSTOM_KINDS the
// game's custom camera (planCustom).
// A hole or a gank (ENTRY_KINDS) then may reframe a little on the team going in (withEntry).
export function planTrack(beats: Beat[], view: "follow" | "static" | null, from: number, to: number, r: BeatRound, pic: Picture, kind: string | null = null, look: P | null = null, least = 0, focus: number | null = null): Track | null {
  const t = planViews(beats, view, from, to, r, pic, kind, look, least, focus);
  return t && kind !== null && ENTRY_KINDS.has(kind) ? withEntry(t, beats, to, r, pic) : t;
}

// the reframe on the entry: the opening shot stays good, and it moves a little as the team gets in, to have that action
// more in the middle of the picture. It does not switch to following the player.
// The opening view stays until ENTRY_LEAD before the first team going in (an `enter` beat). Its action: where the ones
// going in within ENTRY_JOIN and ENTRY_NEAR of it go in, and the next beat within ACTION_REACH (the kill, the conquest at
// the base's middle). The view also keeps in the picture (IN_FRAME) every one who goes in, from going in to the end or its
// crash (else the players can move off the picture). When the opening view holds all of it
// (the action comfortably, COMFORT), nothing moves. Else one slow move (eased, at the caps of every move, MOVE_LEAST at
// least) to the opening view shifted toward the middle of all of it, ENTRY_SHARE of the way and ENTRY_SHIFT_MOST (and
// ENTRY_SHIFT_SHARE of the distance) at most, the same heading and angle, at the nearest of ENTRY_NEARER of its distance
// that holds it (a little wider when they go far; never following them); then still to the end. Several going in round
// the ring: the first one's side for the action. Not after a planned move between two views (it would be cut), nor
// without room for the move before the end
function withEntry(t: Track, beats: Beat[], to: number, r: BeatRound, pic: Picture): Track {
  if (t.kind === "chase" || t.kind === "custom") return t;
  const first = beats.find((b) => b.what === "enter");
  if (!first) return t;
  const start = first.t - ENTRY_LEAD;
  if (start < t.from || ((t.kind === "move" || t.kind === "cut") && start < t.to)) return t;
  const near = (b: Beat, reach: number) => Math.hypot(b.x - first.x, b.y - first.y) <= reach;
  const action: P[] = beats.filter((b) => b.what === "enter" && b.t >= first.t && b.t - first.t <= ENTRY_JOIN && near(b, ENTRY_NEAR)).map((b): P => [b.x, b.y]);
  const next = beats.find((b) => b.t > first.t && b.what !== "enter" && near(b, ACTION_REACH));
  if (next) action.push([next.x, next.y]);
  // the ones who go in, from then on
  const went: P[] = [];
  for (const b of beats) {
    if (b.what !== "enter" || b.t < first.t) continue;
    const id = r.id(b.who);
    const path = id !== null ? r.paths.get(id) : undefined;
    if (!path || id === null) continue;
    const dies = (r.deaths.get(id) ?? []).find((d) => d >= b.t - 0.05) ?? Infinity;
    for (let s = b.t; s <= Math.min(to, dies) + 1e-6; s += AFTER_STEP) {
      const q = posAlong(path, s);
      if (q) went.push(q);
    }
  }
  const holds = (p: Pose) => comfortable(p, pic, action) && comfortable(p, pic, went, [IN_FRAME, IN_FRAME]);
  const open = poseAt(t, start);
  if (holds(open)) return t;
  const all = [...action, ...went];
  const xs = all.map((q) => q[0]), ys = all.map((q) => q[1]);
  const mid: P = [(Math.min(...xs) + Math.max(...xs)) / 2, (Math.min(...ys) + Math.max(...ys)) / 2];
  const to0: P = [mid[0] - open.c[0], mid[1] - open.c[1]];
  const len = Math.hypot(to0[0], to0[1]);
  const step = Math.min(len * ENTRY_SHARE, ENTRY_SHIFT_MOST, open.d * ENTRY_SHIFT_SHARE);
  const c: P = len > 1e-6 ? [open.c[0] + (to0[0] / len) * step, open.c[1] + (to0[1] / len) * step] : open.c;
  const tries = ENTRY_NEARER.map((k): Pose => ({ ...open, c, d: open.d * k }));
  // the nearest that holds it all; else the nearest that keeps it all in the picture (the action too, not comfortably);
  // else the widest
  const inFrame = (p: Pose) => comfortable(p, pic, [...action, ...went], [IN_FRAME, IN_FRAME]);
  const pose = tries.find(holds) ?? tries.find(inFrame) ?? tries[tries.length - 1];
  const seconds = Math.max(MOVE_LEAST, legSeconds(open, pose));
  if (start + seconds > to) return t;
  return { ...t, entry: { start, seconds, pose } };
}

function planViews(beats: Beat[], view: "follow" | "static" | null, from: number, to: number, r: BeatRound, pic: Picture, kind: string | null, look: P | null, least: number, focus: number | null): Track | null {
  if (!beats.length) return null;
  if (view === "follow" && focus !== null && !(kind !== null && STILL_KINDS.has(kind))) {
    if (kind !== null && CUSTOM_KINDS.has(kind)) {
      const custom = planCustom(beats, from, to, r, pic, focus);
      if (custom) return { a: custom.parts.find((x) => x.pose)?.pose ?? wideOf(beats.map((b): P => [b.x, b.y]), [0, 1], pic), b: null, move: null, from, to, kind: "custom", wide: false, custom };
    }
    const chase = planChase(beats, from, to, r, pic, focus);
    if (chase) return { a: chase.poses[0], b: null, move: null, from, to, kind: "chase", wide: false, chase };
  }
  if (kind === "last_two") view = "static";
  const base = kind !== null && BASE_KINDS.has(kind) ? baseOf(beats, r) : null;
  const allAtBase = !!base && beats.every((b) => atBase(b, base));
  if (allAtBase) view = "static";
  if (view === "static" && kind !== "last_two" && !allAtBase) {
    const xs = beats.map((b) => b.x), ys = beats.map((b) => b.y);
    if (Math.hypot(Math.max(...xs) - Math.min(...xs), Math.max(...ys) - Math.min(...ys)) > STATIC_SPREAD) view = "follow";
  }
  const zoned = kind === "zone_push" || kind === "last_two";
  // (a view at a base: the players at it, not the whole ring)
  const points = (b: Beat) => beatPoints(b, r, zoned || ((b.what === "conquest" || b.what === "enter") && !allAtBase));
  // the beats' players on their way since `since` (over the APPROACH seconds before each beat, within APPROACH_REACH of
  // it: the view is of the action, not of every way there; a view at a base: only their places near the base), and for
  // beats at a base the cycles in it near them (BASE_ACTION: the action at the base, not the whole ring)
  const coming = (g: Beat[], since: number): P[] => g.flatMap((b) => approachPoints(b, r, Math.max(since, b.t - APPROACH), APPROACH_REACH)).filter((p) => !allAtBase || !base || Math.hypot(p[0] - base.x, p[1] - base.y) <= base.radius + BASE_NEAR);
  const held = (g: Beat[]): P[] =>
    base && g.some((b) => atBase(b, base)) ? basePoints(base, r, from, to).slice(4).filter((p) => g.some((b) => Math.hypot(p[0] - b.x, p[1] - b.y) <= BASE_ACTION)) : [];
  if (view === "static") {
    const own = beats.flatMap(points);
    const pts = [...own, ...coming(beats, from), ...held(beats)];
    const c = mean(own);
    const dir: P = look ?? (r.middle && Math.hypot(c[0] - r.middle[0], c[1] - r.middle[1]) > 1 ? [c[0] - r.middle[0], c[1] - r.middle[1]] : [0, 1]);
    const f = fitPose(pts, dir, PITCH_STATIC, pic);
    const f0 = poseOf(f.eye, f.target);
    // the push in ends at the view that holds it all: it starts a little wider
    const a = { ...f0, d: Math.max(f0.d / PUSH, least) };
    return { a, b: { ...a, d: Math.max(f0.d, a.d * PUSH) }, move: null, from, to, kind: "push", wide: false };
  }
  const groups = groupBeats(beats, 2);
  const firstLook = look ?? lookOf(groups[0], r, mean(groups[0].map((b): P => [b.x, b.y])));
  const viewOf = (g: Beat[], since: number) => {
    const c = mean(g.map((b): P => [b.x, b.y]));
    const more = [...coming(g, since), ...held(g)];
    // the beat's place in the middle; with its players coming (or the base), the middle of all of it
    const f = fitPose([...g.flatMap(points), ...more], firstLook, PITCH_FOLLOW, pic, BEAT_FOV, more.length ? null : c);
    return poseOf(f.eye, f.target);
  };
  if (groups.length === 1) {
    const v = viewOf(groups[0], from);
    return { a: { ...v, d: Math.max(v.d, least) }, b: null, move: null, from, to, kind: "still", wide: false };
  }
  const [g1, g2] = groups;
  const last1 = g1[g1.length - 1].t, first2 = g2[0].t;
  const stayed = Math.max(from, last1 + STAY), stayedLeast = Math.max(from, last1 + STAY_LEAST), arrive = first2 - ARRIVE, latest = first2 - LATEST;
  const a0 = viewOf(g1, from), b0 = viewOf(g2, stayed);
  const d = Math.max(a0.d, b0.d, least);
  const a = { ...a0, d }, b = { ...b0, d, pitch: a0.pitch };
  const wide = wideOf([...beats.flatMap(points), ...coming(g1, from), ...coming(g2, stayed), ...held(beats)], lookDir(a), pic);
  const m = moveOf(a, b, wide);
  // the move starts when the first view has stayed its time, so the second shows its players coming; with less room it
  // starts when the first has stayed its least and ends by the beat (LATEST), ARRIVE before it when it can
  let start: number | null = null;
  if (arrive - stayed >= m.seconds) start = stayed;
  else if (latest - stayedLeast >= m.seconds) start = Math.max(stayedLeast, arrive - m.seconds);
  if (start !== null) return { a, b, move: m, from: start, to: start + m.seconds, kind: "move", wide: false };
  // no room for a slow move: the wide view all through, when one view holds both. Places farther apart (the two bases:
  // a view from far enough to hold both shows an empty dark arena) are the last choice, a cut once the first has stayed
  // its time (the second view holds its players coming)
  const xs = beats.map((x) => x.x), ys = beats.map((x) => x.y);
  if (Math.hypot(Math.max(...xs) - Math.min(...xs), Math.max(...ys) - Math.min(...ys)) > WIDE_MOST)
    return { a, b, move: null, from: Math.max(from, Math.min(stayed, arrive)), to, kind: "cut", wide: false };
  return { a: wide, b: null, move: null, from, to, kind: "still", wide: true };
}

// a series smoothed with a Gaussian of `sigma` samples, the ends held
function smooth(xs: number[], sigma: number): number[] {
  if (sigma <= 0 || xs.length < 3) return xs.slice();
  const k = Math.ceil(sigma * 3);
  const w = Array.from({ length: 2 * k + 1 }, (_, i) => Math.exp(-((i - k) ** 2) / (2 * sigma * sigma)));
  return xs.map((_, i) => {
    let sum = 0, n = 0;
    for (let j = -k; j <= k; j++) {
      sum += xs[Math.max(0, Math.min(xs.length - 1, i + j))] * w[j + k];
      n += w[j + k];
    }
    return sum / n;
  });
}

// the way a cycle goes at t: its travel over the TRAVEL seconds round it (a zigzag is its mean way), else its heading
function wayAt(path: number[], t: number, until: number): P {
  const a = posAlong(path, Math.min(t, until) - TRAVEL / 2), b = posAlong(path, Math.min(t + TRAVEL / 2, until));
  if (a && b && Math.hypot(b[0] - a[0], b[1] - a[1]) > 2) return [b[0] - a[0], b[1] - a[1]];
  return headingAt(path, Math.min(t, until)) ?? [1, 0];
}

// the player's life over the window: its path, its crash (Infinity: none in the window) and the last time it is seen;
// null without a path, dead before the window, or alive for less than CHASE_LEAST of it
function lifeOf(r: BeatRound, focus: number, from: number, to: number): { path: number[]; died: number; end: number } | null {
  const path = r.paths.get(focus);
  if (!path || path.length < 6) return null;
  const deaths = r.deaths.get(focus) ?? [];
  if (deaths.some((d) => d < from - 0.05)) return null;
  const died = deaths.find((d) => d >= from - 0.05) ?? Infinity;
  const end = Math.min(to, died);
  if (end - Math.max(from, path[0]) < CHASE_LEAST) return null;
  return { path, died, end };
}

// another player's place at t: where it crashed for 3 s after, then none
function placeOf(r: BeatRound, id: number, t: number): P | null {
  const p = r.paths.get(id);
  if (!p) return null;
  const dead = Math.max(-Infinity, ...(r.deaths.get(id) ?? []).filter((x) => x <= t));
  if (dead === -Infinity) return posAlong(p, t);
  return t - dead > 3 ? null : posAlong(p, dead);
}

// the chase camera on the cycle of `focus` over [from, to] (the window), planned at once from the round's facts (the
// paths go from state to state, posAlong: within a tenth of a unit of where the engine draws the cycle). The
// game's own chase swung the cycle from side to side, at times off the picture. Here the point looked
// at is always CHASE_LEAD straight ahead of the cycle, so the cycle stays in the middle of the free part across, and
// only the world turns round it:
// - heading: the way of its travel from TRAVEL_BACK before to TRAVEL_AHEAD after (a zigzag is its mean way; a turn
//   starts a little before it happens), smoothed, kept under CHASE_TURN degrees a second, smoothed again
// - the eye CHASE_BACK behind the point looked at and CHASE_HIGH up, nearer (and so steeper) where it would be past
//   the arena's edge
// - near a beat of the player's own (its kill, its cut, its death) within WIDEN_REACH of it, with another player in
//   it: eased out by WIDEN_BY of the distance and WIDEN_PITCH degrees, the point looked at moved toward the other one,
//   the player kept within KEEP of the middle, and back
// - after the crash: held on its place AFTER_WAIT, then pulled back slowly (AFTER_GLIDE, AFTER_BY, AFTER_PITCH)
// then the point looked at smoothed a little (CHASE_ROUND) and the angles and the distance more (CHASE_SETTLE)
export function planChase(beats: Beat[], from: number, to: number, r: BeatRound, pic: Picture, focus: number): Chase | null {
  const life = lifeOf(r, focus, from, to);
  if (!life) return null;
  const { path, died, end } = life;
  const born = Math.max(from, path[0]);
  const start = from - CHASE_PAD;
  const n = Math.ceil((to + CHASE_PAD - start) / CHASE_STEP) + 1;
  const times = Array.from({ length: n }, (_, i) => start + i * CHASE_STEP);
  const at = (t: number): P => posAlong(path, Math.max(born, Math.min(died, t))) ?? [path[1], path[2]];
  const where = times.map((t) => at(Math.min(t, end)));
  // the heading's goal, unwrapped (each the nearest turn of the one before)
  const goal: number[] = [];
  let last: number | null = null;
  for (const t of times) {
    const t1 = Math.min(t + TRAVEL_AHEAD, died), t0 = Math.min(t - TRAVEL_BACK, t1 - 0.3);
    const a = at(t0), b = at(t1);
    let y: number | null = Math.hypot(b[0] - a[0], b[1] - a[1]) > 2 ? Math.atan2(b[1] - a[1], b[0] - a[0]) : null;
    if (y === null) {
      // a standstill or a turn back: the last heading, else the cycle's own
      const h = headingAt(path, Math.min(t, died));
      y = last ?? (h ? Math.atan2(h[1], h[0]) : 0);
    }
    if (last !== null) y = last + angleTo(last, y);
    goal.push(y);
    last = y;
  }
  const cap = ((CHASE_TURN * Math.PI) / 180) * CHASE_STEP;
  const capped = smooth(goal, CHASE_SMOOTH / CHASE_STEP);
  for (let i = 1; i < n; i++) capped[i] = capped[i - 1] + Math.max(-cap, Math.min(cap, capped[i] - capped[i - 1]));
  const yaw = smooth(capped, CHASE_SMOOTH / CHASE_STEP);
  // the player's own beats near it with another player: widened round them
  const ease1 = (x: number) => ease(Math.max(0, Math.min(1, x)));
  const near = beats
    .filter((b) => r.id(b.who) === focus || r.id(b.target) === focus)
    .map((b) => ({ b, others: [b.who, b.target].map((x) => r.id(x)).filter((id): id is number => id !== null && id !== focus) }))
    .filter(({ b, others }) => {
      const p = at(Math.min(b.t, end));
      return others.length > 0 && Math.hypot(b.x - p[0], b.y - p[1]) <= WIDEN_REACH;
    });
  const aspect = pic.aspect > 0 ? pic.aspect : 16 / 9;
  const xmul = Math.max(aspect / 1.5, 1) * Math.tan((BEAT_FOV * Math.PI) / 360);
  const free = Math.max(0.3, Math.min(1, pic.free));
  const p0 = Math.atan2(CHASE_HIGH, CHASE_BACK), d0 = Math.hypot(CHASE_HIGH, CHASE_BACK);
  const B = r.bounds;
  const poses = times.map((t, i): Pose => {
    const dir: P = [Math.cos(yaw[i]), Math.sin(yaw[i])];
    const me = where[i];
    let w = 0;
    let toward: P | null = null;
    for (const { b, others } of near) {
      const wb = Math.min(ease1((t - (b.t - WIDEN_IN[0])) / (WIDEN_IN[0] - WIDEN_IN[1])), 1 - ease1((t - (b.t + WIDEN_OUT[0])) / (WIDEN_OUT[1] - WIDEN_OUT[0])));
      if (wb <= w) continue;
      const q = placeOf(r, others[0], Math.min(t, b.t + 3));
      w = wb;
      toward = q && Math.hypot(q[0] - me[0], q[1] - me[1]) <= WIDEN_REACH * 1.5 ? q : [b.x, b.y];
    }
    const after = died < to ? ease1((t - died - AFTER_WAIT) / AFTER_GLIDE) : 0;
    let d = d0 * (1 + WIDEN_BY * w) * (1 + AFTER_BY * after);
    let pitch = p0 + ((WIDEN_PITCH * w + AFTER_PITCH * after) * Math.PI) / 180;
    const c: P = [me[0] + dir[0] * CHASE_LEAD, me[1] + dir[1] * CHASE_LEAD];
    if (toward && w > 0) {
      // toward the other one, the player no farther from the middle than KEEP of the free part's half width
      let m: P = [(toward[0] - me[0]) * 0.5 * w, (toward[1] - me[1]) * 0.5 * w];
      const most = KEEP * free * xmul * d, len = Math.hypot(m[0], m[1]);
      if (len > most) m = [(m[0] * most) / len, (m[1] * most) / len];
      c[0] += m[0];
      c[1] += m[1];
    }
    if (B) {
      // the eye over the floor: no farther back than the arena's edge (a few units past it), as high
      const edge = 4;
      let flat = d * Math.cos(pitch);
      const high = d * Math.sin(pitch);
      for (const [k, lo, hi] of [[0, B.x0 - edge, B.x1 + edge], [1, B.y0 - edge, B.y1 + edge]] as [number, number, number][]) {
        const step = -dir[k];
        if (step > 1e-6) flat = Math.min(flat, (hi - c[k]) / step);
        else if (step < -1e-6) flat = Math.min(flat, (lo - c[k]) / step);
      }
      flat = Math.max(CHASE_LEAD + 4, flat);
      pitch = Math.atan2(high, flat);
      d = Math.hypot(high, flat);
    }
    return { c, yaw: yaw[i], pitch, d };
  });
  const cx = smooth(poses.map((x) => x.c[0]), CHASE_ROUND / CHASE_STEP), cy = smooth(poses.map((x) => x.c[1]), CHASE_ROUND / CHASE_STEP);
  const settle = CHASE_SETTLE / CHASE_STEP;
  const ps = smooth(poses.map((x) => x.pitch), settle), ds = smooth(poses.map((x) => Math.log(x.d)), settle);
  return { start, step: CHASE_STEP, poses: poses.map((_, i) => ({ c: [cx[i], cy[i]], yaw: yaw[i], pitch: ps[i], d: Math.exp(ds[i]) })) };
}

// the game's custom camera on the cycle of `focus`: behind and
// above the cycle at a fixed offset, turning with it (REEL_CUSTOM_VIEW in player.ts sets its offset and turn speed),
// for the kinds that are one run (CUSTOM_KINDS: a center attack, a torpedo: a straight run into the other base). After the crash a
// still view of its place and the beats after it nearby, glided to (AFTER_CUT); null as planChase
export function planCustom(beats: Beat[], from: number, to: number, r: BeatRound, pic: Picture, focus: number): Custom | null {
  const life = lifeOf(r, focus, from, to);
  if (!life) return null;
  const { path, died } = life;
  const parts: CustomPart[] = [{ from, pose: null, blend: 0 }];
  if (died + AFTER_WAIT < to) {
    const crash = posAlong(path, died) ?? [path[1], path[2]];
    const later = beats.filter((b) => b.t > died && Math.hypot(b.x - crash[0], b.y - crash[1]) <= AFTER_REACH).flatMap((b) => beatPoints(b, r));
    const f = fitPose([crash, ...later], wayAt(path, died, died), PITCH_AFTER, pic);
    const v = poseOf(f.eye, f.target);
    parts.push({ from: died + AFTER_WAIT, pose: { ...v, d: Math.min(AFTER_MOST, Math.max(AFTER_NEAR, v.d)) }, blend: AFTER_CUT });
  }
  return { player: focus, parts };
}

// from one segment's last view into the next segment's track, played straight through (the same round, the windows
// close): a move from `from` (a pose) started at `start`, arriving at the next track's first view by its arrival time
// (`arrive`); null when there is no room for it at the caps (the fade, as between other segments)
export function joinTracks(fromPose: Pose, next: Track, start: number, arrive: number, pic: Picture): Track | null {
  const to = next.a;
  const wide = wideOf([fromPose.c, to.c], lookDir(fromPose), pic);
  const m = moveOf(fromPose, to, wide);
  if (arrive - start < m.seconds) return null;
  // the join leads into the next track: the move, then the next track as it is (its own move or push after)
  return { ...next, join: { from: fromPose, move: m, start: arrive - m.seconds } };
}

export const PATH_STEP = 0.1; // seconds between a path's samples (a chase: its own poses' step)
export const PATH_MOST = 6000; // samples: the engine's most (API.md replayView "pose")

// the track's camera from t on as one view the engine moves along itself on the replay's clock (API.md replayView "pose"
// with "path"): its eye and target sampled over [lo, hi], or up to a cut (`until`: then the view after it). The desktop
// client draws at its own rate and got a pose each frame late: the followed cycle stuttered. A camera
// that does not move: the still view. Null for the custom camera (its views are set as they come)
export function trackPath(track: Track, t: number, lo: number, hi: number): { spec: ReelSpec; until: number } | null {
  if (track.kind === "custom") return null;
  let until = Infinity;
  if (track.kind === "cut" && track.b) {
    if (t < track.from) {
      hi = Math.min(hi, track.from);
      until = track.from;
    } else lo = Math.max(lo, track.from);
  }
  let step = track.kind === "chase" && track.chase ? track.chase.step : PATH_STEP;
  if (!(hi > lo)) hi = lo + step;
  const n = Math.max(2, Math.min(PATH_MOST, Math.ceil((hi - lo) / step - 1e-9) + 1));
  step = (hi - lo) / (n - 1);
  const r = (x: number) => Math.round(x * 1000) / 1000;
  const path = [lo, step];
  for (let i = 0; i < n; i++) {
    const { eye, target } = eyeOf(viewPose(track, Math.min(lo + i * step, until - 1e-4)));
    path.push(r(eye[0]), r(eye[1]), r(eye[2]), r(target[0]), r(target[1]), r(target[2]));
  }
  const eye: V3 = [path[2], path[3], path[4]], target: V3 = [path[5], path[6], path[7]];
  const still = path.every((v, i) => i < 2 || v === path[2 + ((i - 2) % 6)]);
  return { spec: still ? { mode: "pose", eye, target, fov: BEAT_FOV } : { mode: "pose", eye, target, fov: BEAT_FOV, path }, until };
}

// the pose shown at t (the move in from the segment before first): trackSpec's, without the custom camera
function viewPose(track: Track, t: number): Pose {
  const j = track.join;
  return j && t < j.start + j.move.seconds ? (t <= j.start ? j.from : movePose(j.move, j.start, t)) : poseAt(track, t);
}

// what the engine shows: a still view (a pose), or the game's camera on a cycle (the custom camera)
export type ReelSpec = (ShotSpec | { mode: "game"; player: number }) & { blend?: number };

// the camera of a segment at t, as the engine's still view (one field of view), or the custom camera; `blend`: the
// engine's glide into it when it is new (the custom camera's views after it), else none
export function trackSpec(track: Track, t: number): ReelSpec {
  if (track.kind === "custom" && track.custom) {
    const part = customPart(track.custom, t);
    if (!part.pose) return { mode: "game", player: track.custom.player, blend: 0 };
    const { eye, target } = eyeOf(part.pose);
    return { mode: "pose", eye, target, fov: BEAT_FOV, blend: part.blend };
  }
  const { eye, target } = eyeOf(viewPose(track, t));
  return { mode: "pose", eye, target, fov: BEAT_FOV };
}
