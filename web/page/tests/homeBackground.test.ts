// What plays behind the home menu: GET /v1/home
// read strictly (any fault, any other kind: the scene), `until`, the copy kept for the next start, a segment's window,
// the loop over the segments the pack holds, and the camera that follows the segment's player.
import { test } from "node:test";
import assert from "node:assert/strict";
import { END_LINE_MS, SCENE, STORE_KEY, chooseBackground, currentAt, endLineMs, nextPlayable, parseHome, readStored, reelPaused, windowOf, writeStored } from "../src/platform/homeModel.ts";
import { avoidValue, focusPlayer, freeSpan, headingAt, lensShift, momentsOf, reelShot } from "../src/components/homeReel/camera.ts";
import { BEAT_FOV, approachPoints, beatPoints, fitPose, groupBeats, posOn, type BeatRound } from "../src/components/homeReel/beats.ts";
import { planTrack, trackSpec } from "../src/components/homeReel/track.ts";
import type { Shot } from "../src/components/tournaments/history/replay/director.ts";

const NOW = 1_795_000_000;

function answer(over: Record<string, unknown> = {}, seg: Record<string, unknown> = {}) {
  return {
    background: {
      kind: "segments",
      id: "ladle-193-v7",
      title: "Ladle 193",
      endLine: "Champions: Team Kestrel",
      link: "/tournaments/ladle-193",
      until: NOW + 3600,
      pack: "/replays/reel-abc.rcgp",
      segments: [{ id: "s03", round: "20261101-120253-r000003.rcgr", t0: 61.5, t1: 70, focus: "plant", line: "Round robin, Team Kestrel against Team Marlo", watch: null, ...seg }],
      ...over
    }
  };
}

test("a good answer is read as it is", () => {
  const bg = parseHome(answer());
  assert.equal(bg.kind, "segments");
  if (bg.kind !== "segments") return;
  assert.equal(bg.title, "Ladle 193");
  assert.deepEqual(bg.segments[0], { id: "s03", round: "20261101-120253-r000003.rcgr", t0: 61.5, t1: 70, focus: "plant", line: "Round robin, Team Kestrel against Team Marlo", watch: null, kind: null, view: null, beats: [] });
});

test("the scene, an unknown kind and no answer are the scene", () => {
  assert.deepEqual(parseHome({ background: { kind: "scene" } }), SCENE);
  assert.deepEqual(parseHome({ background: { kind: "trailer", id: "x" } }), SCENE);
  assert.deepEqual(parseHome(null), SCENE);
  assert.deepEqual(parseHome("segments"), SCENE);
  assert.deepEqual(parseHome({}), SCENE);
});

test("one fault anywhere is the scene", () => {
  for (const bad of [
    answer({ id: "" }),
    answer({ until: "soon" }),
    answer({ pack: "javascript:alert(1)" }),
    answer({ pack: "//elsewhere.example/p.rcgp" }),
    answer({ link: "http://plain.example/x" }),
    answer({ segments: [] }),
    answer({ segments: "s03" }),
    answer({}, { t1: 50 }),
    answer({}, { t0: -1 }),
    answer({}, { t1: 400 }),
    answer({}, { round: "" }),
    answer({}, { focus: 3 }),
    answer({}, { line: null }),
    answer({}, { watch: "javascript:x" }),
    answer({ segments: Array.from({ length: 65 }, (_, i) => ({ id: "s" + i, round: "r", t0: 1, t1: 2, line: "" })) })
  ])
    assert.deepEqual(parseHome(bad), SCENE, JSON.stringify(bad));
});

test("a missing focus or watch is none", () => {
  const bg = parseHome(answer({}, { focus: undefined, watch: undefined }));
  assert.equal(bg.kind === "segments" && bg.segments[0].focus, null);
});

test("past its until the answer is the scene; until 0 has no limit", () => {
  const bg = parseHome(answer());
  assert.equal(currentAt(bg, NOW).kind, "segments");
  assert.deepEqual(currentAt(bg, NOW + 3600), SCENE);
  assert.equal(currentAt(parseHome(answer({ until: 0 })), NOW + 1e9).kind, "segments");
});

