// The home menu's camera from a segment's beats (src/components/homeReel/track.ts): still views,
// joined by slow moves under the caps (the eye, the aim, the zoom), never sped up to fit; else the wide view held. A
// follow segment with its player is a chase (or the custom camera) on its cycle.
import { test } from "node:test";
import assert from "node:assert/strict";
import { AIM_CAP, APPROACH, CHASE_TURN, ENTRY_NEARER, ENTRY_SHIFT_MOST, MOVE_CAP, MOVE_LEAST, ZOOM_CAP, comfortable, screenOf, blend, ease, eyeOf, joinTracks, legSeconds, moveOf, movePose, planTrack, poseAt, poseOf, trackSpec, type Move, type Pose, type Track } from "../src/components/homeReel/track.ts";
import { posAlong, type BeatRound } from "../src/components/homeReel/beats.ts";
import { parseHome, SCENE } from "../src/platform/homeModel.ts";

const round: BeatRound = {
  id: (n) => (n === "one" ? 1 : n === "two" ? 2 : null),
  paths: new Map([
    [1, [0, 0, 100, 1, 0, 20]],
    [2, [0, 100, 0, 0, 1, 20]]
  ]),
  deaths: new Map([[2, [5]]]),
  zones: [{ id: 9, x: 300, y: 300, radius: 20, side: "a", fell: 9 }],
  middle: [250, 250]
};
const pic = { free: 0.5, aspect: 16 / 9 };
const kb = (t: number, what: "kill" | "conquest" | "enter" | "death" | "hole" | "cut", x: number, y: number, who: string | null = "one", target: string | null = null) => ({ t, what, who, target, x, y });

// the fastest the camera goes over [a, b], sampled at 60 a second: eye units a second, aim degrees a second, zoom share a second
function speeds(pose: (t: number) => Pose, a: number, b: number) {
  let eye = 0, aim = 0, zoom = 0;
  let last: { e: number[]; dir: number[]; d: number } | null = null;
  const dt = 1 / 60;
  for (let t = a; t <= b; t += dt) {
    const p = pose(t);
    const { eye: e, target } = eyeOf(p);
    const v = [target[0] - e[0], target[1] - e[1], target[2] - e[2]];
    const n = Math.hypot(v[0], v[1], v[2]);
    const now = { e, dir: v.map((x) => x / n), d: n };
    if (last) {
      eye = Math.max(eye, Math.hypot(e[0] - last.e[0], e[1] - last.e[1], e[2] - last.e[2]) / dt);
      aim = Math.max(aim, (Math.acos(Math.min(1, now.dir[0] * last.dir[0] + now.dir[1] * last.dir[1] + now.dir[2] * last.dir[2])) * 180) / Math.PI / dt);
      zoom = Math.max(zoom, Math.abs(Math.log(n / last.d)) / dt);
    }
    last = now;
  }
  return { eye, aim, zoom };
}

const A: Pose = { c: [100, 100], yaw: 0, pitch: 0.75, d: 70 };
const B: Pose = { c: [130, 110], yaw: 0.3, pitch: 0.75, d: 65 };
const FAR: Pose = { c: [300, 320], yaw: 1.2, pitch: 0.75, d: 70 };
const WIDE: Pose = { c: [200, 210], yaw: 0, pitch: 0.75, d: 260 };

test("a pose is the eye and the look point, and back", () => {
  const p = poseOf([0, -30, 30], [0, 0, 0]);
  assert.ok(Math.abs(p.yaw - Math.PI / 2) < 1e-9 && Math.abs(p.pitch - Math.PI / 4) < 1e-9);
  const { eye } = eyeOf(p);
  assert.ok(Math.abs(eye[1] + 30) < 1e-9 && Math.abs(eye[2] - 30) < 1e-9);
});

test("the ease is at rest at both ends and goes the short way round", () => {
  assert.equal(ease(0), 0);
  assert.equal(ease(1), 1);
  assert.ok(ease(0.02) < 1e-4 && 1 - ease(0.98) < 1e-4);
  const m = blend({ ...A, yaw: 3 }, { ...A, yaw: -3 }, 0.5);
  assert.ok(Math.abs(Math.abs(m.yaw) - Math.PI) < 0.3);
});

