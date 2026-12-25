// Numbers and words written on the arena's floor by cycles, and the camera that shows them.
import type { DrawnCycle, Pt } from "./drawn";
import { clamp, projector, type Cam, type V3 } from "./math";

export type Tone = "ink" | "rest" | "cyan" | "gold" | "violet" | "green" | "red";

export const CYCLE: Record<Tone, [number, number, number]> = { ink: [14, 14, 15], rest: [6, 7, 9], cyan: [2, 12, 15], gold: [15, 11, 2], violet: [11, 5, 15], red: [15, 4, 3], green: [4, 14, 6] };

// a line of paint on the floor: it comes up between two seconds
// page: in the still picture of the page to read too
export interface Stroke { way: Pt[]; wide: number; tone: Tone; from: number; to: number; page?: true }

export interface Box { x0: number; y0: number; x1: number; y1: number }

const TOP = 392; // the game's camera stays under 400

// the part of the picture that is free over the words (shares)
export const areaOf = (w: number, h: number) => (w / h < 0.8 ? { l: 0.06, r: 0.94, t: 0.13, b: 0.6 } : { l: 0.07, r: 0.93, t: 0.11, b: 0.7 });

// the stadium round the floor (art/stadium/build_stadium.py: LOWER, UPPER, ROOF, two floor units a bowl unit): is a place
// inside its stands or its roof
export function inStand(x: number, y: number, z: number): boolean {
  const d = Math.max(-x, x - 500, -y, y - 500);
  if (d < 14) return false;
  if (d <= 70) return z < 8 + (d - 14) * 0.62;
  if (d <= 78) return z < 50;
  if (d <= 146) return z < 52 + (d - 78) * 0.88 || (z > 124 && z < 142);
  return z < 142;
}

// every corner of the box is seen past the stands
export const clearView = (c: Cam, box: Box): boolean => [[box.x0, box.y0], [box.x1, box.y0], [box.x0, box.y1], [box.x1, box.y1]].every(([x, y]) => {
  for (let k = 0; k <= 60; k++) { const f = k / 60; if (inStand(c.eye[0] + (x! - c.eye[0]) * f, c.eye[1] + (y! - c.eye[1]) * f, c.eye[2] * (1 - f))) return false; }
  return true;
});

// the view that holds the box and sees it past the stands: steeper than asked where it must be
export function fitCam(box: Box, w: number, h: number, pitch: number, turn = 0, area = areaOf(w, h)): Cam {
  let cam = fitAt(box, w, h, pitch, turn, area);
  for (let p = pitch + 3; p <= 78 && !clearView(cam, box); p += 3) cam = fitAt(box, w, h, p, turn, area);
  return cam;
}