test("the platform's answer wins over the kept copy; without an answer the copy plays while it holds", () => {
  const kept = parseHome(answer({ id: "old" }));
  const fresh = parseHome(answer({ id: "new" }));
  assert.equal((chooseBackground(kept, fresh, NOW) as { id: string }).id, "new");
  assert.deepEqual(chooseBackground(kept, SCENE, NOW), SCENE);
  assert.equal((chooseBackground(kept, "failed", NOW) as { id: string }).id, "old");
  assert.equal((chooseBackground(kept, null, NOW) as { id: string }).id, "old");
  assert.deepEqual(chooseBackground(kept, "failed", NOW + 7200), SCENE);
  assert.deepEqual(chooseBackground(null, "failed", NOW), SCENE);
});

test("the copy is kept in the answer's form, read strictly, and dropped when it is over", () => {
  const saved = new Map<string, string>();
  const store = { getItem: (k: string) => saved.get(k) ?? null, setItem: (k: string, v: string) => void saved.set(k, v), removeItem: (k: string) => void saved.delete(k) };
  writeStored(store, parseHome(answer()));
  assert.equal(readStored(store, NOW)?.kind, "segments");
  assert.equal(readStored(store, NOW + 3600), null);
  assert.equal(saved.has(STORE_KEY), false);
  writeStored(store, parseHome(answer()));
  writeStored(store, SCENE);
  assert.equal(saved.has(STORE_KEY), false);
  saved.set(STORE_KEY, "{not json");
  assert.equal(readStored(store, NOW), null);
  const throwing = { getItem: () => { throw new Error("blocked"); }, setItem: () => { throw new Error("blocked"); }, removeItem: () => {} };
  assert.equal(readStored(throwing, NOW), null);
  writeStored(throwing, parseHome(answer()));
});

test("a segment plays from 1 s before t0 to t1, inside its round", () => {
  assert.deepEqual(windowOf({ t0: 61.5, t1: 70 }), { from: 60.5, to: 70 });
  assert.deepEqual(windowOf({ t0: 0.4, t1: 8 }), { from: 0, to: 8 });
  assert.deepEqual(windowOf({ t0: 61.5, t1: 70 }, 65), { from: 60.5, to: 65 });
});

test("the next segment the pack holds, in a loop", () => {
  const segs = ["a", "b", "c"].map((round, i) => ({ id: "s" + i, round, t0: 1, t1: 5, focus: null, line: "", watch: null }));
  assert.equal(nextPlayable(segs, () => true, 0), 1);
  assert.equal(nextPlayable(segs, () => true, 2), 0);
  assert.equal(nextPlayable(segs, (r) => r !== "b", 0), 2);
  assert.equal(nextPlayable(segs, (r) => r === "a", 0), 0);
  assert.equal(nextPlayable(segs, () => false, 0), null);
});

const wide: Shot = { from: 0, to: 10, spec: { mode: "orbit", radius: 230 }, subject: "wide", player: null, glide: false, why: "wide" };
const chase: Shot = { from: 10, to: 20, spec: { mode: "chase", player: 7 }, subject: "p7", player: 7, glide: true, why: "kill" };
const base: Shot = { from: 20, to: 30, spec: { mode: "orbit", x: 1, y: 2, radius: 40 }, subject: "z1", player: null, glide: true, why: "base" };

test("the camera: the segment's player close all the way, but a base about to fall keeps the base's view", () => {
  const plan = [wide, chase, base];
  assert.deepEqual(reelShot(plan, 5, 3, new Set([3, 7])), { kind: "follow", key: "p3", player: 3 });
  assert.deepEqual(reelShot(plan, 15, 3, new Set([3, 7])), { kind: "follow", key: "p3", player: 3 });
  const b = reelShot(plan, 25, 3, new Set([3]));
  assert.equal(b?.kind === "view" && b.blend > 0, true);
  assert.deepEqual(reelShot([], 5, 3, new Set([3])), { kind: "follow", key: "p3", player: 3 });
});