test("a leg keeps under the caps: eye, aim and zoom", () => {
  for (const [a, b] of [[A, B], [A, WIDE], [WIDE, FAR]] as [Pose, Pose][]) {
    const s = legSeconds(a, b);
    const v = speeds((t) => blend(a, b, ease(t / s)), 0, s);
    assert.ok(v.eye <= MOVE_CAP * 1.03 && v.aim <= AIM_CAP * 1.03 && v.zoom <= Math.log(1 + ZOOM_CAP) * 1.03, JSON.stringify({ s, v }));
  }
});

test("near views: one glide of at least 2.5 s; far views: out to the wide view, held, and in", () => {
  const near = moveOf(A, B, WIDE);
  assert.equal(near.legs.length, 1);
  assert.ok(near.seconds >= MOVE_LEAST);
  const far = moveOf(A, FAR, WIDE);
  assert.equal(far.legs.length, 2);
  assert.ok(far.hold > 0);
  const mid = movePose(far, 0, far.legs[0].seconds + far.hold / 2);
  assert.deepEqual(mid, WIDE);
  const v = speeds((t) => movePose(far, 0, t), 0, far.seconds);
  assert.ok(v.eye <= MOVE_CAP * 1.03 && v.aim <= AIM_CAP * 1.03, JSON.stringify(v));
});

const still = (t: Track, at: number) => (trackSpec(t, at) as { eye: number[]; target: number[] });

test("static: one view and the slow push in", () => {
  const t = planTrack([kb(5, "kill", 240, 280, null, null), kb(9, "conquest", 300, 300)], "static", 3, 12, round, pic)!;
  assert.equal(t.kind, "push");
  assert.deepEqual(still(t, 3).target, still(t, 12).target);
  assert.ok(still(t, 12).eye[2] < still(t, 3).eye[2] && still(t, 12).eye[2] > still(t, 3).eye[2] * 0.85);
});

test("follow: one group is one still view; two groups a slow move with room, else the wide view all through", () => {
  const one = planTrack([kb(5, "kill", 100, 100, "one", "two"), kb(6, "kill", 110, 105)], "follow", 3, 12, round, pic)!;
  assert.equal(one.kind, "still");
  const room = planTrack([kb(4, "kill", 100, 100, "one", "two"), kb(16, "kill", 140, 100, null)], "follow", 3, 20, round, pic)!;
  assert.equal(room.kind, "move");
  // the move starts once the first view has stayed its 1.5 s, so the second view is there while its players come
  assert.ok(room.to <= 16 - 0.1 && Math.abs(room.from - 5.5) < 1e-9, JSON.stringify([room.from, room.to]));
  const v = speeds((t) => poseAt(room, t), 3, 20);
  assert.ok(v.eye <= MOVE_CAP * 1.03 && v.aim <= AIM_CAP * 1.03 && v.zoom <= Math.log(1 + ZOOM_CAP) * 1.03, JSON.stringify(v));
  const rushed = planTrack([kb(4, "kill", 100, 100, "one", "two"), kb(6, "kill", 240, 180, null)], "follow", 3, 10, round, pic)!;
  assert.equal(rushed.kind, "still");
  assert.ok(rushed.wide, "no room: the wide view, not a quick move");
  assert.equal(planTrack([], "follow", 0, 1, round, pic), null);
});

test("a new kind needs nothing: its beats and its view make the camera", () => {
  const t = planTrack([kb(5, "kill", 100, 100, "one", "two")], "follow", 3, 12, round, pic, "sweep_save");
  assert.ok(t && t.kind === "still");
  assert.equal((trackSpec(t!, 5) as { fov: number }).fov, 60);
});

test("two segments of one round: the camera moves on from the first's view when there is room, else null (the fade)", () => {
  const next = planTrack([kb(20, "kill", 130, 110, null)], "follow", 15, 25, round, pic, null, [1, 0], A.d)!;
  const joined = joinTracks(A, next, 10, 19.3, pic);
  assert.ok(joined && joined.join);
  const v = speeds((t) => {
    const s = trackSpec(joined!, t) as { eye: [number, number, number]; target: [number, number, number] };
    return poseOf(s.eye, s.target);
  }, 10, 22);
  assert.ok(v.eye <= MOVE_CAP * 1.05 && v.aim <= AIM_CAP * 1.05, JSON.stringify(v));
  const before = trackSpec(joined!, 9) as { eye: number[] }, startEye = eyeOf(A).eye;
  assert.ok(Math.hypot(before.eye[0] - startEye[0], before.eye[1] - startEye[1], before.eye[2] - startEye[2]) < 1e-6, "from the first view, with no step");
  assert.equal(joinTracks(A, next, 18.5, 19.3, pic), null, "no room: the fade");
  const far = planTrack([kb(20, "kill", 300, 300, null)], "follow", 15, 25, round, pic, null, [1, 0], A.d)!;
  assert.equal(joinTracks(A, far, 10, 19.3, pic), null, "far: the move would be too quick for the caps, so the fade");
});

