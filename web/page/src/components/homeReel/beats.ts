// The home menu's list of segments: what a still view of a segment's beats holds, and
// how it is placed (track.ts makes the segment's camera of them). A view holds, in the free part of the picture right of
// the menu, the beat's place, the one who does it over the 1.5 s before it, the one it is done to over the 1.2 s before
// it dies (each within 60 units of the place), and the base for a conquest or a team going in. Beats close in time and
// place share a view. A beat's player not in the round: its place alone.
import type { Beat } from "../../platform/homeModel";
import type { ZoneFact } from "../tournaments/history/replay/model";
import { headingAt } from "./camera";


export interface BeatRound {
  id(name: string | null): number | null; // a beat's player in the round
  paths: Map<number, number[]>;
  deaths: Map<number, number[]>; // each player's death times
  zones: ZoneFact[];
  middle: [number, number] | null; // the arena's middle
  bounds?: { x0: number; y0: number; x1: number; y1: number } | null; // the arena's floor (a chase's eye stays over it)
}

// the picture: the share of its width the menu leaves free (right of it), its width over its height, and the shares of
// its height where the free part starts (below the top bar and the status cells) and ends (above the footer line)
export interface Picture {
  free: number;
  aspect: number;
  top?: number; // TOP without
  bottom?: number; // 1 without
}

export const BEAT_FOV = 60;
const LEAD = 1.5; // seconds of a beat's players before it (the one it is done to: TARGET_LEAD)
const TARGET_LEAD = 1.2;
const GROUP_SECONDS = 2; // beats this near in time ...
const GROUP_UNITS = 40; // ... and place share a shot
const MOST_SHOTS = 4; // a follow segment has no more shots: the nearest in time are joined first
const MARGIN = 5; // units round what a shot holds
const LEAST = 16; // the least half width: a single place is never a zoom on an empty spot
const ZONE_NEAR = 80;
const PLAYER_REACH = 60; // units from a beat's place: its players farther away are not in its view
const TOP = 0.11; // the share of the picture's height under the top bar, when the page does not say
const EDGE = 0.05; // of the free part's half width and of the picture's half height: kept clear inside its edges

type P = [number, number];

// where a cycle is at t: its last state before t, driven straight on (a cycle between two states drives straight; the
// viewer's posAt stops 4 s past a state, but a long straight has no state, and the beats' times are before its death)
export function posOn(path: number[], t: number): P | null {
  const n = Math.floor(path.length / 6);
  if (!n || t < path[0]) return null;
  let lo = 0;
  let hi = n - 1;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (path[mid * 6] <= t) lo = mid;
    else hi = mid - 1;
  }
  const k = lo * 6;
  const dt = t - path[k];
  return [path[k + 1] + path[k + 3] * path[k + 5] * dt, path[k + 2] + path[k + 4] * path[k + 5] * dt];
}

// where a cycle is at t, closer than posOn for a camera that sits near it: between two states it drives from the one to
// the other, its speed going from the first's to the second's (a cycle along a wall speeds up, so the first state's
// speed falls behind it); past the last state as posOn
export function posAlong(path: number[], t: number): P | null {
  const n = Math.floor(path.length / 6);
  if (!n || t < path[0]) return null;
  let lo = 0;
  let hi = n - 1;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (path[mid * 6] <= t) lo = mid;
    else hi = mid - 1;
  }
  if (lo === n - 1) return posOn(path, t);
  const k = lo * 6, j = k + 6;
  const T = path[j] - path[k], tau = t - path[k];
  if (T <= 1e-6) return [path[j + 1], path[j + 2]];
  const dx = path[j + 1] - path[k + 1], dy = path[j + 2] - path[k + 2];
  const v0 = path[k + 5], v1 = path[j + 5];
  const run = (x: number) => v0 * x + ((v1 - v0) * x * x) / (2 * T);
  const share = run(T) > 1e-6 ? run(tau) / run(T) : tau / T;
  return [path[k + 1] + dx * share, path[k + 2] + dy * share];
}