test("the camera without a player (or after its crash): the director's shots", () => {
  const plan = [wide, chase, base];
  assert.equal(reelShot(plan, 5, null, new Set([7]))?.kind, "view");
  assert.equal(reelShot(plan, 5, 3, new Set([7]))?.kind, "view");
  assert.deepEqual(reelShot(plan, 15, 3, new Set([7])), { kind: "follow", key: "p7", player: 7 });
  assert.equal(reelShot(plan, 15, null, new Set()), null);
  assert.equal(reelShot([], 5, null, new Set()), null);
});

test("focus is the plain name: the record's colour codes and case aside", () => {
  const players = [
    { id: 1, name: "0xff0000plant0xRESETT" },
    { id: 2, name: "0x00ff00ct|0xffffffhall" },
    { id: 3, name: "~*Solut*~" }
  ];
  const key = (n: string) => n.toLowerCase().replace(/\s+/g, "");
  assert.equal(focusPlayer(players, "plant", key), 1);
  assert.equal(focusPlayer(players, "ct|hall", key), 2);
  assert.equal(focusPlayer(players, "~*SOLUT*~", key), 3);
  assert.equal(focusPlayer(players, "nobody", key), null);
  assert.equal(focusPlayer(players, null, key), null);
  assert.equal(focusPlayer(players, "  ", key), null);
});

test("the picture's middle goes right of the menu column; a phone held upright keeps the middle", () => {
  const mark = { left: 47, top: 60, right: 627, bottom: 130 };
  const lanes = { left: 50, top: 155, right: 400, bottom: 585 };
  assert.equal(lensShift(1280, [mark, lanes]), 0.49);
  assert.equal(lensShift(1920, [{ ...mark, right: 940 }, { ...lanes, right: 600 }]), 0.49);
  assert.equal(lensShift(390, [{ left: 20, top: 40, right: 370, bottom: 90 }]), 0);
  assert.equal(lensShift(1280, []), 0);
  assert.equal(lensShift(0, [mark]), 0);
  // the event's winners at the top right: the middle of what is between; a short panel or a narrow gap leaves it
  const winners = { left: 905, top: 85, right: 1270, bottom: 405 };
  assert.equal(lensShift(1280, [mark, lanes], 720, [winners]), 0.197);
  assert.equal(lensShift(1280, [mark, lanes], 720, [{ ...winners, bottom: 150 }]), 0.49);
  assert.equal(lensShift(1280, [mark, lanes], 720, [{ ...winners, left: 800 }]), 0.49);
  // the reel aims 40 % of the way across the free part (REEL_AIM): 627 + 0.4 * 653 = 888 px of 1280
  assert.equal(lensShift(1280, [mark, lanes], 0, [], 0.4), 0.388);
});

test("the label keep-out boxes as shares of the picture", () => {
  assert.equal(avoidValue(1000, 500, [{ left: 100, top: 50, right: 300, bottom: 150 }], 0), "0.1,0.1,0.3,0.3");
  assert.equal(avoidValue(1000, 500, [{ left: 0, top: 0, right: 100, bottom: 50 }]), "0,0,0.108,0.116");
  assert.equal(avoidValue(1000, 500, [{ left: 10, top: 10, right: 10, bottom: 50 }]), "");
  assert.equal(avoidValue(0, 500, [{ left: 0, top: 0, right: 100, bottom: 50 }]), "");
});

test("the platform's own paths: a reel pack under /tournament-replays and a watch link with its hash", () => {
  const bg = parseHome(answer({ pack: "/tournament-replays/reel-ladle-182/41/reel-8f3a.rcgp" }, { watch: "/tournaments/ladle-182#watch-123/0.9/70" }));
  assert.equal(bg.kind, "segments");
  assert.equal(bg.kind === "segments" && bg.pack, "/tournament-replays/reel-ladle-182/41/reel-8f3a.rcgp");
  assert.equal(bg.kind === "segments" && bg.segments[0].watch, "/tournaments/ladle-182#watch-123/0.9/70");
  assert.equal(parseHome(answer({ pack: "https://retrocycles.io/tournament-replays/r.rcgp" })).kind, "segments");
});