test("a beat's alive count (amendment 17) is read; a bad one is a bad answer", () => {
  const ans = (beats: unknown[]) => ({
    background: { kind: "segments", id: "x", title: "T", endLine: "", link: "/x", until: 0, pack: "/p.rcgp", segments: [{ id: "s", round: "r", t0: 5, t1: 9, line: "", beats }] }
  });
  const beat = { t: 6, what: "kill", who: "a", target: "b", x: 1, y: 2 };
  const ok = parseHome(ans([{ ...beat, alive: [3, 2] }]));
  assert.deepEqual(ok.kind === "segments" && ok.segments[0].beats[0].alive, [3, 2]);
  assert.deepEqual(parseHome(ans([{ ...beat, alive: [3] }])), SCENE);
  assert.deepEqual(parseHome(ans([{ ...beat, alive: ["3", 2] }])), SCENE);
});

void ({} as Move);

test("two places farther apart than one wide view holds (the two bases): the last choice, a cut once the first has stayed", () => {
  const t = planTrack([kb(4, "kill", 200, 450, null), kb(10, "kill", 205, 70, null)], "follow", 3, 12, round, pic)!;
  assert.equal(t.kind, "cut");
  assert.ok(Math.abs(t.from - 5.5) < 1e-9);
  const before = trackSpec(t, 5.4) as { target: number[] }, after = trackSpec(t, 5.6) as { target: number[] };
  assert.ok(Math.abs(before.target[1] - after.target[1]) > 200);
});

// ---- round 11: no view of an empty place; a segment about a base keeps its base ----

// a point is in a view when it projects inside the free part of the picture (the lens shift moves the middle; the top
// bar is kept clear), as the engine draws a pose at BEAT_FOV
function inView(p: Pose, x: number, y: number, pic0: { free: number; aspect: number; top?: number; bottom?: number } = pic): boolean {
  const [xc, yc, depth] = project(p, x, y, pic0);
  return depth > 0 && Math.abs(xc) <= pic0.free * 1.001 && yc >= -1 + 2 * (1 - (pic0.bottom ?? 1)) - 0.001 && yc <= (pic0.top === undefined ? 0.8 : 1 - 2 * pic0.top + 0.001);
}
// where the engine draws a floor point: across the free part (its middle 0), up the picture (-1 bottom, 1 top), depth
function project(p: Pose, x: number, y: number, pic0: { free: number; aspect: number }): [number, number, number] {
  const { eye, target } = eyeOf(p);
  const f = [target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]];
  const n = Math.hypot(f[0], f[1], f[2]);
  const fw = f.map((v) => v / n);
  const rn = Math.hypot(fw[1], fw[0]);
  const r = [fw[1] / rn, -fw[0] / rn, 0];
  const u = [r[1] * fw[2] - r[2] * fw[1], r[2] * fw[0] - r[0] * fw[2], r[0] * fw[1] - r[1] * fw[0]];
  const v = [x - eye[0], y - eye[1], -eye[2]];
  const depth = v[0] * fw[0] + v[1] * fw[1] + v[2] * fw[2];
  const xmul = Math.max(pic0.aspect / 1.5, 1) * Math.tan(Math.PI / 6), ymul = xmul / pic0.aspect;
  return [(v[0] * r[0] + v[1] * r[1]) / (depth * xmul), (v[0] * u[0] + v[1] * u[1] + v[2] * u[2]) / (depth * ymul), depth];
}
const posAt = (path: number[], t: number): [number, number] => [path[1] + path[3] * path[5] * (t - path[0]), path[2] + path[4] * path[5] * (t - path[0])];