// the places a beat needs in the picture
// zone: the base near the beat belongs in the picture too (a conquest, a team going in, a push at the zone's edge, the
// last two at the zone, a tronstats cut into a defense ring); a wall cut near a base is held without its zone
export function beatPoints(b: Beat, r: BeatRound, zone = b.what === "conquest" || b.what === "enter"): P[] {
  const out: P[] = [[b.x, b.y]];
  const deathOf = (id: number, after: number) => (r.deaths.get(id) ?? []).find((t) => t >= after - 0.05) ?? Infinity;
  const sample = (id: number | null, from: number, to: number) => {
    if (id === null) return;
    const path = r.paths.get(id);
    if (!path) return;
    // a cycle that died before the window has no place in it (its path's last state would drive on forever)
    if ((r.deaths.get(id) ?? []).some((d) => d < from - 0.05)) return;
    const end = Math.min(to, deathOf(id, from));
    for (let t = from; t <= end + 1e-6; t += 0.5) {
      const p = posOn(path, t);
      // a player far from the place (the one whose wall it was, across the arena) is not part of its picture
      if (p && Math.hypot(p[0] - b.x, p[1] - b.y) <= PLAYER_REACH) out.push(p);
    }
  };
  sample(r.id(b.who), b.t - LEAD, b.t + 0.5);
  sample(r.id(b.target), b.t - TARGET_LEAD, b.t);
  if (zone || b.what === "cut") {
    let best: ZoneFact | null = null;
    for (const z of r.zones) if (Math.hypot(z.x - b.x, z.y - b.y) < ZONE_NEAR && (!best || Math.hypot(z.x - b.x, z.y - b.y) < Math.hypot(best.x - b.x, best.y - b.y))) best = z;
    // a cut is a tronstats cut (into a defense ring) when it is in or at the ring: the cutter, its target and the base's
    // middle in one frame (not the whole ring: the players stay large), seen from behind the cutter (cutBase, lookOf)
    if (best && !zone && Math.hypot(best.x - b.x, best.y - b.y) > best.radius * 1.6) best = null;
    if (best && !zone) out.push([best.x, best.y]);
    else if (best) out.push([best.x - best.radius, best.y], [best.x + best.radius, best.y], [best.x, best.y - best.radius], [best.x, best.y + best.radius]);
  }
  return out;
}

// the beats that share a shot (near in time and place), in order; at most `most` shots: the two next to each other
// nearest in time are joined until there are no more
export function groupBeats(beats: Beat[], most = MOST_SHOTS): Beat[][] {
  const out: Beat[][] = [];
  for (const b of beats) {
    const g = out[out.length - 1];
    const last = g?.[g.length - 1];
    if (g && last && b.t - last.t <= GROUP_SECONDS && Math.hypot(b.x - last.x, b.y - last.y) <= GROUP_UNITS) g.push(b);
    else out.push([b]);
  }
  while (out.length > Math.max(1, most)) {
    let k = 0;
    for (let i = 1; i + 1 < out.length; i++) if (out[i + 1][0].t - out[i][out[i].length - 1].t < out[k + 1][0].t - out[k][out[k].length - 1].t) k = i;
    out.splice(k, 2, [...out[k], ...out[k + 1]]);
  }
  return out;
}

// the free part of the picture as fitPose fits into it: its half width (xt, in the picture's half widths, from its middle)
// and its top and bottom (yt, yb, in the picture's half heights, up is +1), EDGE inside its edges
export function freeBox(pic: Picture): { xt: number; yt: number; yb: number } {
  const free = Math.max(0.3, Math.min(1, pic.free));
  return {
    xt: free * (1 - EDGE),
    yt: 1 - 2 * Math.max(0, Math.min(0.45, pic.top ?? TOP)) - EDGE,
    yb: -1 + 2 * (1 - Math.max(0.55, Math.min(1, pic.bottom ?? 1))) + EDGE
  };
}