const who = (id: number) => ({ id, name: "p" + id, colour: "#fff", side: null });
const kill = (t: number, actor: number, target: number, x: number, y: number) => ({ key: "k" + t, t, kind: "kill" as const, actor: who(actor), target: who(target), team: null, lost: null, x, y });

test("moments: the player's kills as an orbit round the crash; near kills are one moment, far ones apart", () => {
  const events = [kill(10, 3, 7, 100, 100), kill(12, 3, 8, 110, 105), kill(20, 3, 9, 300, 300), kill(11, 5, 6, 0, 0)];
  const m = momentsOf(events, [], 3, 8, 22);
  assert.equal(m.length, 2);
  assert.deepEqual([m[0].from, m[0].to, m[0].players], [8, 13.8, [3, 7, 8]]);
  assert.deepEqual(m[0].spec, { mode: "orbit", x: 105, y: 102.5, radius: 28, height: 15.4, speed: 8, fov: 68 });
  assert.deepEqual([m[1].from, m[1].to], [17.5, 21.8]);
  assert.equal(momentsOf(events, [], null, 8, 22).length, 0);
  assert.equal(momentsOf(events, [], 3, 25, 30).length, 0);
});

test("moments: without a kill of the player's, a base that falls in the window", () => {
  const zones = [{ id: 1, x: 50, y: 60, radius: 20, side: "a" as const, fell: 15 }, { id: 2, x: 0, y: 0, radius: 20, side: "b" as const, fell: 40 }];
  const m = momentsOf([], zones, 3, 8, 22);
  assert.equal(m.length, 1);
  assert.deepEqual([m[0].from, m[0].to], [11, 16.8]);
  assert.deepEqual(m[0].spec, { mode: "orbit", x: 50, y: 60, radius: 34, height: 20.4, speed: 4, fov: 68 });
  assert.equal(momentsOf([kill(10, 3, 7, 1, 1)], zones, 3, 8, 22)[0].players.length, 2);
});

test("the camera: a moment comes first (also over the director's base), then the player", () => {
  const moments = momentsOf([kill(15, 3, 7, 100, 100)], [], 3, 0, 30);
  assert.equal(reelShot([wide, chase, base], 14, 3, new Set([3, 7]), moments)?.key, "m12.5");
  assert.equal(reelShot([wide, chase, base], 5, 3, new Set([3, 7]), moments)?.kind, "follow");
  const plan = [{ ...wide, to: 12 }, { ...base, from: 12, to: 30 }];
  assert.equal(reelShot(plan, 14, 3, new Set([3]), moments)?.key, "m12.5");
  const b = reelShot(plan, 20, 3, new Set([3]), moments);
  assert.equal(b?.kind === "view" && b.key.startsWith("z1"), true);
});

test("a cycle's heading at a time: its last recorded state", () => {
  const path = [0, 0, 0, 1, 0, 20, 5, 100, 0, 0, 2, 20];
  assert.deepEqual(headingAt(path, 3), [1, 0]);
  assert.deepEqual(headingAt(path, 6), [0, 1]);
  assert.equal(headingAt([], 1), null);
});

test("beats: kind, view and beats read strictly; an unknown kind is a multi kill; an older answer has none", () => {
  const beat = { t: 63.2, what: "kill", who: "plant", target: "koala", x: 120, y: 80 };
  const bg = parseHome(answer({}, { kind: "gank", view: "static", beats: [beat, { ...beat, t: 64, what: "death", target: null }] }));
  assert.equal(bg.kind === "segments" && bg.segments[0].kind, "gank");
  assert.equal(bg.kind === "segments" && bg.segments[0].view, "static");
  assert.deepEqual(bg.kind === "segments" && bg.segments[0].beats[0], beat);
  const odd = parseHome(answer({}, { kind: "new_kind" }));
  assert.equal(odd.kind === "segments" && odd.segments[0].kind, "multi_kill");
  for (const bad of [
    { view: "orbit" },
    { beats: "kill" },
    { beats: Array.from({ length: 9 }, (_, i) => ({ ...beat, t: i })) },
    { beats: [{ ...beat, what: "Dance!" }] },
    { beats: [{ ...beat, what: 3 }] },
    { beats: [{ ...beat, x: "1" }] },
    { beats: [{ ...beat, who: 3 }] },
    { beats: [{ ...beat, t: 70 }, { ...beat, t: 60 }] },
    { beats: [{ ...beat, t: 1e12 }] },
    { beats: [{ ...beat, t: 40 }] },
    { kind: 7 }
  ])
    assert.deepEqual(parseHome(answer({}, bad)), SCENE, JSON.stringify(bad));
});

