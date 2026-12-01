// The auto camera's director (the broadcast viewer): a round's shots planned once from what happens in it,
// knowing what is coming, with the rules of tronstats' 2D replay (src/frontend/src/lib/director.ts and the
// operator in components/replay/ReplayArena.tsx there), put on the 3D cameras. Scrubbing is a lookup.
// - Subjects, the higher first: a cut (the cutter, from 5 s before to 2 s after), a center (the center
//   player, from 4 s before until the run is over), a base about to fall (an orbit round it, from 5 s
//   before to 3 s after), a hole (the holer, 4 s before to 1.5 s after), a kill (the one who dies, 4 s
//   before to 1.5 s after). Cuts, holes and centers come from tronstats when the pack has them; without
//   tronstats a center is found from the cycles' paths (the first attacker near the other base in the first
//   35 s). With tronstats a round without its centers had none.
// - A subject near a base is watched from the base's orbit: it goes over at 1.3 base radii and comes
//   back at 2.8 (hysteresis), never in the 1.5 s before its moment.
// - Nothing about to happen: the base the attackers press (one in its third counts 1, one in its ring
//   3), else the wide orbit. The round opens wide until the first subject or an attacker near a base.
// - Sumo (team sumo, sumobar: RoundFacts.sumo): the wide orbit goes round the zone slowly and closes in on it over the
//   first minutes (wideSpec, sumoSpec); a death or points for the zone are no subject there, only a cut, a hole or a center.
// - Both bases attacked at once (each with an attacker in its ring or three in its third) for 2 s: the split
//   view, a base on each half of the screen (side a's on the left), also while a base about to fall is the
//   subject; a cut, a center, a hole or a kill keeps the full screen.
// - Holds: a shot is at least MIN_SHOT long; a shot that leaves and comes back within GAP_HOLD stays (not over
//   a death, a hole, a cut or a center); a crash on screen is not cut away from 2.5 s before it to 1.5 s after it.
// - A lead-in before a death counts more than the time after the one before: a death, a
//   hole or a cut due within LEAD takes the camera from a moment 0.4 s past, unless that one ranks far higher (a
//   center going on, the split view).
// - Between shots: the camera glides (GLIDE s) when the two are related (the same cycle, its base, the
//   wide orbit), else it cuts, as a broadcast does.
// - The opening: from the side, never turning and never moving to the side (on the line
//   through the middle between the bases), side a's spawn on the left and b's on the right, the cycles that go
//   forward kept in the picture: both teams at the spawn, only closing in as they drive to the middle until they
//   split (splitTime), out again as they go on to the bases.
// - A base shot is the base view going round the zone (the orbit camera's), from the side that looks through the
//   zone at the action, closer as the fight comes into it (zoneBack, baseShot). A center attack is followed. The split view with a chase camera on each half only for a
//   center or a hole that tronstats records from each team at once (not for centers found from the paths), until
//   both are over.
import type { ReplayViewSpec } from "../../../../aa/types";
import type { ReplayEvent, RoundFacts, ZoneFact } from "./model";
import { posAt } from "./pure.ts";

export type ShotSpec = Exclude<ReplayViewSpec, { mode: "fly" } | { mode: "game" }>;

export interface Shot {
  from: number;
  to: number;
  spec: ShotSpec;
  subject: string; // the shot's identity ("p12", "z3", "wide"): the same subject is one shot
  player: number | null; // the cycle a chase is on (the game's follow camera stands in without scripted views)
  glide: boolean; // the camera glides in from the shot before (else it cuts)
  blend?: number; // the glide's seconds when not GLIDE
  why: string; // what the shot is for ("cut", "center", "base", "hole", "kill", "press", "wide")
}

export const GLIDE = 1.8; // seconds of a glide between related shots
const STEP = 0.25;
const MIN_SHOT = 2.5;
const GAP_HOLD = 5;
const OPEN_MAX = 35;
const HAND_IN = 1.3; // base radii: a subject this near goes over to the base's orbit
const HAND_OUT = 2.8; // and comes back beyond this
const NEAR_BASE = 1.8; // a center's reach
const HOLD_BEFORE = 2.5;
const HOLD_AFTER = 1.5;
const LEAD = 3; // seconds of a death on screen before it, before the time after the one before
const SHARED = 2.5; // two moments this near in time at one base: its view, not one cycle
const SPLIT_PRESS = 3; // a base attacked: an attacker in its ring, or three in its third
const SPLIT_HOLD = 2; // seconds both must be attacked before the split

const PRIO = { cut: 5, center: 4, base: 3.5, hole: 3, kill: 2, death: 1, pair: 6.5 } as const;
type Why = keyof typeof PRIO;

interface Candidate {
  from: number;
  to: number;
  t: number; // its moment
  prio: number;
  why: Why;
  player: number | null; // a cycle subject
  zone: ZoneFact | null; // a base subject
  pair?: [number, number]; // two cycles at once (a center from each side): side a's first
  found?: boolean; // found from the paths, not recorded by tronstats
}