// a still camera that holds the points in the free part of the picture, looking along dir (on the floor), pitch degrees
// down: the eye back and up as little as they need, the look point placed so that they sit in the middle of the free
// part (right of the menu: the lens shift; below the top bar and the status cells, above the footer line: `pic.top`,
// `pic.bottom`), as the engine draws it (rViewport::Perspective: the horizontal half angle widened for a wide picture)
// `about`: the middle of the picture there (the beat's place, a base's middle), the extent the same on each side of it;
// with `core`, the circle of that radius round it (a base's ring) is what sits in the middle of the free part (the far
// half of a deep box is drawn smaller: centring the box would put the ring above the middle)
export function fitPose(points: P[], dir: P, pitch: number, pic: Picture, fov = BEAT_FOV, about: P | null = null, core = 0): { eye: [number, number, number]; target: [number, number, number]; center: P } {
  const n = Math.hypot(dir[0], dir[1]) || 1;
  const d: P = [dir[0] / n, dir[1] / n];
  const right: P = [d[1], -d[0]];
  const us = points.map((p) => p[0] * right[0] + p[1] * right[1]);
  const vs = points.map((p) => p[0] * d[0] + p[1] * d[1]);
  let u0 = Math.min(...us), u1 = Math.max(...us), v0 = Math.min(...vs), v1 = Math.max(...vs);
  const av = about ? about[0] * d[0] + about[1] * d[1] : 0;
  if (about) {
    const au = about[0] * right[0] + about[1] * right[1];
    const eu = Math.max(au - u0, u1 - au), ev = Math.max(av - v0, v1 - av);
    [u0, u1, v0, v1] = [au - eu, au + eu, av - ev, av + ev];
  }
  // the box round them, MARGIN more on each side, and never less than LEAST across (a single place is never a zoom on
  // an empty spot)
  const um = (u0 + u1) / 2, vm = (v0 + v1) / 2;
  const hu = Math.max(LEAST, (u1 - u0) / 2 + MARGIN), hv = Math.max(LEAST * 0.6, (v1 - v0) / 2 + MARGIN);
  const aspect = pic.aspect > 0 ? pic.aspect : 16 / 9;
  const xmul = Math.max(aspect / 1.5, 1) * Math.tan((fov * Math.PI) / 360);
  const ymul = xmul / aspect;
  const free = Math.max(0.3, Math.min(1, pic.free));
  const p = (pitch * Math.PI) / 180;
  const cos = Math.cos(p), sin = Math.sin(p);
  // the free part's edges in the picture's half heights (up is +1), EDGE inside them
  const yt = 1 - 2 * Math.max(0, Math.min(0.45, pic.top ?? TOP)) - EDGE;
  const yb = -1 + 2 * (1 - Math.max(0.55, Math.min(1, pic.bottom ?? 1))) + EDGE;
  const xt = free * (1 - EDGE);
  // where a floor point v ahead of the look point (and u right of it) is drawn with the eye L away: the depth is
  // v cos + L, the height in the picture v sin over it, the side u over it (behind the eye: past every edge)
  const sy = (v: number, L: number) => (v * cos + L > 1e-3 ? (v * sin) / ((v * cos + L) * ymul) : -Infinity);
  const sx = (u: number, v: number, L: number) => (v * cos + L > 1e-3 ? u / ((v * cos + L) * xmul) : Math.sign(u) * Infinity);
  const solve = (f: (x: number) => number, lo: number, hi: number) => {
    // f falls as x grows; the x where it is 0
    for (let k = 0; k < 48; k++) {
      const m = (lo + hi) / 2;
      if (f(m) > 0) lo = m;
      else hi = m;
    }
    return (lo + hi) / 2;
  };
  const place = (L: number) => {
    // the look point's distance ahead (tv) that puts the box's near and far edges round the free part's middle, then
    // its distance right (tu) that puts its widest left and right the same way out
    const ym = (yt + yb) / 2;
    const [c0, c1] = about && core > 0 ? [av - core, av + core] : [vm - hv, vm + hv];
    const tv = solve((t) => (Math.max(sy(c1 - t, L), -1e9) + Math.max(sy(c0 - t, L), -1e9)) / 2 - ym, vm - hv - 2 * L, vm + hv + 2 * L);
    const near = vm - hv - tv, far = vm + hv - tv;
    const widest = (t: number) => [sx(um + hu - t, near, L), sx(um + hu - t, far, L), sx(um - hu - t, near, L), sx(um - hu - t, far, L)];
    const tu = solve((t) => Math.max(...widest(t)) + Math.min(...widest(t)), um - hu - L, um + hu + L);
    const w = widest(tu);
    const fits = sy(far, L) <= yt && sy(near, L) >= yb && Math.max(...w) <= xt && Math.min(...w) >= -xt;
    return { tu, tv, fits };
  };
  // the nearest eye that holds it all (the farthest: 260 units, the box then about in the middle)
  let lo = 22, hi = 260;
  if (place(lo).fits) hi = lo;
  else for (let k = 0; k < 40; k++) {
    const m = (lo + hi) / 2;
    if (place(m).fits) hi = m;
    else lo = m;
  }
  const L = hi;
  const { tu, tv } = place(L);
  const center: P = [right[0] * tu + d[0] * tv, right[1] * tu + d[1] * tv];
  const r1 = (v: number) => Math.round(v * 10) / 10;
  return {
    eye: [r1(center[0] - d[0] * L * cos), r1(center[1] - d[1] * L * cos), r1(L * sin)],
    target: [r1(center[0]), r1(center[1]), 0],
    center
  };
}