test("the free part of the picture right of the menu", () => {
  const mark = { left: 47, top: 60, right: 627, bottom: 130 };
  assert.deepEqual(freeSpan(1280, [mark]), [627, 1280]);
  assert.deepEqual(freeSpan(1280, [mark], 720, [{ left: 905, top: 85, right: 1270, bottom: 405 }]), [627, 905]);
  assert.equal(freeSpan(390, [{ left: 0, top: 0, right: 370, bottom: 10 }]), null);
});

// a round: player 1 drives east along y=100 from x=0 at 20 a second, player 2 north along x=100 from y=0, dies at 5 s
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

test("a beat's places: where it is, its player over the 1.5 s before, its target until it dies, the base for a conquest", () => {
  const pts = beatPoints(kb(5, "kill", 100, 100, "one", "two"), round);
  assert.deepEqual(pts[0], [100, 100]);
  assert.ok(pts.some((p) => Math.abs(p[0] - 70) < 1e-6 && p[1] === 100), "the killer 1.5 s before");
  assert.ok(pts.every((p) => !(p[0] === 100 && p[1] > 100.01)), "not the target after its death");
  const base = beatPoints(kb(9, "conquest", 300, 300, null), round);
  assert.equal(base.length, 5);
  assert.equal(beatPoints(kb(5, "kill", 10, 10, "nobody", "nobody"), round).length, 1);
});

test("beats near in time and place share a shot", () => {
  const g = groupBeats([kb(5, "kill", 100, 100), kb(6.5, "kill", 120, 110), kb(7, "kill", 400, 400), kb(20, "kill", 400, 400)]);
  assert.deepEqual(g.map((x) => x.length), [2, 1, 1]);
});

test("a still camera holds every place in the free part, looking the way asked, pitch down", () => {
  const pts: [number, number][] = [[0, 0], [100, 0], [50, 40]];
  const a = fitPose(pts, [0, 1], 45, pic);
  assert.ok(Math.abs(a.target[0] - 50) < 1e-6 && a.target[1] > 0 && a.target[1] < 40, JSON.stringify(a.target));
  assert.ok(a.eye[1] < 20 && a.eye[2] > 0, "behind and above, looking north");
  assert.ok(Math.abs(a.eye[0] - 50) < 1e-6);
  const wide = fitPose(pts, [0, 1], 45, { free: 1, aspect: 16 / 9 });
  assert.ok(a.eye[2] > wide.eye[2], "less free width: farther back");
  const one = fitPose([[10, 10]], [1, 0], 45, pic);
  assert.ok(one.eye[2] > 10, "a single place is never a zoom on an empty spot");
});



test("a follow shot keeps its beat's place in the middle, its players round it", () => {
  const pts: [number, number][] = [[0, 0], [100, 0], [90, 10]];
  const a = fitPose(pts, [0, 1], 45, pic, BEAT_FOV, [90, 10]);
  // across: on the place; ahead: the box round it in the middle of the picture (the far half drawn smaller)
  assert.ok(Math.abs(a.target[0] - 90) < 1e-6 && Math.abs(a.target[1] - 10) < 20, JSON.stringify(a.target));
  const b = fitPose(pts, [0, 1], 45, pic);
  assert.ok(a.eye[2] > b.eye[2], "the same extent on each side of the place: farther back");
});

test("a cycle on a long straight is where it drives, not 4 s past its last state", () => {
  const path = [0, 0, 0, 1, 0, 20];
  assert.deepEqual(posOn(path, 10), [200, 0]);
  assert.equal(posOn(path, -1), null);
});