// the whole arena: inside the bowl, high enough to see the bases at both ends. In sumo without a zone (team sumo,
// sumobar: the play closes in on the middle) it goes slowly round (SUMO_TURN) and closes in as the round goes on, to 30% of its
// distance at most (WIDE_ZOOM); with a zone, sumoSpec.
export const WIDE_ZOOM: [number, number] = [0.3, 45];

// the team sumo and sumobar modes (the pickup rooms' tst and sbt), and every other sumo: a device's session says "sumo"
// (localGamesModel.ts modeOf, from its map), a server named so. Not the 1v1 rooms ("private-sumo": a duel, no zone)
export function isSumo(mode: string | null | undefined): boolean {
  const m = (mode ?? "").trim();
  return !/^private/i.test(m) && /^(qp-|pickup-)?(tst|sbt)$|sumo/i.test(m);
}

// what kind of game a replay is: by its mode, else (no mode known: a device's session on a map that does not say it)
// by its server's name ("Chicago Sumobar"). Sumo and fortress open on the auto camera, every other game on FOLLOW
export type GameKind = "sumo" | "fortress" | "other";
export function gameKind(mode: string | null | undefined, name?: string | null): GameKind {
  const m = (mode ?? "").trim();
  const by = m || (name ?? "");
  if (isSumo(by)) return "sumo";
  if (/fort/i.test(by)) return "fortress";
  return "other";
}
export function wideSpec(f: Pick<RoundFacts, "bounds" | "sumo"> & { zones?: ZoneFact[]; length?: number }): ShotSpec {
  const b = f.bounds;
  if (f.sumo) {
    const ring = sumoZone(f.zones ?? []);
    if (ring) return sumoSpec(ring, f.length);
  }
  const zoom = f.sumo ? { zoom: WIDE_ZOOM, ...SUMO_TURN } : {};
  if (!b) return { mode: "orbit", radius: 230, height: 210, speed: 1.2, ...zoom };
  const size = Math.max(b.x1 - b.x0, b.y1 - b.y0);
  return { mode: "orbit", x: (b.x0 + b.x1) / 2, y: (b.y0 + b.y1) / 2, radius: size * 0.46, height: size * 0.42, speed: 1.2, ...zoom };
}

// ---- sumo: the orbit on the zone ------------------------------------------------------------------
// (the arena-wide orbit left the zone a small ring in the middle at 0:30) A slow orbit centred on
// the zone, sized from its radius: at the round's start its ring is about 60% of the picture's height (half
// was a little too far out), and it closes in steadily (time constant SUMO_IN_SECONDS; faster was hard
// to follow) to the end view: a ring of SUMO_LEAST of the first radius at
// 80% of the height, so the cycles that fight just outside it stay in the picture. The zone shrinks as the round goes
// on (its radius over time: replayInfo zones[].radii): the view is never so near that the ring as it is then takes
// more than SUMO_RING_MOST of the height. The engine's orbit "zoom" scales the distance by
// near + (1 - near) * exp(-t / seconds) (gReplay.cpp): sumoSpec fits that curve to the distances wanted.

// the turn round the zone: degrees a second of the round's clock from `angle` at its start, so a jump in the round
// shows the turn of the time jumped (by the wall clock it stood still over a skip to the end; 3 was too fast)
export const SUMO_TURN = { speed: 1.2, angle: 45, spinAt: 0 };
export const SUMO_PITCH = 52; // degrees down from the eye to the zone's middle
export const SUMO_RING: [number, number] = [0.6, 0.8]; // the ring's share of the picture's height: at the start, at the end view
export const SUMO_RING_MOST = 0.9; // the most of the height the ring as it is takes (the view backs off to keep it)
export const SUMO_IN_SECONDS = 35; // the time constant from the start view to the end view: most of the way by 1:40 (a long round)
export const SUMO_LEAST = 0.3; // the nearest view: for a ring of this share of the first radius (and SUMO_LEAST_UNITS)
export const SUMO_LEAST_UNITS = 14;
// the view's own field of view (the spec's "fov": else the player's camera's, which may be anything), and the
// picture's half height over the distance as rViewport::Perspective makes it: the fov across widened on a screen
// wider than 3:2, so tan(fov / 2) / 1.5 on any wide screen
export const SUMO_FOV = 80;
export const SUMO_HALF_HIGH = Math.tan((SUMO_FOV * Math.PI) / 360) / 1.5;
const AIM_DOWN = 4.5; // degrees: the engine aims an orbit on a point a little nearer, so it sits above the middle

// the sumo zone: the one zone of no team (the largest if there are more)
export function sumoZone(zones: ZoneFact[]): ZoneFact | null {
  const free = zones.filter((z) => !z.side && z.radius > 0);
  return free.length ? free.reduce((a, z) => (z.radius > a.radius ? z : a)) : null;
}

// a zone's radius at round time t from its states (radii: t, radius, change a second, ...); none: its first radius
export function zoneRadiusAt(z: Pick<ZoneFact, "radius" | "radii">, t: number): number {
  const r = z.radii;
  if (!r || r.length < 3) return z.radius;
  let at = 0;
  for (let i = 0; i + 2 < r.length && r[i] <= t; i += 3) at = i;
  return Math.max(0, r[at + 1] + r[at + 2] * Math.max(0, t - r[at]));
}