test("a view holds the beat's players on their way to it over the 3 s before it", () => {
  // "one" drives in along y = 100 at 15 units a second and does the beat at (100, 100) at 4.6 s; the window starts at 1
  const r: BeatRound = { ...round, paths: new Map([[1, [0, 31, 100, 1, 0, 15]]]), deaths: new Map() };
  const t = planTrack([kb(4.6, "kill", 100, 100, "one")], "follow", 1, 8, r, pic)!;
  for (let s = 4.6 - APPROACH; s <= 4.6; s += 0.25) assert.ok(inView(poseAt(t, s), ...posAt([0, 31, 100, 1, 0, 15], s)), "at " + s);
  // not the whole way there (the view is of the action): a longer window gives the same view
  const longer = planTrack([kb(4.6, "kill", 100, 100, "one")], "follow", 0, 8, r, pic)!;
  assert.deepEqual(poseAt(longer, 4.6), poseAt(t, 4.6));
});

test("the second view holds its players coming from when the first has stayed its time", () => {
  // the first beat at (100, 100); "two" drives toward the second beat at (150, 200), reached at 12 s
  const r: BeatRound = { ...round, paths: new Map([[1, [0, 90, 100, 1, 0, 2]], [2, [0, 150, 80, 0, 1, 10]]]), deaths: new Map() };
  const t = planTrack([kb(3, "kill", 100, 100, "one"), kb(12, "kill", 150, 200, "two")], "follow", 2, 14, r, pic)!;
  // the move (or the wide view, without room for one) from 4.5 s: the first view has stayed its 1.5 s
  for (let s = t.kind === "move" ? t.to : 4.5; s <= 12; s += 0.25) assert.ok(inView(poseAt(t, s), ...posAt([0, 150, 80, 0, 1, 10], s)), "at " + s);
});

test("a segment about a base: one view of the action at the base all through; a death near it is no view of its own", () => {
  // the base at (250, 50); a kill at its edge, a death near it 5 s later, a third cycle in the base
  const r: BeatRound = {
    id: (n) => ({ pike: 1, fofo: 2, rass: 3, olive: 4 } as Record<string, number>)[n ?? ""] ?? null,
    paths: new Map([
      [1, [0, 200, 95, 1, 0, 2]],
      [2, [0, 270, 140, 0, -1, 10]],
      [3, [0, 269, 120, 0, -1, 2]],
      [4, [0, 235, 40, 1, 0, 2]]
    ]),
    deaths: new Map([[2, [4.5]], [3, [9.4]]]),
    zones: [{ id: 1, x: 250, y: 50, radius: 30, side: "b", fell: null }],
    middle: [250, 250]
  };
  const beats = [kb(4.5, "kill", 265, 99, "pike", "fofo"), kb(9.4, "death", 270, 96, "rass")];
  for (const kind of ["defense_hold", "hole", "gank", "sweep_save"]) {
    const t = planTrack(beats, "follow", 1.5, 11.5, r, pic, kind)!;
    assert.equal(t.kind, "push", kind);
    for (let s = 1.5; s <= 11.5; s += 0.5) {
      const p = poseAt(t, s);
      for (const [x, y] of [[250, 50], [220, 50], [280, 50], [250, 20], [250, 80]]) assert.ok(inView(p, x, y), kind + ": the base at " + s);
      assert.ok(inView(p, ...posAt([0, 235, 40, 1, 0, 2], s)), kind + ": the cycle in the base at " + s);
      assert.ok(inView(p, 270, 96), kind + ": the death's place at " + s);
    }
  }
  // another kind: the death is a view of its own
  const other = planTrack(beats, "follow", 1.5, 11.5, r, pic, "cut")!;
  assert.notEqual(other.kind, "push");
});

test("a view at a base: the beats and the cycles near them in the free part, nearer than a view of the whole ring", () => {
  // a free part below a top bar (18 % of the height) and above a footer line (at 92 %)
  const pic2 = { free: 0.5, aspect: 16 / 9, top: 0.18, bottom: 0.92 };
  const r: BeatRound = {
    id: (n) => ({ pike: 1, fofo: 2, rass: 3, olive: 4 } as Record<string, number>)[n ?? ""] ?? null,
    paths: new Map([
      [1, [0, 240, 95, 1, 0, 2]],
      [2, [0, 268, 120, 0, -1, 5]],
      [3, [0, 269, 120, 0, -1, 2]],
      [4, [0, 255, 75, 1, 0, 1]]
    ]),
    deaths: new Map([[2, [4.5]], [3, [9.4]]]),
    zones: [{ id: 1, x: 250, y: 50, radius: 38, side: "b", fell: null }],
    middle: [250, 250]
  };
  const beats = [kb(4.5, "kill", 265, 99, "pike", "fofo"), kb(9.4, "death", 270, 96, "rass")];
  const t = planTrack(beats, "follow", 1.5, 11.5, r, pic2, "hole")!;
  assert.equal(t.kind, "push");
  for (let s = 1.5; s <= 11.5; s += 0.5) {
    const p = poseAt(t, s);
    for (const [x, y] of [[265, 99], [270, 96]]) assert.ok(inView(p, x, y, pic2), "the beat at " + s);
    assert.ok(inView(p, ...posAt([0, 255, 75, 1, 0, 1], s), pic2), "the cycle near the beats at " + s);
  }
  // the whole ring (its far side) is not what the view is fitted to
  assert.ok(!inView(poseAt(t, 11.5), 250, 12, pic2), "closer than the whole ring");
});

