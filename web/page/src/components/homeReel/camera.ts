// The home menu's list of segments: the camera for a moment of a segment, and where the picture's middle
// goes. The segment's moment first: the player's kills (a close orbit round the crash), else a base that falls in the
// window (a close orbit round the base). Around it the segment's player (`focus`): the game's own camera behind its
// cycle while it lives; only a base about to fall keeps the director's view of the base. Without a player (or after its
// crash), the replay viewer's auto director (its plan of the whole round, director.ts). The page's menu covers the
// left of the picture: the 3D view's middle moves to the middle of the part right of it (lensShift).
import { GLIDE, shotAt, type Shot, type ShotSpec } from "../tournaments/history/replay/director";
import type { ReplayEvent, ZoneFact } from "../tournaments/history/replay/model";

export type ReelCam =
  | { kind: "view"; key: string; spec: ShotSpec; blend: number }
  | { kind: "follow"; key: string; player: number };

export function reelShot(plan: Shot[], t: number, focus: number | null, alive: ReadonlySet<number>, moments: Moment[] = []): ReelCam | null {
  const shot = shotAt(plan, t);
  const baseFalls = !!shot && shot.why === "base";
  // the segment's moment (the player's kill, a base that falls): held on screen, not left ahead of the chase camera
  const m = moments.find((x) => t >= x.from && t < x.to) ?? null;
  if (m) return { kind: "view", key: "m" + m.from, spec: m.spec, blend: MOMENT_GLIDE };
  if (focus !== null && alive.has(focus) && !baseFalls) return { kind: "follow", key: "p" + focus, player: focus };
  if (!shot) return null;
  if (shot.spec.mode === "chase") {
    if (shot.player !== null && alive.has(shot.player)) return { kind: "follow", key: "p" + shot.player, player: shot.player };
    return null; // the cycle crashed: the camera stays on it until the next shot
  }
  return { kind: "view", key: shot.subject + ":" + shot.from + ":" + JSON.stringify(shot.spec), spec: shot.spec, blend: shot.glide ? shot.blend ?? GLIDE : 0 };
}

export interface Moment {
  from: number;
  to: number;
  players: number[];
  spec: ShotSpec;
}

const MOMENT_BEFORE = 2.5; // seconds of a moment's shot before it
const MOMENT_AFTER = 1.8;
const MOMENT_NEAR = 50; // kills this near each other (units, and MOMENT_JOIN s) are one moment
const MOMENT_JOIN = 3;
const MOMENT_GLIDE = 1.2;
const KILL_RADIUS = 28; // the orbit round a kill: close enough that both cycles and the crash read
// the moments' field of view: the game's wide one made a close orbit look far (round 3: s15's eye was 23 units off)
const MOMENT_FOV = 68;

// a base that falls, close: the zone fills most of the free part of the picture
function baseOrbit(z: Pick<ZoneFact, "x" | "y" | "radius">): ShotSpec {
  const r = Math.round(Math.max(KILL_RADIUS, z.radius * 1.7) * 10) / 10;
  return { mode: "orbit", x: z.x, y: z.y, radius: r, height: Math.round(r * 6) / 10, speed: 4, fov: MOMENT_FOV };
}

// where the cycle was heading at t (its last recorded state), a unit vector; null without a path
export function headingAt(path: number[] | undefined, t: number): [number, number] | null {
  if (!path || path.length < 6) return null;
  let k = 0;
  for (let i = 0; i + 5 < path.length && path[i] <= t; i += 6) k = i;
  const n = Math.hypot(path[k + 3], path[k + 4]);
  return n > 0 ? [path[k + 3] / n, path[k + 4] / n] : null;
}