// the share of the picture's height that a ring of radius r takes, seen from `dist` away at `pitch` degrees down
// (the near and the far edge on the line to the eye; the engine's aim a little nearer than the middle)
export function ringShare(dist: number, r: number, pitch = SUMO_PITCH, halfHigh = SUMO_HALF_HIGH): number {
  const p = (pitch * Math.PI) / 180;
  const across = dist * Math.cos(p);
  const high = dist * Math.sin(p);
  const axis = Math.atan2(high, across) + (AIM_DOWN * Math.PI) / 180;
  const up = (s: number) => Math.tan(axis - Math.atan2(high, across - s)) / halfHigh; // -1 the foot, 1 the top
  return (up(-r) - up(r)) / 2;
}

// the distance at which the ring takes `share` of the height (the share falls as the distance grows)
export function ringDistance(r: number, share: number, pitch = SUMO_PITCH, halfHigh = SUMO_HALF_HIGH): number {
  let lo = r * 1.05;
  let hi = r * 200;
  for (let i = 0; i < 60; i++) {
    const mid = (lo + hi) / 2;
    if (ringShare(mid, r, pitch, halfHigh) > share) lo = mid;
    else hi = mid;
  }
  return (lo + hi) / 2;
}

// the distance wanted at round time t: from the start view (the first ring at the first of SUMO_RING) to the end view
// (a ring of the nearest view's radius at the last), never so near that the ring as it is then takes more than
// SUMO_RING_MOST of the height
export function sumoDistance(z: Pick<ZoneFact, "radius" | "radii">, t: number): number {
  const least = Math.max(SUMO_LEAST_UNITS, z.radius * SUMO_LEAST);
  const start = ringDistance(z.radius, SUMO_RING[0]);
  const end = Math.min(start, ringDistance(least, SUMO_RING[1]));
  const eased = end + (start - end) * Math.exp(-t / SUMO_IN_SECONDS);
  return Math.max(eased, ringDistance(Math.max(least, zoneRadiusAt(z, t)), SUMO_RING_MOST));
}

// the engine's curve nearest the distances wanted over the round (to 4 minutes at most): too near counts double
// (the ring would leave the picture)
export function sumoZoom(z: Pick<ZoneFact, "radius" | "radii">, length = 180): { start: number; zoom: [number, number] } {
  const until = Math.max(30, Math.min(240, length || 180));
  const times = Array.from({ length: 49 }, (_, i) => (until * i) / 48);
  const want = times.map((t) => sumoDistance(z, t));
  const start = want[0];
  let best: [number, number] = [1, 60];
  let bestErr = Infinity;
  for (let a = 0; a <= 90; a++) {
    const near = 0.1 + (0.9 * a) / 90;
    for (let b = 0; b <= 60; b++) {
      const seconds = 4 * Math.pow(60, b / 60); // 4 s to 240 s
      let err = 0;
      for (let i = 0; i < times.length; i++) {
        const d = start * (near + (1 - near) * Math.exp(-times[i] / seconds));
        const e = (d - want[i]) / want[i];
        err += e < 0 ? 4 * e * e : e * e;
      }
      if (err < bestErr) {
        bestErr = err;
        best = [near, seconds];
      }
    }
  }
  return { start, zoom: best };
}

export function sumoSpec(z: Pick<ZoneFact, "x" | "y" | "radius" | "radii">, length?: number): ShotSpec {
  const { start, zoom } = sumoZoom(z, length);
  const p = (SUMO_PITCH * Math.PI) / 180;
  return { mode: "orbit", x: z.x, y: z.y, radius: start * Math.cos(p), height: start * Math.sin(p), ...SUMO_TURN, zoom, fov: SUMO_FOV };
}

export const WIDE: ShotSpec = { mode: "orbit", radius: 230, height: 210, speed: 1.2 };

// degrees a second: slow enough that the base stays the picture, not the turning; with its attackers (watch: the
// other side's cycles), the view moves behind the ones within 3.2 base radii, looking past them at the base, and backs off
// to keep them and the base in the picture (the engine's framing, API.md replayView orbit)
export function zoneOrbit(x: number, y: number, radius: number, watch?: number[]): ShotSpec {
  const r = Math.max(32, radius * 2.4);
  const spec: ShotSpec = { mode: "orbit", x, y, radius: r, height: r * 0.66, speed: 2 };
  return watch?.length ? { ...spec, watch, base: radius, reach: radius * 3.2 } : spec;
}