// ---- the follow cameras on the segment's player ----

// "one" drives along y = 100 and kills "two" (driving up x = 100) at (100, 100) at 5 s
const chaseRound: BeatRound = {
  ...round,
  paths: new Map([
    [1, [0, 0, 100, 1, 0, 20]],
    [2, [0, 100, 0, 0, 1, 20]]
  ]),
  deaths: new Map([[2, [5]]]),
  bounds: { x0: 0, y0: 0, x1: 500, y1: 500 }
};
// "one" zigzags: right, up, right, down, right, a turn every 1.5 s (side to side)
const zigzag = [0, 100, 200, 1, 0, 30, 1.5, 145, 200, 0, 1, 30, 3, 145, 245, 1, 0, 30, 4.5, 190, 245, 0, -1, 30, 6, 190, 200, 1, 0, 30, 7.5, 235, 200, 0, 1, 30];
const zigRound: BeatRound = { ...chaseRound, paths: new Map([[1, zigzag], [2, [0, 300, 150, 0, 1, 20]]]), deaths: new Map() };

test("a follow segment with its player: a chase on its cycle; a center attack: the custom camera; holes, ganks, no player: still views", () => {
  const beats = [kb(5, "kill", 100, 100, "one", "two")];
  assert.equal(planTrack(beats, "follow", 2, 12, chaseRound, pic, "cut", null, 0, 1)!.kind, "chase");
  const custom = planTrack(beats, "follow", 2, 12, chaseRound, pic, "center", null, 0, 1)!;
  assert.equal(custom.kind, "custom");
  assert.deepEqual(trackSpec(custom, 3), { mode: "game", player: 1, blend: 0 });
  for (const kind of ["hole", "gank"]) assert.ok(!["chase", "custom"].includes(planTrack(beats, "follow", 2, 12, chaseRound, pic, kind, null, 0, 1)!.kind), kind);
  assert.notEqual(planTrack(beats, "follow", 2, 12, chaseRound, pic, "cut")!.kind, "chase", "no player");
  assert.notEqual(planTrack(beats, "static", 2, 12, chaseRound, pic, "cut", null, 0, 1)!.kind, "chase", "a static segment");
  // a player dead before the window, or alive for less than 2 s of it: still views
  assert.notEqual(planTrack(beats, "follow", 6, 12, chaseRound, pic, "cut", null, 0, 2)!.kind, "chase");
  assert.notEqual(planTrack(beats, "follow", 4, 12, chaseRound, pic, "cut", null, 0, 2)!.kind, "chase");
});

test("the chase keeps its cycle in the middle third across all through, turns slowly and stays back", () => {
  const t = planTrack([kb(8, "kill", 235, 210, "one", null)], "follow", 0.5, 8.5, zigRound, pic, "cut", null, 0, 1)!;
  assert.equal(t.kind, "chase");
  let last: Pose | null = null;
  for (let s = 0.5; s <= 8.5; s += 0.05) {
    const p = poseAt(t, s);
    const [x, , depth] = project(p, ...posAlong(zigzag, s)!, pic);
    assert.ok(depth > 0 && Math.abs(x) <= pic.free / 3, "across at " + s.toFixed(2) + ": " + x.toFixed(3));
    assert.ok(p.d >= 30, "back: " + p.d);
    if (last) assert.ok((Math.abs(p.yaw - last.yaw) * 180) / Math.PI / 0.05 <= CHASE_TURN * 1.05, "the heading at " + s.toFixed(2));
    last = p;
  }
});

