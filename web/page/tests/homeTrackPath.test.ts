// The home reel's moving cameras as one path the engine follows itself (track.ts trackPath, API.md replayView "pose"
// with "path"): the desktop client drew a pose sent each frame late, and the followed cycle stuttered.
import { test } from "node:test";
import assert from "node:assert/strict";
import { PATH_MOST, PATH_STEP, trackPath, trackSpec, type Pose, type Track } from "../src/components/homeReel/track.ts";

// the engine's reading of a path (gReplay.cpp PosePathAt): between the two samples round t, held at the ends
function along(path: number[], t: number): number[] {
  const [start, step] = path;
  const n = (path.length - 2) / 6;
  const k = Math.max(0, Math.min(n - 1, (t - start) / step));
  const i = Math.min(Math.floor(k), n - 1), j = Math.min(i + 1, n - 1), u = k - i;
  return Array.from({ length: 6 }, (_, c) => path[2 + i * 6 + c] + (path[2 + j * 6 + c] - path[2 + i * 6 + c]) * u);
}

function shown(track: Track, t: number): number[] {
  const s = trackSpec(track, t);
  assert.equal(s.mode, "pose");
  const p = s as { eye: number[]; target: number[] };
  return [...p.eye, ...p.target];
}

const pose = (x: number, yaw: number): Pose => ({ c: [x, 50], yaw, pitch: 0.4, d: 30 });

test("a chase becomes one path at its own step that the engine reads as the track", () => {
  const poses = Array.from({ length: 301 }, (_, i) => pose(100 + i * 0.6, i * 0.004));
  const track: Track = { a: poses[0], b: null, move: null, from: 10, to: 19, kind: "chase", wide: false, chase: { start: 9.5, step: 1 / 30, poses } };
  const p = trackPath(track, 10, 10, 19)!;
  const spec = p.spec as { mode: string; eye: number[]; target: number[]; path?: number[] };
  assert.equal(spec.mode, "pose");
  assert.ok(spec.path);
  assert.equal(p.until, Infinity);
  assert.equal(spec.path[0], 10);
  assert.ok(Math.abs(spec.path[1] - 1 / 30) < 1e-3);
  assert.deepEqual([...spec.eye, ...spec.target], spec.path.slice(2, 8));
  for (let t = 10; t <= 19; t += 0.137) {
    const want = shown(track, t), got = along(spec.path, t);
    for (let c = 0; c < 6; c++) assert.ok(Math.abs(want[c] - got[c]) < 0.02, `t ${t.toFixed(2)}: ${want[c]} vs ${got[c]}`);
  }
  // after the end: held at the last
  const end = shown(track, 19), late = along(spec.path, 25);
  for (let c = 0; c < 6; c++) assert.ok(Math.abs(end[c] - late[c]) < 0.01);
});

test("a push in is sampled every PATH_STEP seconds", () => {
  const a = pose(100, 0.3);
  const track: Track = { a, b: { ...a, d: 20 }, move: null, from: 4, to: 10, kind: "push", wide: false };
  const spec = trackPath(track, 4, 4, 10)!.spec as { path?: number[] };
  assert.ok(spec.path);
  assert.ok(Math.abs(spec.path[1] - PATH_STEP) < 1e-9);
  assert.equal((spec.path.length - 2) / 6, 61);
  for (let t = 4; t <= 10; t += 0.31) {
    const want = shown(track, t), got = along(spec.path, t);
    for (let c = 0; c < 6; c++) assert.ok(Math.abs(want[c] - got[c]) < 0.05);
  }
});

test("a still view is sent as a still pose, no path", () => {
  const track: Track = { a: pose(100, 0.3), b: null, move: null, from: 4, to: 10, kind: "still", wide: false };
  const spec = trackPath(track, 5, 4, 10)!.spec as { path?: number[] };
  assert.equal(spec.path, undefined);
});

test("a cut ends the path; after it the next view", () => {
  const track: Track = { a: pose(100, 0.3), b: pose(200, 1.2), move: null, from: 7, to: 10, kind: "cut", wide: false };
  const before = trackPath(track, 5, 4, 10)!;
  assert.equal(before.until, 7);
  // both views still: no path, the first view up to the cut
  const s1 = before.spec as { eye: number[]; path?: number[] };
  assert.equal(s1.path, undefined);
  assert.deepEqual(s1.eye.map(Math.round), shown(track, 5).slice(0, 3).map(Math.round));
  const after = trackPath(track, 7.2, 4, 10)!;
  assert.equal(after.until, Infinity);
  assert.deepEqual((after.spec as { eye: number[] }).eye.map(Math.round), shown(track, 8).slice(0, 3).map(Math.round));
});

test("the custom camera has no path; a very long one is capped", () => {
  const a = pose(100, 0.3);
  assert.equal(trackPath({ a, b: null, move: null, from: 0, to: 9, kind: "custom", wide: false, custom: { player: 1, parts: [{ from: 0, pose: null, blend: 0 }] } }, 1, 0, 9), null);
  const long: Track = { a, b: { ...a, d: 10 }, move: null, from: 0, to: 2000, kind: "push", wide: false };
  const spec = trackPath(long, 0, 0, 2000)!.spec as { path?: number[] };
  assert.equal((spec.path!.length - 2) / 6, PATH_MOST);
});