// the auto camera's base shot: from behind the zone, at most 20 units past the rim (over the
// stands' first rows: the rim wall in the picture's foot), looking out at the field; only its height changes, 1.4
// to 3.2 radii, and the angle with it, 48 degrees down low
// to 60 high (trails from straight above look worse): close, so the names over cycles near each other stay apart.
// As low as the zone and the cycles within 2.2 radii of it (both sides) allow; cycles may be cut at the sides, not
// one in its last 3 s (dying: the round's deaths). It never moves to the side (the engine's frame view with reach,
// API.md replayView). Null without the arena's middle
export function zoneBack(z: Pick<ZoneFact, "x" | "y" | "radius">, middle: [number, number] | null, players: number[], dying: number[] = [], toward: [number, number] | null = null): ShotSpec | null {
  if (!middle) return null;
  const span = Math.hypot(middle[0] - z.x, middle[1] - z.y);
  if (span < 1) return null;
  const r3 = (v: number) => Math.round(v * 1000) / 1000;
  // looking at the arena's middle, or through the zone at a point given (the action)
  const at = toward && Math.hypot(toward[0] - z.x, toward[1] - z.y) > z.radius * 0.5 ? toward : middle;
  const far = Math.hypot(at[0] - z.x, at[1] - z.y);
  const dir: [number, number] = [r3((at[0] - z.x) / far), r3((at[1] - z.y) / far)];
  const r1 = (v: number) => Math.round(v * 10) / 10;
  const spec: ShotSpec = { mode: "frame", players, dir, at: [z.x, z.y], reach: r1(z.radius * 2.2), base: z.radius, behind: 20, pitch: 60, low: 48, margin: 15, min: r1(z.radius * 1.4), high: r1(z.radius * 3.2) };
  return dying.length ? { ...spec, dying } : spec;
}

// where the cycles drove: the arena is at least this (a round without its bounds); null without paths
export function pathBounds(paths: Map<number, number[]> | undefined): RoundFacts["bounds"] {
  let x0 = Infinity;
  let y0 = Infinity;
  let x1 = -Infinity;
  let y1 = -Infinity;
  for (const path of paths?.values() ?? [])
    for (let i = 0; i + 2 < path.length; i += 6) {
      x0 = Math.min(x0, path[i + 1]);
      x1 = Math.max(x1, path[i + 1]);
      y0 = Math.min(y0, path[i + 2]);
      y1 = Math.max(y1, path[i + 2]);
    }
  return x1 > x0 && y1 > y0 ? { x0, y0, x1, y1 } : null;
}

export const ORBIT_SPIN = 3;// degrees a second the base view goes round a zone (the orbit camera, the auto camera)

// the cycles that attack a side's base: the other side's
export function attackersOf(side: "a" | "b" | null | undefined, sides: Map<number, "a" | "b"> | undefined): number[] {
  if (!side || !sides) return [];
  return [...sides].filter(([, s]) => s !== side).map(([id]) => id).sort((p, q) => p - q);
}

// both bases side by side: side a's on the left, each half turned so its up is the way that side's cycles
// face at the spawn (their first states' mean heading); null without a base for each side
export function splitSpec(f: Pick<RoundFacts, "zones" | "paths" | "sides">): ShotSpec | null {
  const a = f.zones.find((z) => z.side === "a");
  const b = f.zones.find((z) => z.side === "b");
  if (!a || !b) return null;
  const heading = (side: "a" | "b"): [number, number] | [] => {
    let x = 0;
    let y = 0;
    for (const [id, path] of f.paths ?? []) {
      if (f.sides?.get(id) !== side || path.length < 6) continue;
      x += path[3];
      y += path[4];
    }
    const n = Math.hypot(x, y);
    return n > 1e-3 ? [Math.round((x / n) * 1000) / 1000, Math.round((y / n) * 1000) / 1000] : [];
  };
  return { mode: "split", a: [a.x, a.y, a.radius, ...heading("a")], b: [b.x, b.y, b.radius, ...heading("b")] };
}

const dist = (ax: number, ay: number, bx: number, by: number) => Math.hypot(ax - bx, ay - by);

// the opening: the cycles that go forward (2.5 base radii out of their base in the first 8 s; else all), kept in the
// picture (55 units round them: clear of the team lists at the sides) from the side, looking across the line between
// the bases with side a's on the left, 32 degrees down,
// never turning: at the spawn it holds both teams, and it closes in as they drive to the middle (the engine's frame
// view, API.md replayView). Null without both bases or the cycles' paths
export function openingSpec(f: Pick<RoundFacts, "zones" | "paths" | "sides">): ShotSpec | null {
  const a = f.zones.find((z) => z.side === "a");
  const b = f.zones.find((z) => z.side === "b");
  const paths = f.paths;
  const sides = f.sides;
  if (!a || !b || !paths?.size || !sides?.size) return null;
  const span = Math.hypot(b.x - a.x, b.y - a.y) || 1;
  // looking this way, b is on the right
  const dir: [number, number] = [Math.round((-(b.y - a.y) / span) * 1000) / 1000, Math.round(((b.x - a.x) / span) * 1000) / 1000];
  const home = (side: "a" | "b") => (side === "a" ? a : b);
  const forward: number[] = [];
  const all: number[] = [];
  for (const [id, path] of paths) {
    const side = sides.get(id);
    if (!side) continue;
    all.push(id);
    const base = home(side);
    for (let t = 0; t < 8; t += 0.5) {
      const p = posAt(path, t);
      if (p && dist(p[0], p[1], base.x, base.y) > base.radius * 2.5) {
        forward.push(id);
        break;
      }
    }
  }
  const players = (forward.length ? forward : all).sort((p, q) => p - q);
  const mid: [number, number] = [(a.x + b.x) / 2, (a.y + b.y) / 2];
  return { mode: "frame", players, dir, at: mid, in: splitTime(players, paths, dir), pitch: 32, margin: 55, min: 60 };
}