test("the chase eases out a little round the player's kill, both cycles in the picture, the player still near the middle", () => {
  const t = planTrack([kb(5, "kill", 100, 100, "one", "two")], "follow", 1, 12, chaseRound, pic, "cut", null, 0, 1)!;
  const before = poseAt(t, 2), at = poseAt(t, 5);
  assert.ok(at.d > before.d * 1.3, "wider: " + before.d.toFixed(1) + " to " + at.d.toFixed(1));
  assert.ok(inView(at, ...posAt([0, 100, 0, 0, 1, 20], 4.8)), "the one killed");
  for (const s of [4, 5, 6]) assert.ok(Math.abs(project(poseAt(t, s), ...posAt([0, 0, 100, 1, 0, 20], s), pic)[0]) <= pic.free / 3, "the player at " + s);
  assert.ok(Math.abs(poseAt(t, 10).d - before.d) < 0.5, "and back");
});

test("after the player's crash: the camera holds on its place, then pulls back slowly; the custom camera glides to a still view", () => {
  const r: BeatRound = { ...chaseRound, deaths: new Map([[1, [6]], [2, [5]]]) };
  const t = planTrack([kb(6, "death", 120, 100, "one")], "follow", 2, 12, r, pic, "comeback", null, 0, 1)!;
  assert.equal(t.kind, "chase");
  assert.ok(Math.abs(poseAt(t, 6.5).d - poseAt(t, 6.2).d) < 1, "held first");
  assert.ok(poseAt(t, 11).d > poseAt(t, 6.5).d * 1.3, "then back");
  for (const s of [6.5, 8, 11]) assert.ok(Math.abs(project(poseAt(t, s), 120, 100, pic)[0]) <= pic.free / 3, "the crash's place at " + s);
  const c = planTrack([kb(6, "death", 120, 100, "one")], "follow", 2, 12, r, pic, "center", null, 0, 1)!;
  const spec = trackSpec(c, 8) as { mode: string; blend: number };
  assert.equal(spec.mode, "pose");
  assert.ok(spec.blend > 0);
  assert.ok(inView(poseAt(c, 8), 120, 100), "the crash's place");
});

test("a chase or a custom camera is not joined to the next segment of its round (the fade)", () => {
  const next = planTrack([kb(20, "kill", 130, 110, "one", "two")], "follow", 15, 25, { ...chaseRound, deaths: new Map() }, pic, "cut", [1, 0], A.d, 1)!;
  assert.equal(next.kind, "chase");
});

// ---- a hole's opening view, then in on the team going in ----

test("a hole: the opening view as it was, then at the entry one small slow reframe toward the action, then still", () => {
  // "maker" opens the hole far left at (170, 92) and dies at 3; "runner" goes in at the right at (275, 86) at 4.3 and
  // crashes in the base at 6.5; the base falls at 8: the opening view holds them all, the entry near its right edge
  const r: BeatRound = {
    id: (n) => ({ maker: 1, runner: 2 } as Record<string, number>)[n ?? ""] ?? null,
    paths: new Map([[1, [0, 150, 92, 1, 0, 6]], [2, [0, 230, 90, 1, 0, 15, 3, 275, 90, 0, -1, 15]]]),
    deaths: new Map([[1, [3]], [2, [6.5]]]),
    zones: [{ id: 1, x: 250, y: 50, radius: 30, side: "b", fell: 8 }],
    middle: [250, 250]
  };
  const beats = [kb(3, "hole", 170, 92, "maker"), kb(4.3, "enter", 275, 86, "runner"), kb(8, "conquest", 250, 50, "runner")];
  const t = planTrack(beats, "static", 1, 12, r, pic, "hole")!;
  const e = t.entry!;
  assert.ok(e, "a reframe");
  const plain = { ...t, entry: undefined };
  const open = poseAt(plain, e.start);
  assert.ok(Math.abs(e.start - 4) < 1e-9, "at the entry: " + e.start);
  for (const s of [1, 2.5, 3.9, 4]) assert.deepEqual(poseAt(t, s), poseAt(plain, s), "the opening at " + s);
  // small: the same heading and angle, a few units over, at most a little nearer
  assert.equal(e.pose.yaw, open.yaw);
  assert.equal(e.pose.pitch, open.pitch);
  const shift = Math.hypot(e.pose.c[0] - open.c[0], e.pose.c[1] - open.c[1]);
  assert.ok(shift > 0 && shift <= ENTRY_SHIFT_MOST + 1e-9, "shift " + shift);
  assert.ok(e.pose.d >= open.d * ENTRY_NEARER[0] - 1e-9 && e.pose.d <= open.d + 1e-9, "distance " + e.pose.d / open.d);
  // slow: at the caps of every move, at least MOVE_LEAST
  assert.ok(e.seconds >= MOVE_LEAST);
  const v = speeds((s) => poseAt(t, s), e.start, e.start + e.seconds);
  assert.ok(v.eye <= MOVE_CAP * 1.03 && v.aim <= AIM_CAP * 1.03 && v.zoom <= Math.log(1 + ZOOM_CAP) * 1.03, JSON.stringify(v));
  // then still to the end
  assert.deepEqual(poseAt(t, e.start + e.seconds), poseAt(t, 12));
  // the entry nearer the middle than in the opening view
  assert.ok(Math.abs(screenOf(e.pose, pic, [275, 86])[0]) < Math.abs(screenOf(open, pic, [275, 86])[0]));
  // the action already comfortably in the opening view: nothing moves
  const centred = [kb(3, "hole", 240, 92, "maker"), kb(4.3, "enter", 252, 86, "runner"), kb(8, "conquest", 250, 50, "runner")];
  const still = planTrack(centred, "static", 1, 12, r, pic, "hole")!;
  assert.ok(comfortable(poseAt(still, 4), pic, [[252, 86], [250, 50]]));
  assert.equal(still.entry, undefined);
  // a kind with no reframe, and a hole without a team going in: as before
  assert.equal(planTrack(beats, "static", 1, 12, r, pic, "multi_kill")!.entry, undefined);
  assert.equal(planTrack(beats.filter((b) => b.what !== "enter"), "static", 1, 12, r, pic, "hole")!.entry, undefined);
});

