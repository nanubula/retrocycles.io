// The year review's geometry: vectors, the camera, its path, and the game's projection as the page
// uses it to lay its own layers on the arena floor. Pure: no DOM, no client.

export type V3 = [number, number, number];
export interface Cam { eye: V3; target: V3; fov: number }
export interface Key extends Cam { p: number }

export const clamp = (v: number, a = 0, b = 1) => Math.min(b, Math.max(a, v));
export const mix = (a: number, b: number, t: number) => a + (b - a) * t;
export const ease = (t: number) => { t = clamp(t); return t * t * (3 - 2 * t); };
export const ramp = (p: number, a: number, b: number) => ease((p - a) / (b - a));
export const add = (a: V3, b: V3): V3 => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
export const sub = (a: V3, b: V3): V3 => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const mul = (a: V3, k: number): V3 => [a[0] * k, a[1] * k, a[2] * k];
export const dot = (a: V3, b: V3) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const cross = (a: V3, b: V3): V3 => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
export const norm = (a: V3): V3 => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };
export const up = (h: number): V3 => [0, 0, h];

// The game's camera does not go above 400 (eCamera.cpp: higher, it jumps to 300); a path keeps under it
export const CEILING = 398;

// a path through the keys: Catmull-Rom for the eye and the point looked at, so the camera does not stop at each key
export function path(keys: Key[]): (p: number) => Cam {
  const cr = (a: number, b: number, c: number, d: number, t: number) =>
    0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t);
  const cr3 = (a: V3, b: V3, c: V3, d: V3, t: number): V3 => [cr(a[0], b[0], c[0], d[0], t), cr(a[1], b[1], c[1], d[1], t), cr(a[2], b[2], c[2], d[2], t)];
  return (p) => {
    if (keys.length === 1) { const k = keys[0]!; return { eye: [k.eye[0], k.eye[1], Math.min(k.eye[2], CEILING)], target: k.target, fov: k.fov }; }
    p = clamp(p, keys[0]!.p, keys[keys.length - 1]!.p);
    let i = 0;
    while (i < keys.length - 2 && p > keys[i + 1]!.p) i++;
    const k0 = keys[Math.max(0, i - 1)]!, k1 = keys[i]!, k2 = keys[i + 1]!, k3 = keys[Math.min(keys.length - 1, i + 2)]!;
    const t = (p - k1.p) / (k2.p - k1.p || 1);
    const eye = cr3(k0.eye, k1.eye, k2.eye, k3.eye, t);
    // the curve may swing over its keys: never above the ceiling
    eye[2] = Math.min(eye[2], CEILING);
    return { eye, target: cr3(k0.target, k1.target, k2.target, k3.target, t), fov: mix(k1.fov, k2.fov, ease(t)) };
  };
}

// the camera's frame and lens as the game sets them (src/render/rViewport.cpp Perspective; the camera's up is the
// world's z). fov is the horizontal angle up to an aspect of 1.5, wider screens keep the vertical one
export function frame(cam: Cam, w: number, h: number) {
  const f = norm(sub(cam.target, cam.eye));
  const r = norm(cross(f, [0, 0, 1]));
  const u = cross(r, f);
  const aspect = w / h;
  const xmul = Math.max(aspect / 1.5, 1) * Math.tan((Math.PI / 360) * cam.fov);
  return { f, r, u, xmul, ymul: xmul / aspect };
}

// a world point to the screen's px, null behind (or nearly at) the eye
export function projector(cam: Cam, w: number, h: number) {
  const { f, r, u, xmul, ymul } = frame(cam, w, h);
  return (x: number, y: number, z = 0): [number, number] | null => {
    const d: V3 = [x - cam.eye[0], y - cam.eye[1], z - cam.eye[2]];
    const depth = dot(d, f);
    if (depth < 0.5) return null;
    return [(dot(d, r) / (depth * xmul) * 0.5 + 0.5) * w, (0.5 - dot(d, u) / (depth * ymul) * 0.5) * h];
  };
}

// A plane of floor paint: a page element whose own px are world units / PX, its x running along ex
// and its y along ey from the corner o. One matrix3d puts it where the game draws the floor
export const PX = 0.25;
export interface Plane { o: V3; ex: V3; ey: V3 }

// the plane for an element of w x h px centred on a world point
export function planeAt(centre: V3, ex: V3, ey: V3, w: number, h: number): Plane {
  return { o: sub(sub(centre, mul(ex, (w / 2) * PX)), mul(ey, (h / 2) * PX)), ex, ey };
}

// the plane's matrix3d (column-major, as CSS takes it) for an element at the screen's top left with
// transform-origin 0 0: its point (a, b) lands where projector() puts o + ex*a*PX + ey*b*PX. The z row only keeps
// the matrix invertible
export function floorMatrixValues(cam: Cam, w: number, h: number, pl: Plane): number[] {
  const { f, r, u, xmul, ymul } = frame(cam, w, h);
  const kx = (0.5 * w) / xmul, ky = (0.5 * h) / ymul;
  const L = (v: V3): V3 => { const d = dot(v, f); return [kx * dot(v, r) + 0.5 * w * d, -ky * dot(v, u) + 0.5 * h * d, d]; };
  // the plane's third axis (what stands on it) is as long as its x: a finer plane's walls keep their shape
  const c = L(mul(norm(cross(pl.ex, pl.ey)), -PX * Math.hypot(pl.ex[0], pl.ex[1], pl.ex[2])));
  const a = L(mul(pl.ex, PX)), b = L(mul(pl.ey, PX)), t = L(sub(pl.o, cam.eye));
  return [a[0], a[1], 0, a[2], b[0], b[1], 0, b[2], c[0], c[1], 1, c[2], t[0], t[1], 0, t[2]];
}

export function floorMatrix(cam: Cam, w: number, h: number, pl: Plane): string {
  return "matrix3d(" + floorMatrixValues(cam, w, h, pl).map((v) => v.toFixed(5)).join(",") + ")";
}

// where a matrix3d sends an element's point (a, b): the check that the CSS layer and the projection agree
export function applyMatrix(m: number[], a: number, b: number): [number, number] {
  const x = m[0]! * a + m[4]! * b + m[12]!, y = m[1]! * a + m[5]! * b + m[13]!, wv = m[3]! * a + m[7]! * b + m[15]!;
  return [x / wv, y / wv];
}