// pitch: degrees down. turn: degrees the view is turned from "up the field"
function fitAt(box: Box, w: number, h: number, pitch: number, turn: number, area: { l: number; r: number; t: number; b: number }): Cam {
  const a = (pitch * Math.PI) / 180, q = (turn * Math.PI) / 180;
  const look: V3 = [Math.sin(q), Math.cos(q), 0];
  const corners: Pt[] = [[box.x0, box.y0], [box.x1, box.y0], [box.x0, box.y1], [box.x1, box.y1]];
  const camOf = (x: number, y: number, d: number, fov: number): Cam => ({ target: [x, y, 0], eye: [x - look[0] * d * Math.cos(a), y - look[1] * d * Math.cos(a), Math.max(2, d * Math.sin(a))], fov });
  // the box in the picture, in shares; null: a part is behind the eye
  const seen = (c: Cam) => {
    const to = projector(c, w, h), p = corners.map((k) => to(k[0], k[1], 0));
    if (p.some((v) => !v)) return null;
    const xs = p.map((v) => v![0] / w), ys = p.map((v) => v![1] / h);
    return { x0: Math.min(...xs), x1: Math.max(...xs), y0: Math.min(...ys), y1: Math.max(...ys) };
  };
  const cx = (area.l + area.r) / 2, cy = (area.t + area.b) / 2;
  // the view at a distance with the box in the area's middle
  const placed = (d: number, fov: number): { cam: Cam; fits: boolean } => {
    let x = (box.x0 + box.x1) / 2, y = (box.y0 + box.y1) / 2;
    for (let k = 0; k < 8; k++) {
      const s = seen(camOf(x, y, d, fov)), sx = seen(camOf(x + 1, y, d, fov)), sy = seen(camOf(x, y + 1, d, fov));
      if (!s || !sx || !sy) return { cam: camOf(x, y, d, fov), fits: false };
      const ex = (s.x0 + s.x1) / 2 - cx, ey = (s.y0 + s.y1) / 2 - cy;
      const m = [(sx.x0 + sx.x1 - s.x0 - s.x1) / 2, (sy.x0 + sy.x1 - s.x0 - s.x1) / 2, (sx.y0 + sx.y1 - s.y0 - s.y1) / 2, (sy.y0 + sy.y1 - s.y0 - s.y1) / 2];
      const det = m[0]! * m[3]! - m[1]! * m[2]!;
      if (Math.abs(det) < 1e-12) break;
      x -= clamp((ex * m[3]! - ey * m[1]!) / det, -200, 200); y -= clamp((ey * m[0]! - ex * m[2]!) / det, -200, 200);
    }
    const cam = camOf(x, y, d, fov), s = seen(cam);
    return { cam, fits: !!s && s.x1 - s.x0 <= area.r - area.l && s.y1 - s.y0 <= area.b - area.t };
  };
  const most = TOP / Math.sin(a);
  for (let fov = w / h < 0.8 ? 46 : 58; fov <= 104; fov += 4) {
    if (!placed(most, fov).fits) continue;
    let lo = 20, hi = most;
    for (let k = 0; k < 18; k++) { const m = (lo + hi) / 2; if (placed(m, fov).fits) hi = m; else lo = m; }
    return placed(hi, fov).cam;
  }
  return placed(most, 104).cam;
}

const GLYPH: Record<string, Pt[][]> = {
  "0": [[[0, 1], [0, 0], [1, 0], [1, 1], [0, 1]]],
  "1": [[[0.5, 0], [0.5, 1]]],
  "2": [[[0, 1], [1, 1], [1, 0.5], [0, 0.5], [0, 0], [1, 0]]],
  "3": [[[0, 1], [1, 1], [1, 0], [0, 0]], [[0.2, 0.5], [1, 0.5]]],
  "4": [[[0, 1], [0, 0.42], [1, 0.42]], [[1, 1], [1, 0]]],
  "5": [[[1, 1], [0, 1], [0, 0.5], [1, 0.5], [1, 0], [0, 0]]],
  "6": [[[1, 1], [0, 1], [0, 0], [1, 0], [1, 0.5], [0, 0.5]]],
  "7": [[[0, 1], [1, 1], [1, 0]]],
  "8": [[[0, 0.5], [1, 0.5], [1, 0], [0, 0], [0, 1], [1, 1], [1, 0.5]]],
  "9": [[[1, 0.5], [0, 0.5], [0, 1], [1, 1], [1, 0], [0, 0]]],
  ",": [[[0.5, 0.1], [0.5, -0.16]]],
  ".": [[[0.4, 0], [0.6, 0]]],
  " ": []
};

const NARROW: Record<string, number> = { "1": 0.5, ",": 0.32, ".": 0.32, " ": 0.5 };

// a way moved to its left by o (its corners mitred; a closed way stays closed)
export function beside(way: Pt[], o: number): Pt[] {
  const n = way.slice(1).map((q, i): Pt => { const p = way[i]!, l = Math.hypot(q[0] - p[0], q[1] - p[1]) || 1; return [-(q[1] - p[1]) / l, (q[0] - p[0]) / l]; });
  const closed = way.length > 3 && way[0]![0] === way[way.length - 1]![0] && way[0]![1] === way[way.length - 1]![1];
  return way.map((p, i) => {
    const a = i > 0 ? n[i - 1]! : closed ? n[n.length - 1]! : null, b = i < n.length ? n[i]! : closed ? n[0]! : null;
    const same = a && b && a[0] === b[0] && a[1] === b[1];
    const d: Pt = same || !a || !b ? (a ?? b ?? [0, 0]) : [a[0] + b[0], a[1] + b[1]];
    return [p[0] + d[0] * o, p[1] + d[1] * o];
  });
}