// the segment's moments as shots that hold them on screen: the player's kills (an orbit round the crash, the player and
// the one it killed in it; kills near each other in place and time are one), else a base that falls in the window (the
// viewer's orbit round the base). From MOMENT_BEFORE before the moment to MOMENT_AFTER after it
export function momentsOf(events: ReplayEvent[], zones: ZoneFact[], focus: number | null, from: number, to: number): Moment[] {
  const out: (Moment & { xs: number[]; ys: number[] })[] = [];
  const r1 = (v: number) => Math.round(v * 10) / 10;
  if (focus !== null) {
    const hero = focus;
    const kills = events.filter((e) => e.kind === "kill" && e.actor?.id === hero && typeof e.target?.id === "number" && e.x !== null && e.y !== null && e.t >= from && e.t <= to + 0.5);
    for (const k of kills) {
      const last = out[out.length - 1];
      const mx = last ? last.xs.reduce((a, v) => a + v, 0) / last.xs.length : 0;
      const my = last ? last.ys.reduce((a, v) => a + v, 0) / last.ys.length : 0;
      if (last && k.t - MOMENT_BEFORE <= last.to + MOMENT_JOIN - MOMENT_AFTER && Math.hypot(k.x! - mx, k.y! - my) < MOMENT_NEAR) {
        last.to = k.t + MOMENT_AFTER;
        last.xs.push(k.x!);
        last.ys.push(k.y!);
        if (!last.players.includes(k.target!.id as number)) last.players.push(k.target!.id as number);
        continue;
      }
      out.push({ from: Math.max(from, k.t - MOMENT_BEFORE), to: k.t + MOMENT_AFTER, players: [hero, k.target!.id as number], spec: { mode: "orbit" }, xs: [k.x!], ys: [k.y!] });
    }
  }
  for (const m of out) {
    const x = m.xs.reduce((a, v) => a + v, 0) / m.xs.length;
    const y = m.ys.reduce((a, v) => a + v, 0) / m.ys.length;
    m.spec = { mode: "orbit", x: r1(x), y: r1(y), radius: KILL_RADIUS, height: r1(KILL_RADIUS * 0.55), speed: 8, fov: MOMENT_FOV };
  }
  const moments: Moment[] = out.map(({ from, to, players, spec }) => ({ from, to, players, spec }));
  if (moments.length) return moments;
  // no kill of the player's: a base that falls in the window
  for (const z of zones)
    if (z.fell !== null && z.fell >= from && z.fell <= to + 0.5)
      moments.push({ from: Math.max(from, z.fell - 4), to: z.fell + MOMENT_AFTER, players: [], spec: baseOrbit(z) });
  return moments;
}

// the record's player that `focus` names: the plain in-game name, compared with the record's colour codes removed
// (and as the page compares names: case and spacing aside)
export function focusPlayer(players: readonly { id: number; name: string }[], focus: string | null, key: (name: string) => string): number | null {
  if (!focus) return null;
  const want = key(plain(focus));
  if (!want) return null;
  return players.find((p) => key(plain(p.name)) === want)?.id ?? null;
}

const plain = (name: string) => name.replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "").trim();

export interface Box {
  left: number;
  top: number;
  right: number;
  bottom: number;
}

// the free part of the picture right of a menu column at the left (the boxes of the wordmark and the lanes), in
// pixels: from the column's right edge to the right edge, or to a tall panel at the right (the event's winners) when
// what is left between them is still wide; null when the column takes most of the width (a phone held upright)
export function freeSpan(width: number, column: Box[], height = 0, panels: Box[] = []): [number, number] | null {
  if (width <= 0) return null;
  const right = Math.max(0, ...column.map((b) => b.right));
  if (right <= 0 || right > width * 0.6) return null;
  const tall = panels.filter((b) => b.left > width / 2 && height > 0 && b.bottom - b.top > height * 0.3);
  const end = Math.min(width, ...tall.map((b) => b.left));
  return [right, end - right >= width * 0.2 ? end : width];
}

// BROWSER_LENS_SHIFT: the point `at` of the way across the free part (its middle by default), in half widths; 0 (the
// middle) without one
export function lensShift(width: number, column: Box[], height = 0, panels: Box[] = [], at = 0.5): number {
  const span = freeSpan(width, column, height, panels);
  return span ? Math.round(((2 * (span[0] + at * (span[1] - span[0]))) / width - 1) * 1000) / 1000 : 0;
}

// REPLAY_NAME_AVOID: the boxes as shares of the picture ("x0,y0,x1,y1;..."), grown by `pad` pixels, empty ones left out
export function avoidValue(width: number, height: number, boxes: Box[], pad = 8): string {
  if (width <= 0 || height <= 0) return "";
  const share = (v: number, of: number) => Math.round(Math.max(0, Math.min(1, v / of)) * 1000) / 1000;
  return boxes
    .filter((b) => b.right > b.left && b.bottom > b.top)
    .map((b) => [share(b.left - pad, width), share(b.top - pad, height), share(b.right + pad, width), share(b.bottom + pad, height)].join(","))
    .join(";");
}
