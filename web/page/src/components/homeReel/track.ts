// The home menu's list of segments: the camera of a segment with beats, set every frame:
// still shots as the default; moves only when they are steady and slow, as for a viewer on a couch.
// - A segment's beats are shown in at most two still views. A static segment is one still view with a slow push in.
// - Between the two views (and from one segment to the next one of the same round when their windows are close: the
//   player then plays straight through, no fade) the camera travels: a near view by one glide, a far one by pulling back
//   to a wide view that holds both, holding it a moment, and pushing in. Every leg eases in and out (at rest at both
//   ends) and keeps under the caps: the eye MOVE_CAP units a second, the aim AIM_CAP degrees a second, the distance
//   ZOOM_CAP of itself a second. A move is never sped up to fit: without the time it needs, the wide view is held instead
//   (inside a segment, for the whole segment; between segments, the fade as before). Two places farther apart than one
//   wide view holds (it would show an empty dark arena) are the last choice: a cut.
// - No view of an empty place: a view also holds the beat's players on their way to it, and the second view comes once
//   the first has stayed its time, so it shows its players coming. A segment about a base keeps the base and the cycles
//   in it in one view all through.
// - The compass direction of a view does not follow a cycle's heading: a view looks one way all through.
// Poses: the point looked at on the floor (c), the heading of the look on the floor (yaw, radians), the angle down
// (pitch, radians) and the eye's distance from the point (d).
import type { Beat } from "../../platform/homeModel";
import type { ShotSpec } from "../tournaments/history/replay/director";
import { BASE_KINDS, BEAT_FOV, approachPoints, atBase, baseOf, basePoints, beatPoints, fitPose, groupBeats, lookOf, type BeatRound, type Picture } from "./beats";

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
const PUSH = 0.9; // a static view ends this much of its first distance away (at the view that holds it all)
const PITCH_STATIC = 55;
const PITCH_FOLLOW = 45;
const WIDE_MOST = 200; // units between a segment's beats: one wide view holds them no farther apart
const STATIC_SPREAD = 130; // units: a static segment's beats spread wider are two views
const BASE_NEAR = 50; // units past a base's ring: what a view of the base holds of the players coming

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
  kind: "still" | "push" | "move" | "cut";
  wide: boolean; // the view is the wide one (no room for a slow move)
  join?: { from: Pose; move: Move; start: number }; // played straight on from the segment before: the move into this one
}

export function poseAt(track: Track, t: number): Pose {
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
// A view is never of an empty place: it also holds the beat's players on their way to it since the view came on screen
// (approachPoints), and the move to the second view starts once the first has stayed its time, so the second view shows
// its players coming. A segment about a base (BASE_KINDS) with all its beats at the base is one view of the base and the
// cycles in it, a death near it seen in that view (not a view of its own).
export function planTrack(beats: Beat[], view: "follow" | "static" | null, from: number, to: number, r: BeatRound, pic: Picture, kind: string | null = null, look: P | null = null, least = 0): Track | null {
  if (!beats.length) return null;
  if (kind === "last_two") view = "static";
  const base = kind !== null && BASE_KINDS.has(kind) ? baseOf(beats, r) : null;
  const allAtBase = !!base && beats.every((b) => atBase(b, base));
  if (allAtBase) view = "static";
  if (view === "static" && kind !== "last_two" && !allAtBase) {
    const xs = beats.map((b) => b.x), ys = beats.map((b) => b.y);
    if (Math.hypot(Math.max(...xs) - Math.min(...xs), Math.max(...ys) - Math.min(...ys)) > STATIC_SPREAD) view = "follow";
  }
  const zoned = kind === "zone_push" || kind === "last_two";
  const points = (b: Beat) => beatPoints(b, r, zoned || b.what === "conquest" || b.what === "enter");
  // the beats' players on their way since `since`, and the base with the cycles in it for a view of beats at the base
  // (a view of the base: only their places near the base, so the base stays in the middle)
  const coming = (g: Beat[], since: number): P[] => g.flatMap((b) => approachPoints(b, r, since)).filter((p) => !allAtBase || !base || Math.hypot(p[0] - base.x, p[1] - base.y) <= base.radius + BASE_NEAR);
  const held = (g: Beat[]): P[] => (base && g.some((b) => atBase(b, base)) ? basePoints(base, r, from, to) : []);
  if (view === "static") {
    const own = beats.flatMap(points);
    const pts = [...own, ...coming(beats, from), ...held(beats)];
    const c = mean(own);
    const dir: P = look ?? (r.middle && Math.hypot(c[0] - r.middle[0], c[1] - r.middle[1]) > 1 ? [c[0] - r.middle[0], c[1] - r.middle[1]] : [0, 1]);
    // a view of the base: the base in the middle of the free part
    const f = allAtBase && base ? fitPose(pts, dir, PITCH_STATIC, pic, BEAT_FOV, [base.x, base.y], base.radius) : fitPose(pts, dir, PITCH_STATIC, pic);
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

// the camera of a segment at t, as the engine's still view (one field of view)
export function trackSpec(track: Track, t: number): ShotSpec {
  const j = track.join;
  const pose = j && t < j.start + j.move.seconds ? (t <= j.start ? j.from : movePose(j.move, j.start, t)) : poseAt(track, t);
  const { eye, target } = eyeOf(pose);
  return { mode: "pose", eye, target, fov: BEAT_FOV };
}