test("the reframe keeps the ones who went in in the picture after, a little wider when they drive far, never following", () => {
  // a hole: one goes in and drives on across the base and out the other side, no beat after
  const runner = [0, 250, 110, 0, -1, 10, 2.5, 250, 85, 0, -1, 6];
  const r: BeatRound = {
    id: (n) => ({ maker: 1, runner: 2 } as Record<string, number>)[n ?? ""] ?? null,
    paths: new Map([[1, [0, 240, 100, 1, 0, 2]], [2, runner]]),
    deaths: new Map([[1, [2]]]),
    zones: [{ id: 1, x: 250, y: 50, radius: 30, side: "b", fell: null }],
    middle: [250, 250]
  };
  const beats = [kb(2, "hole", 245, 95, "maker"), kb(3, "enter", 250, 80, "runner")];
  const t = planTrack(beats, "static", 1, 12, r, pic, "hole")!;
  const e = t.entry!;
  assert.ok(e, "a reframe");
  const open = poseAt({ ...t, entry: undefined }, e.start);
  assert.ok(e.pose.d >= open.d - 1e-9 && e.pose.d <= open.d * ENTRY_NEARER[ENTRY_NEARER.length - 1] + 1e-9, "a little wider: " + e.pose.d / open.d);
  assert.ok(Math.hypot(e.pose.c[0] - open.c[0], e.pose.c[1] - open.c[1]) <= ENTRY_SHIFT_MOST + 1e-9);
  // still after the move, the runner in the picture to the end
  assert.deepEqual(poseAt(t, e.start + e.seconds), poseAt(t, 12));
  for (let s = 3; s <= 12; s += 0.5) assert.ok(inView(e.pose, ...posAlong(runner, s)!), "the runner at " + s);
});

test("a torpedo is the custom camera, as a center attack", () => {
  const t = planTrack([kb(5, "conquest", 100, 100, "one")], "follow", 2, 12, { ...chaseRound, deaths: new Map() }, pic, "torpedo", null, 0, 1)!;
  assert.equal(t.kind, "custom");
});

test("a cycle between two states goes from the one to the other, speeding up as they say (a wall's push)", () => {
  // from (0, 0) at 10 a second to (30, 0) 2 s later at 20 a second: posOn would put it at 20, short of the state
  const path = [0, 0, 0, 1, 0, 10, 2, 30, 0, 1, 0, 20];
  assert.deepEqual(posAlong(path, 0), [0, 0]);
  assert.deepEqual(posAlong(path, 2), [30, 0]);
  const mid = posAlong(path, 1)!;
  assert.ok(mid[0] > 10 && mid[0] < 15, "slower first: " + mid[0]);
  assert.deepEqual(posAlong(path, 3), [50, 0], "past the last state: straight on");
  assert.equal(posAlong(path, -1), null);
});