// a number 0..1 that looks random and is the same every time
const chance = (n: number): number => { const x = Math.sin(n * 127.1 + 11.7) * 43758.5453; return x - Math.floor(x); };

// a way cut in two at a share of its length
function split(way: Pt[], share: number): [Pt[], Pt[]] {
  const lens = way.slice(1).map((q, i) => Math.hypot(q[0] - way[i]![0], q[1] - way[i]![1]));
  let left = lens.reduce((n, v) => n + v, 0) * share, i = 0;
  while (i < lens.length - 1 && left > lens[i]!) { left -= lens[i]!; i++; }
  const a = way[i]!, b = way[i + 1]!, f = lens[i] ? left / lens[i]! : 0, m: Pt = [a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f];
  return [[...way.slice(0, i + 1), m], [m, ...way.slice(i + 1)]];
}

const lengthOf = (way: Pt[]): number => way.slice(1).reduce((n, q, j) => n + Math.hypot(q[0] - way[j]![0], q[1] - way[j]![1]), 0);

// the cycles that write a text: high: its height on the floor, at: the middle of its foot. Every sign is done `secs`
// after it starts, the signs start one after another
export function writing(text: string, at: Pt, high: number, start: number, secs: number, tone: Tone = "ink", lanes = 5, gap = high * 0.036): { cycles: DrawnCycle[]; strokes: Stroke[]; box: Box; end: number } {
  const wide = high * 0.56, space = high * 0.36;
  const widths = [...text].map((c) => wide * (NARROW[c] ?? 1));
  const all = widths.reduce((n, v) => n + v, 0) + space * (widths.length - 1);
  let x = at[0] - all / 2;
  const cycles: DrawnCycle[] = [], strokes: Stroke[] = [];
  let end = start;
  [...text].forEach((c, i) => {
    const w = widths[i]!, t0 = start + i * 0.12;
    for (const stroke of GLYPH[c] ?? []) {
      const way = stroke.map(([a, b]): Pt => [x + a * w, at[1] + b * high]);
      // (the sign fills up behind its cycles, so it reads as one solid sign)
      strokes.push({ way, wide: gap * lanes, tone, from: t0 + secs * 0.45, to: t0 + secs * 1.05 });
      for (let k = 0; k < lanes; k++) {
        const mine = beside(way, (k - (lanes - 1) / 2) * gap), id = cycles.length;
        const drive = (part: Pt[], n: number): void => {
          const len = lengthOf(part);
          if (len < 0.5) return;
          // each its own seconds, all done by the sign's end
          const late = secs * 0.35 * chance(n), run = (secs - late) * (0.6 + 0.4 * chance(n + 0.5));
          cycles.push({ name: "w" + cycles.length, color: CYCLE[tone], start: t0 + late, way: part, speed: Math.max(4, len / run) });
        };
        if (lengthOf(mine) < high * 0.4) { drive(k % 2 ? mine.slice().reverse() : mine, id); continue; }
        // two cycles a lane: apart from one place in it, or from its ends toward each other
        const [a, b] = split(mine, 0.25 + 0.5 * chance(id + 0.25));
        if (k % 2) { drive(a.slice().reverse(), id); drive(b, id + 77); } else { drive(a, id); drive(b.slice().reverse(), id + 77); }
      }
    }
    end = t0 + secs;
    x += w + space;
  });
  return { cycles, strokes, box: { x0: at[0] - all / 2, x1: at[0] + all / 2, y0: at[1], y1: at[1] + high }, end };
}