test("a cycle that died before the beat's window adds no places", () => {
  const dead: BeatRound = { ...round, deaths: new Map([[1, [1]], [2, [5]]]) };
  const pts = beatPoints(kb(5, "kill", 100, 100, "one", "two"), dead);
  assert.ok(pts.every((p) => p[1] !== 100 || p[0] === 100), "nothing of player one");
});

test("amendment 14's and 18's kinds are known; an unknown one is still a multi kill", () => {
  for (const kind of ["zone_push", "last_two", "round_kill", "center", "defense_hold", "sweep_save", "comeback"]) {
    const bg = parseHome(answer({}, { kind }));
    assert.equal(bg.kind === "segments" && bg.segments[0].kind, kind);
  }
});

test("a busy follow segment: beats within 2 s and 40 units share a shot, and at most 4 shots", () => {
  const beats = [0, 1, 2.5, 4, 5.5, 7, 8.5, 10].map((t, i) => kb(t, "kill", i * 60, 0));
  const g = groupBeats(beats);
  assert.equal(g.length, 4);
  assert.equal(g.flat().length, 8);
  assert.deepEqual(groupBeats([kb(5, "kill", 100, 100), kb(6.5, "kill", 130, 110), kb(9, "kill", 135, 110)]).map((x) => x.length), [2, 1]);
  assert.equal(groupBeats(beats, 2).length, 2, "the home camera's at most two views");
});




test("a beat of a word the camera does not know (a new one of the platform's) is read, not a bad answer", () => {
  const beat = { t: 63.2, what: "center", who: "plant", target: "koala", x: 120, y: 80 };
  const bg = parseHome(answer({}, { kind: "center", beats: [beat] }));
  assert.equal(bg.kind === "segments" && bg.segments[0].beats[0].what, "center");
});

test("the home camera's kinds as hints: last_two one view with the zone; a tronstats cut from behind the cutter; a static far apart is two views", () => {
  const two = planTrack([kb(5, "death", 300, 330), kb(8, "death", 290, 300)], "follow", 3, 12, round, pic, "last_two")!;
  assert.equal(two.kind, "push");
  const near = kb(9, "death", 315, 300, null);
  assert.equal(beatPoints(near, round).length, 1, "a death alone: its place");
  assert.equal(beatPoints(near, round, true).length, 5, "at the zone's edge: the zone too");
  assert.deepEqual(beatPoints(kb(9, "cut", 310, 290, null, null), round), [[310, 290], [300, 300]], "the base's middle, not the ring");
  const cut = planTrack([kb(9, "cut", 310, 290, "one", null)], "follow", 8, 12, { ...round, paths: new Map([[1, [0, 330, 290, -1, 0, 2]]]) }, pic)!;
  const sp = trackSpec(cut, 9) as { eye: number[]; target: number[] };
  assert.ok(sp.eye[0] > sp.target[0] + 5, "from behind the cutter, looking toward the base");
  assert.equal(beatPoints(kb(9, "cut", 100, 100, null, null), round).length, 1);
  const far = planTrack([kb(5, "hole", 100, 100), kb(12, "enter", 230, 200)], "static", 3, 14, round, pic, "hole")!;
  assert.notEqual(far.kind, "push");
});

test("the list pauses only while the page is hidden: a window without the focus plays on", () => {
  assert.equal(reelPaused("hidden"), true);
  assert.equal(reelPaused("visible"), false);
});

test("the end line shows over the last round as it plays on, shorter when the round ends sooner", () => {
  assert.equal(endLineMs(24, 450), END_LINE_MS);
  assert.equal(endLineMs(2, 450), 1550);
  assert.equal(endLineMs(0, 450), 0);
});

test("approach points: a beat far past its window stops after two minutes of points", () => {
  const far = { t: 1e9, what: "kill" as const, who: "a", target: null, x: 0, y: 0 };
  const r: BeatRound = { id: (n) => (n === "a" ? 1 : null), paths: new Map([[1, [0, 0, 0, 1, 0, 20]]]), deaths: new Map(), zones: [], middle: null };
  assert.ok(approachPoints(far, r, 0, 1e12).length <= 241);
});