// the way a beat's shot looks: across the run of the one it is done to (a kill, a cut: its turn into the wall reads
// from the side), else of the one who does it; the eye on the side of the arena's middle (inside the rim)
// the base a tronstats cut goes into: the nearest zone, the cut within 1.6 of its radii; null for a wall cut
export function cutBase(b: Beat, r: BeatRound): ZoneFact | null {
  if (b.what !== "cut") return null;
  let best: ZoneFact | null = null;
  for (const z of r.zones) if (!best || Math.hypot(z.x - b.x, z.y - b.y) < Math.hypot(best.x - b.x, best.y - b.y)) best = z;
  return best && Math.hypot(best.x - b.x, best.y - b.y) <= best.radius * 1.6 ? best : null;
}

export function lookOf(g: Beat[], r: BeatRound, center: P): P {
  // a cut into a ring: from behind the cutter, looking at the base's middle
  for (const b of g) {
    const z = cutBase(b, r);
    if (!z) continue;
    const who = r.id(b.who);
    const at = who !== null ? posOn(r.paths.get(who) ?? [], b.t - 0.5) : null;
    const from: P = at ?? [b.x, b.y];
    const d: P = [z.x - from[0], z.y - from[1]];
    if (Math.hypot(d[0], d[1]) > 1) return d;
  }
  const b = g[0];
  const who = r.id(b.target) ?? r.id(b.who);
  const h = who !== null ? headingAt(r.paths.get(who), b.t - 0.5) : null;
  const out: P = r.middle ? [center[0] - r.middle[0], center[1] - r.middle[1]] : [0, 1];
  if (!h) return Math.hypot(out[0], out[1]) > 1 ? out : [0, 1];
  const side: P = [-h[1], h[0]];
  return side[0] * out[0] + side[1] * out[1] >= 0 ? side : [-side[0], -side[1]];
}


// the places of a beat's players (who and target) on their way to it, from `since` to the beat, every half second while
// they live and are within `reach` of its place: a view that holds them shows them coming, not an empty place
export const REACH = 90;
export function approachPoints(b: Beat, r: BeatRound, since: number, reach = REACH): P[] {
  const out: P[] = [];
  for (const id of [r.id(b.who), r.id(b.target)]) {
    if (id === null) continue;
    const path = r.paths.get(id);
    if (!path) continue;
    const deaths = r.deaths.get(id) ?? [];
    if (deaths.some((d) => d < since - 0.05)) continue;
    const end = Math.min(b.t, deaths.find((d) => d >= since - 0.05) ?? Infinity);
    // a segment is 2 minutes at most: no more half seconds than that
    for (let t = Math.max(since, end - 120); t <= end + 1e-6; t += 0.5) {
      const p = posOn(path, t);
      if (p && Math.hypot(p[0] - b.x, p[1] - b.y) <= reach) out.push(p);
    }
  }
  return out;
}

// the kinds that are about a base (contract amendments 11, 18): the base and the players in it stay in the picture for
// the whole segment, and a death near it is seen in that picture
export const BASE_KINDS: ReadonlySet<string> = new Set(["hole", "gank", "defense_hold", "sweep_save"]);
const BASE_KEEP = 50; // units past a base's ring: a beat this near is at the base

// the base of a segment about one: the zone nearest the beats' middle, within ZONE_NEAR of it
export function baseOf(beats: Beat[], r: BeatRound): ZoneFact | null {
  if (!beats.length) return null;
  const mx = beats.reduce((s, b) => s + b.x, 0) / beats.length, my = beats.reduce((s, b) => s + b.y, 0) / beats.length;
  let best: ZoneFact | null = null;
  for (const z of r.zones) if (!best || Math.hypot(z.x - mx, z.y - my) < Math.hypot(best.x - mx, best.y - my)) best = z;
  return best && Math.hypot(best.x - mx, best.y - my) < ZONE_NEAR ? best : null;
}

export const atBase = (b: Beat, z: ZoneFact) => Math.hypot(b.x - z.x, b.y - z.y) <= z.radius + BASE_KEEP;

// what a view of a base holds: its ring, and every living cycle in it (or at its edge) over [from, to], every half second
export function basePoints(z: ZoneFact, r: BeatRound, from: number, to: number): P[] {
  const out: P[] = [[z.x - z.radius, z.y], [z.x + z.radius, z.y], [z.x, z.y - z.radius], [z.x, z.y + z.radius]];
  for (const [id, path] of r.paths) {
    const deaths = r.deaths.get(id) ?? [];
    if (deaths.some((d) => d < from - 0.05)) continue;
    const end = Math.min(to, deaths.find((d) => d >= from - 0.05) ?? Infinity);
    for (let t = from; t <= end + 1e-6; t += 0.5) {
      const p = posOn(path, t);
      if (p && Math.hypot(p[0] - z.x, p[1] - z.y) <= z.radius * 1.2) out.push(p);
    }
  }
  return out;
}