// when the teams split (the opening only closes in until then): the first time one of the
// cycles that go forward has turned off its line from the spawn (more than 25 units across the line between the
// bases); 12 s if none has
function splitTime(ids: number[], paths: Map<number, number[]>, dir: [number, number]): number {
  const at0 = new Map<number, number>();
  for (const id of ids) {
    const p = posAt(paths.get(id) ?? [], 0);
    if (p) at0.set(id, p[0] * dir[0] + p[1] * dir[1]);
  }
  for (let t = 0.5; t <= 12; t += 0.25)
    for (const [id, a] of at0) {
      const p = posAt(paths.get(id) ?? [], t);
      if (p && Math.abs(p[0] * dir[0] + p[1] * dir[1] - a) > 25) return t;
    }
  return 12;
}

export function planShots(f: RoundFacts): Shot[] {
  const length = Math.max(0, f.length);
  const wide = wideSpec(f);
  const bases = f.zones.filter((z) => z.side);
  const split = splitSpec(f);
  const sideOf = f.sides ?? new Map<number, "a" | "b">();
  // the arena's middle (its bounds, else where the cycles drove), for the base shots
  const area = f.bounds ?? pathBounds(f.paths);
  const middle: [number, number] | null = area ? [(area.x0 + area.x1) / 2, (area.y0 + area.y1) / 2] : null;
  const everyone = [...sideOf.keys()].sort((p, q) => p - q);
  const paths = f.paths ?? new Map<number, number[]>();
  const deathOf = new Map<number, number>();
  for (const e of f.events) if (e.target?.id != null && (e.kind === "kill" || e.kind === "suicide" || e.kind === "teamkill" || e.kind === "death")) deathOf.set(e.target.id, e.t);
  // the round's deaths for the base shots: id, time, ...
  const dyingAll = [...deathOf].flatMap(([id, t]) => [id, Math.round(t * 100) / 100]);
  const where = (id: number, t: number) => {
    const d = deathOf.get(id);
    if (d !== undefined && t > d) return null;
    const p = paths.get(id);
    return p ? posAt(p, t) : null;
  };
  const enemyBase = (id: number) => {
    const s = sideOf.get(id);
    return s ? bases.find((z) => z.side !== s) ?? null : null;
  };

  // ---- the subjects ----
  const cands: Candidate[] = [];
  const add = (c: Candidate) => {
    c.from = Math.max(0, c.from);
    c.to = Math.min(length, c.to);
    if (c.to > c.from) cands.push(c);
  };
  const cutVictims = new Set<string>();
  for (const e of f.events) if (e.kind === "cut" && e.target?.id != null) cutVictims.add(e.target.id + "@" + Math.round(e.t));
  let centers = 0;
  for (const e of f.events) {
    const who = e.actor?.id ?? null;
    if (e.kind === "cut" && who !== null) {
      const d = deathOf.get(who);
      add({ from: e.t - 5, to: Math.min(e.t + 2, d !== undefined ? d + 1.5 : Infinity), t: e.t, prio: PRIO.cut, why: "cut", player: who, zone: null });
    } else if (e.kind === "center" && who !== null) {
      centers++;
      add({ from: e.t - 4, to: centerEnd(who, e.t), t: e.t, prio: PRIO.center, why: "center", player: who, zone: null });
    } else if (e.kind === "hole" && who !== null) {
      add({ from: e.t - 4, to: e.t + 1.5, t: e.t, prio: PRIO.hole, why: "hole", player: who, zone: null });
    } else if (e.kind === "conquest") {
      // sumo: points for teams in the zone are no base about to fall
      if (f.sumo) continue;
      const z = f.zones.find((x) => x.fell !== null && Math.abs(x.fell - e.t) < 0.5) ?? f.zones.find((x) => x.side === e.lost);
      if (z) add({ from: e.t - 5, to: e.t + 3, t: e.t, prio: PRIO.base, why: "base", player: null, zone: z });
    } else if ((e.kind === "kill" || e.kind === "teamkill" || e.kind === "suicide" || e.kind === "death") && e.target?.id != null) {
      // sumo (team sumo, sumobar): the slow orbit closing in is the view, the deaths happen in it
      if (f.sumo) continue;
      const id = e.target.id;
      // a cut's victim is the cut's shot
      if ([-1, 0, 1].some((k) => cutVictims.has(id + "@" + (Math.round(e.t) + k)))) continue;
      add({ from: e.t - 4, to: e.t + 1.5, t: e.t, prio: e.kind === "kill" ? PRIO.kill : PRIO.death, why: "kill", player: id, zone: null });
    }
  }
  // no tronstats for the round: the first attacker of each side near the other base, early in the round
  if (!centers && !f.plays && paths.size)
    for (const side of ["a", "b"] as const) {
      const target = bases.find((z) => z.side && z.side !== side);
      if (!target) continue;
      let first: { id: number; t: number } | null = null;
      for (const [id] of paths) {
        if (sideOf.get(id) !== side) continue;
        for (let t = 0; t < Math.min(OPEN_MAX, length); t += STEP) {
          const p = where(id, t);
          if (p && dist(p[0], p[1], target.x, target.y) < NEAR_BASE * target.radius) {
            if (!first || t < first.t) first = { id, t };
            break;
          }
        }
      }
      if (first) add({ from: first.t - 4, to: centerEnd(first.id, first.t), t: first.t, prio: PRIO.center, why: "center", player: first.id, zone: null, found: true });
    }
  // a center or a hole from each side at once (as tronstats records them): the split view on the two, until both
  // are over, and through a death of either that comes within 4 s of that (the crash in its half, the other one
  // living on beside it)
  const centersNow = cands.filter((c) => (c.why === "center" || c.why === "hole") && c.player !== null && !c.found);
  for (const p of centersNow)
    for (const q of centersNow) {
      if (sideOf.get(p.player as number) !== "a" || sideOf.get(q.player as number) !== "b") continue;
      const from = Math.max(p.from, q.from);
      // both at once: they overlap by a second at least, and both live at its start
      if (Math.min(p.to, q.to) - from < 1) continue;
      if ([p.player as number, q.player as number].some((id) => (deathOf.get(id) ?? Infinity) <= from)) continue;
      let to = Math.max(p.to, q.to);
      for (const id of [p.player as number, q.player as number]) {
        const d = deathOf.get(id);
        if (d !== undefined && d >= from && d <= to + 4) to = Math.max(to, Math.min(length, d + HOLD_AFTER));
      }
      if (to - from >= MIN_SHOT) add({ from, to, t: Math.min(p.t, q.t), prio: PRIO.pair, why: p.why === "hole" && q.why === "hole" ? "hole" : "center", player: null, zone: null, pair: [p.player as number, q.player as number] });
    }
  cands.sort((p, q) => p.t - q.t);

  // the opening, from the side on the cycles that go forward
  const openSpec = openingSpec(f);

  // a center lasts until its player dies (3 s on) or has been away from the other base for 1.5 s
  function centerEnd(id: number, t0: number): number {
    const z = enemyBase(id);
    const d = deathOf.get(id);
    if (!z || !paths.has(id)) return Math.min(t0 + 6, d !== undefined ? d + 3 : Infinity);
    let lastNear = t0;
    for (let t = t0; t < length; t += STEP) {
      if (d !== undefined && t > d) return d + 3;
      const p = where(id, t);
      if (p && dist(p[0], p[1], z.x, z.y) < NEAR_BASE * z.radius) lastNear = t;
      else if (t - lastNear > 1.5) return t;
    }
    return length;
  }

  // ---- the pressure on each base, for the quiet stretches ----
  const pressure = (z: ZoneFact, t: number) => {
    let score = 0;
    const third = Math.max(1, (f.bounds ? Math.max(f.bounds.y1 - f.bounds.y0, f.bounds.x1 - f.bounds.x0) : 500) / 3);
    for (const [id] of paths) {
      const s = sideOf.get(id);
      if (!s || s === z.side) continue;
      const p = where(id, t);
      if (!p) continue;
      const d = dist(p[0], p[1], z.x, z.y);
      if (d < z.radius) score += 3;
      else if (d < third) score += 1;
    }
    return score;
  };

  // the base where a cycle subject's moment and another one's (a death, a hole, a cut of another cycle within
  // SHARED s) both happen, each within HAND_OUT of it: the base view shows both (Tamsin's death
  // followed, wind's hole at the same base 0.2 s on missed)
  const shared = new Map<Candidate, ZoneFact | null>();
  const sharedBase = (c: Candidate): ZoneFact | null => {
    if (c.player === null || !bases.length) return null;
    const known = shared.get(c);
    if (known !== undefined) return known;
    let found: ZoneFact | null = null;
    const p = where(c.player, c.t - 0.1);
    if (p)
      for (const o of cands) {
        if (found) break;
        if (o === c || o.player === null || o.player === c.player || o.pair || Math.abs(o.t - c.t) > SHARED) continue;
        if (o.why !== "kill" && o.why !== "hole" && o.why !== "cut") continue;
        const q = where(o.player, o.t - 0.1);
        if (!q) continue;
        found = bases.find((z) => dist(p[0], p[1], z.x, z.y) < HAND_OUT * z.radius && dist(q[0], q[1], z.x, z.y) < HAND_OUT * z.radius) ?? null;
      }
    shared.set(c, found);
    return found;
  };

  // ---- step through the round ----
  type Step = { subject: string; why: string; player: number | null; zone: ZoneFact | null; moment: number | null; pair?: [number, number] };
  const steps: Step[] = [];
  let held: Candidate | null = null;
  let onZone: ZoneFact | null = null; // the base a cycle subject is watched from
  let opened = false;
  let bothFor = 0; // how long both bases have been attacked
  for (let t = 0; t < length; t += STEP) {
    bothFor = split && bases.length >= 2 && bases.every((z) => pressure(z, t) >= SPLIT_PRESS) ? bothFor + STEP : 0;
    const splitNow = bothFor >= SPLIT_HOLD;
    const active = cands.filter((c) => c.from <= t && t < c.to);
    let pick: Candidate | null = null;
    for (const c of active) if (!pick || c.prio > pick.prio || (c.prio === pick.prio && c.t < pick.t)) pick = c;
    // the held subject stays while it is active, unless one far higher comes; never in a crash's hold
    if (held && held.from <= t && t < held.to) {
      const inHold = t >= held.t - HOLD_BEFORE && t <= held.t + HOLD_AFTER;
      if (!pick || inHold || pick.prio < held.prio + 2) pick = held;
      // the held moment 0.4 s past and a death, a hole or a cut due within LEAD: that one, for its lead-in
      if (t > held.t + 0.4) {
        let due: Candidate | null = null;
        for (const c of active)
          if (c !== held && !c.pair && (c.why === "kill" || c.why === "hole" || c.why === "cut") && c.t > t && c.t - t <= LEAD && c.prio >= held.prio - 1.5 && (!due || c.t < due.t)) due = c;
        if (due) pick = due;
      }
    }
    const was = held as Candidate | null;
    if ((pick?.player ?? null) !== (was?.player ?? null)) onZone = null;
    held = pick;
    if (pick) opened = true;

    if (pick?.pair) {
      steps.push({ subject: "pair", why: pick.why, player: null, zone: null, moment: pick.t, pair: pick.pair });
      continue;
    }
    if (pick?.zone) {
      // a base about to fall while the other is attacked too: both
      if (splitNow) steps.push({ subject: "split", why: "split", player: null, zone: null, moment: pick.t });
      else steps.push({ subject: "z" + pick.zone.id, why: pick.why, player: null, zone: pick.zone, moment: pick.t });
      continue;
    }
    if (pick && pick.player !== null) {
      // near a base: the base's orbit watches it (hysteresis), not in the run-up to its moment
      const p = where(pick.player, t);
      const nearMoment = t >= pick.t - 1.5 && t <= pick.t + 1;
      if (p && bases.length) {
        // out beyond HAND_OUT, not in the last HOLD_BEFORE before its moment (no cut just before a death; the base
        // view keeps a cycle about to die in its picture from twice its reach)
        if (onZone && dist(p[0], p[1], onZone.x, onZone.y) > HAND_OUT * onZone.radius && t < pick.t - HOLD_BEFORE) onZone = null;
        // not in the run-up to its moment, unless the camera is on that base already (the death in its view)
        if (!onZone) {
          // the base the camera is on already keeps it out to HAND_OUT (no cut away and back)
          const on = steps[steps.length - 1]?.subject;
          const z = bases.find((z) => dist(p[0], p[1], z.x, z.y) < (on === "z" + z.id ? HAND_OUT : HAND_IN) * z.radius) ?? null;
          if (z && (!nearMoment || on === "z" + z.id)) onZone = z;
        }
      }
      // another death, hole or cut within SHARED of its moment at the same base: that base's view, for both
      if (!onZone) onZone = sharedBase(pick);
      if (onZone) steps.push({ subject: "z" + onZone.id, why: pick.why, player: pick.player, zone: onZone, moment: pick.t });
      else steps.push({ subject: "p" + pick.player, why: pick.why, player: pick.player, zone: null, moment: pick.t });
      continue;
    }
    // quiet: the opening stays wide until an attacker nears a base; then the pressed base, else wide
    let best: ZoneFact | null = null;
    let bestScore = 0;
    for (const z of bases) {
      const s = pressure(z, t);
      if (s > bestScore) {
        best = z;
        bestScore = s;
      }
    }
    if (!opened && best && bestScore >= 3) opened = true;
    if (opened && splitNow) steps.push({ subject: "split", why: "split", player: null, zone: null, moment: null });
    else if (opened && best && bestScore >= 2) steps.push({ subject: "z" + best.id, why: "press", player: null, zone: best, moment: null });
    // the opening from the side (until the first subject or an attacker at a base)
    else if (!opened && openSpec) steps.push({ subject: "open", why: "wide", player: null, zone: null, moment: null });
    else steps.push({ subject: "wide", why: "wide", player: null, zone: null, moment: null });
  }

  // ---- runs, then the holds ----
  type Run = { from: number; to: number; s: Step };
  let runs: Run[] = [];
  steps.forEach((s, i) => {
    const t = i * STEP;
    const last = runs[runs.length - 1];
    if (last && last.s.subject === s.subject) last.to = Math.min(length, t + STEP);
    else runs.push({ from: t, to: Math.min(length, t + STEP), s });
  });
  // a view that leaves and comes back within GAP_HOLD stays (unless what came between is a cut)
  for (let i = 1; i + 1 < runs.length; i++) {
    const [a, b, c] = [runs[i - 1], runs[i], runs[i + 1]];
    const moment = b.s.player !== null && (b.s.why === "cut" || b.s.why === "kill" || b.s.why === "hole" || b.s.why === "center");
    if (a.s.subject === c.s.subject && b.to - b.from < GAP_HOLD && !moment && b.s.subject !== "pair") {
      a.to = c.to;
      runs.splice(i, 2);
      i--;
    }
  }
  // MIN_SHOT: a short run joins the one before (the first one the next)
  const out: Run[] = [];
  for (const r of runs) {
    const last = out[out.length - 1];
    if (last && (r.to - r.from < MIN_SHOT || last.s.subject === r.s.subject)) last.to = r.to;
    else out.push({ ...r });
  }
  if (out.length > 1 && out[0].to - out[0].from < MIN_SHOT) {
    out[1].from = out[0].from;
    out.shift();
  }
  runs = out;

  // a base shot: the base view going round the zone, from the side that looks through the zone
  // at the action as the shot opens (its cycle, else the attackers within 3 radii; else from behind the zone); the
  // next shot on the same base goes on turning from where it is
  const actionAt = (s: Step, t: number): [number, number] | null => {
    const z = s.zone;
    if (!z) return null;
    if (s.player !== null) return where(s.player, t);
    let x = 0;
    let y = 0;
    let n = 0;
    for (const [id] of paths) {
      if (sideOf.get(id) === z.side) continue;
      const p = where(id, t);
      if (p && dist(p[0], p[1], z.x, z.y) < 3 * z.radius) {
        x += p[0];
        y += p[1];
        n++;
      }
    }
    return n ? [x / n, y / n] : null;
  };
  let lastBase: { zone: number; spec: ShotSpec } | null = null;
  const baseShot = (s: Step, from: number, to: number): ShotSpec | null => {
    const z = s.zone;
    if (!z) return null;
    if (lastBase && lastBase.zone === z.id) return lastBase.spec;
    // a cut from the other base: the same angle round this one as round that one (from looking at the arena's
    // middle), on the same turn's clock, so the cut matches
    let toward = actionAt(s, Math.min(to, from + 1.5));
    let spinAt = Math.round(from * 100) / 100;
    const was = lastBase ? f.zones.find((x) => x.id === lastBase?.zone) : null;
    const wasSpec = lastBase?.spec;
    if (was && middle && wasSpec && wasSpec.mode === "frame" && wasSpec.spinAt !== undefined) {
      const behind = (q: { x: number; y: number }) => Math.atan2(middle[1] - q.y, middle[0] - q.x);
      const turn = Math.atan2(wasSpec.dir[1], wasSpec.dir[0]) - behind(was);
      const a = behind(z) + turn;
      toward = [z.x + Math.cos(a) * 100, z.y + Math.sin(a) * 100];
      spinAt = wasSpec.spinAt;
    }
    const back = zoneBack(z, middle, everyone, dyingAll, toward);
    if (!back) return null;
    const spec = { ...back, spin: ORBIT_SPIN, spinAt } as ShotSpec;
    lastBase = { zone: z.id, spec };
    return spec;
  };
  const shots: Shot[] = runs.map((r, i) => {
    const s = r.s;
    if (!s.zone) lastBase = null;
    const spec: ShotSpec =
      s.subject === "open" && openSpec
        ? openSpec
        : s.subject === "pair" && s.pair
          ? { mode: "split", chase: s.pair }
          : s.subject === "split" && split
            ? split
            : s.zone
              ? baseShot(s, r.from, r.to) ?? zoneOrbit(s.zone.x, s.zone.y, s.zone.radius, attackersOf(s.zone.side, f.sides))
              : s.player !== null
                ? { mode: "chase", player: s.player }
                : wide;
    const prev = i > 0 ? runs[i - 1].s : null;
    // related: to or from the wide orbit, the same cycle, a cycle handed to its base and back; the split view
    // always cuts (two pictures do not glide out of one)
    const twoPictures = (x: string) => x === "split" || x === "pair";
    const sideways = (x: string) => x === "open";
    const glide =
      !!prev &&
      !twoPictures(prev.subject) &&
      !twoPictures(s.subject) &&
      (prev.subject === "wide" || s.subject === "wide" || sideways(prev.subject) || sideways(s.subject) || (prev.player !== null && prev.player === s.player) || (!!prev.zone && !!s.zone && prev.zone.id === s.zone.id));
    return { from: r.from, to: r.to, spec, subject: s.subject, player: s.player, glide, why: s.why };
  });
  if (!shots.length) shots.push({ from: 0, to: length, spec: wide, subject: "wide", player: null, glide: false, why: "wide" });
  return shots;
}

export function shotAt(plan: Shot[], t: number): Shot | null {
  let lo = 0;
  let hi = plan.length - 1;
  while (lo <= hi) {
    const mid = (lo + hi) >> 1;
    if (plan[mid].to <= t) lo = mid + 1;
    else if (plan[mid].from > t) hi = mid - 1;
    else return plan[mid];
  }
  return plan[plan.length - 1] ?? null;
}

export type { ReplayEvent };
