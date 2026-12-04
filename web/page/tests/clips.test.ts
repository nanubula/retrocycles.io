// Clips: the clip window, the camera, the requests and the platform's answers
// (src/platform/clipsModel.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { clipTrack, recordLead, LIMIT_BYTES, RES_SPEC, VIDEO_RES, VIDEO_USE, betterRes, offeredRes, videoBytes, legacyVideo, clipBody, draftWindow, readDrafts, roundAtPress, clipCameraOf, clipLastRound, clipSay, clipSeconds, cleanTitle, pressNames, defaultWindow, fileStem, fitWindow, loopSeek, moveEdge, readClipInfo, readClips, readTronstats, shiftWindow, videoBitrate, readView, viewOfSettings, viewSetting, isOwnPov, type ClipView } from "../src/platform/clipsModel.ts";

test("defaultWindow is the last seconds up to now, inside the round", () => {
  assert.deepEqual(defaultWindow(40, 100, 12), { from: 28, to: 40 });
  assert.deepEqual(defaultWindow(5, 100, 12), { from: 0, to: 5 });
  // at the very start: at least 1 s
  assert.deepEqual(defaultWindow(0, 100, 12), { from: 0, to: 1 });
  // past the end (a clock that ran on): the round's end
  assert.deepEqual(defaultWindow(130, 100, 12), { from: 88, to: 100 });
  // a round of half a second: the whole round
  assert.deepEqual(defaultWindow(0.2, 0.5, 12), { from: 0, to: 0.5 });
});

test("fitWindow keeps 1 to 60 s and the round's bounds", () => {
  assert.deepEqual(fitWindow({ from: 10, to: 90 }, 200), { from: 10, to: 70 });
  assert.deepEqual(fitWindow({ from: 50, to: 50.2 }, 200), { from: 50, to: 51 });
  assert.deepEqual(fitWindow({ from: 199.5, to: 199.8 }, 200), { from: 199, to: 200 });
  assert.deepEqual(fitWindow({ from: 30, to: 20 }, 200), { from: 20, to: 30 });
  assert.deepEqual(fitWindow({ from: -4, to: 3.04 }, 200), { from: 0, to: 3 });
});

test("moveEdge moves one handle and stops it at 1 s and at 60 s", () => {
  const w = { from: 20, to: 32 };
  assert.deepEqual(moveEdge(w, "from", 25, 100), { from: 25, to: 32 });
  assert.deepEqual(moveEdge(w, "from", 31.8, 100), { from: 31, to: 32 });
  assert.deepEqual(moveEdge(w, "from", -10, 100), { from: 0, to: 32 });
  assert.deepEqual(moveEdge({ from: 70, to: 90 }, "from", 5, 100), { from: 30, to: 90 });
  assert.deepEqual(moveEdge(w, "to", 50, 100), { from: 20, to: 50 });
  assert.deepEqual(moveEdge(w, "to", 10, 100), { from: 20, to: 21 });
  assert.deepEqual(moveEdge(w, "to", 95, 100), { from: 20, to: 80 });
  assert.deepEqual(moveEdge({ from: 90, to: 95 }, "to", 120, 100), { from: 90, to: 100 });
});

test("shiftWindow keeps the length inside the round", () => {
  assert.deepEqual(shiftWindow({ from: 20, to: 32 }, 5, 100), { from: 25, to: 37 });
  assert.deepEqual(shiftWindow({ from: 20, to: 32 }, -30, 100), { from: 0, to: 12 });
  assert.deepEqual(shiftWindow({ from: 80, to: 92 }, 30, 100), { from: 88, to: 100 });
});

test("clipSeconds is the window's length to a tenth", () => {
  assert.equal(clipSeconds({ from: 42, to: 53 }), 11);
  assert.equal(clipSeconds({ from: 1.04, to: 3.1 }), 2.1);
});

test("loopSeek sends the preview back to the window's start when it leaves it", () => {
  const w = { from: 10, to: 20 };
  assert.equal(loopSeek(15, w, false), null);
  assert.equal(loopSeek(20, w, false), 10);
  assert.equal(loopSeek(4, w, false), 10);
  assert.equal(loopSeek(9.9, w, false), null);
  assert.equal(loopSeek(19.97, w, true), 10);
});

test("clipCameraOf keeps FOLLOW, AUTO and FREE (a spot), and plays the views of the whole arena as AUTO", () => {
  assert.deepEqual(clipCameraOf("follow", { player: 1003, name: "  Nova " }), { cam: "follow", player: 1003, name: "Nova" });
  assert.deepEqual(clipCameraOf("follow", { player: -1, name: "x".repeat(90) }), { cam: "follow", name: "x".repeat(64) });
  assert.deepEqual(clipCameraOf("follow"), { cam: "follow" });
  assert.deepEqual(clipCameraOf("auto", { player: 4 }), { cam: "auto" });
  assert.deepEqual(clipCameraOf("spot", { eye: [250, 40, 60], target: [250, 250, 0], fov: 72.04 }), { cam: "spot", eye: [250, 40, 60], target: [250, 250, 0], fov: 72 });
  // a FREE view with no place, a bad place or no direction is AUTO
  assert.deepEqual(clipCameraOf("spot", { eye: [250, 40, 60] }), { cam: "auto" });
  assert.deepEqual(clipCameraOf("spot", { eye: [250, 40, Infinity], target: [1, 2, 3] }), { cam: "auto" });
  assert.deepEqual(clipCameraOf("spot", { eye: [1, 2, 3], target: [1, 2, 3] }), { cam: "auto" });
  assert.deepEqual(clipCameraOf("spot", { eye: [1, 2, 3], target: [1, 2, 4], fov: 400 }), { cam: "spot", eye: [1, 2, 3], target: [1, 2, 4] });
  // clips saved before, and anything else
  assert.deepEqual(clipCameraOf("arena"), { cam: "auto" });
  assert.deepEqual(clipCameraOf("orbit"), { cam: "auto" });
  assert.deepEqual(clipCameraOf("wide"), { cam: "auto" });
  assert.deepEqual(clipCameraOf("split"), { cam: "auto" });
});

// the browser's stock camera (web/wasm/browser_user.cfg), as the Camera tab writes it
const STOCK: Record<string, string> = {
  START_CAM_1: "1",
  START_FOV_1: "90",
  CAMERA_CUSTOM_BACK: "6",
  CAMERA_CUSTOM_RISE: "4",
  CAMERA_CUSTOM_BACK_FROMSPEED: "0.5",
  CAMERA_CUSTOM_RISE_FROMSPEED: "0.4",
  CAMERA_CUSTOM_PITCH: "-0.577",
  CAMERA_CUSTOM_TURN_SPEED: "4",
  CAMERA_CUSTOM_TURN_SPEED_180: "4",
  CAMERA_CUSTOM_ZOOM: "0",
  CAMERA_GLANCE_BACK: "6",
  CAMERA_GLANCE_RISE: "4",
  CAMERA_GLANCE_BACK_FROMSPEED: "0.5",
  CAMERA_GLANCE_RISE_FROMSPEED: "0.4",
  CAMERA_GLANCE_PITCH: "-0.577",
  CAMERA_IN_TURN_SPEED: "40"
};
const STOCK_VIEW: ClipView = { mode: "custom", fov: 90, back: 6, rise: 4, backSpeed: 0.5, riseSpeed: 0.4, pitch: -0.577, turn: 4, turn180: 4, zoom: 0, gBack: 6, gRise: 4, gBackSpeed: 0.5, gRiseSpeed: 0.4, gPitch: -0.577, inTurn: 40 };

test("viewOfSettings reads a player's own camera; viewSetting gives it to the game as REPLAY_CAMERA_VIEW", () => {
  assert.deepEqual(viewOfSettings((n) => STOCK[n] ?? null), STOCK_VIEW);
  // the start camera as a camera on a cycle: the free camera follows none (custom); values out of range to the nearest end
  const odd = { ...STOCK, START_CAM_1: "2", START_FOV_1: "200", CAMERA_CUSTOM_BACK: "150.12345", CAMERA_CUSTOM_RISE: "x", CAMERA_CUSTOM_PITCH: "-0.12345" };
  const v = viewOfSettings((n) => odd[n] ?? null);
  assert.equal(v.mode, "custom");
  assert.equal(v.fov, 160);
  assert.equal(v.back, 100);
  assert.equal(v.rise, 0);
  assert.equal(v.pitch, -0.123);
  assert.equal(viewOfSettings((n) => (n === "START_CAM_1" ? "0" : STOCK[n] ?? null)).mode, "inside");
  assert.equal(viewOfSettings((n) => (n === "START_CAM_1" ? "4" : STOCK[n] ?? null)).mode, "smart");
  // a client without the settings: the stock field of view, the others at the low end
  assert.equal(viewOfSettings(() => null).fov, 90);
  assert.equal(
    viewSetting(STOCK_VIEW),
    "fov=90;back=6;rise=4;back_speed=0.5;rise_speed=0.4;pitch=-0.577;turn=4;turn_180=4;zoom=0;glance_back=6;glance_rise=4;glance_back_speed=0.5;glance_rise_speed=0.4;glance_pitch=-0.577;in_turn=40"
  );
  assert.equal(viewSetting(null), "");
});

test("a FOLLOW keeps a whole view in range; any other view is dropped, the camera stays a plain FOLLOW", () => {
  assert.deepEqual(clipCameraOf("follow", { player: 3, view: STOCK_VIEW }), { cam: "follow", player: 3, view: STOCK_VIEW });
  assert.deepEqual(readView(STOCK_VIEW), STOCK_VIEW);
  assert.equal(readView({ ...STOCK_VIEW, mode: "free" }), null);
  assert.equal(readView({ ...STOCK_VIEW, fov: 10 }), null);
  assert.equal(readView({ ...STOCK_VIEW, back: Infinity }), null);
  assert.equal(readView({ ...STOCK_VIEW, gPitch: "1" }), null);
  const { inTurn: _gone, ...short } = STOCK_VIEW;
  assert.equal(readView(short), null);
  assert.deepEqual(clipCameraOf("follow", { player: 3, view: { ...STOCK_VIEW, rise: -1 } }), { cam: "follow", player: 3 });
  // only a FOLLOW has one
  assert.deepEqual(clipCameraOf("auto", { view: STOCK_VIEW }), { cam: "auto" });
  // as the platform gives it back, unknown fields left out
  assert.deepEqual(readClipInfo({ kind: "room", from: 0, to: 9, camera: { cam: "follow", player: 12, view: { ...STOCK_VIEW, extra: 1 } } })?.camera, { cam: "follow", player: 12, view: STOCK_VIEW });
});

test("clipBody follows POST /v1/clips for each kind of round", () => {
  const w = { from: 12.5, to: 24.5 };
  const cam = { cam: "follow" as const, player: 7 };
  assert.deepEqual(clipBody({ kind: "room", roundId: 901 }, w, cam, "  my   cut "), { room: { roundId: 901 }, from: 12.5, to: 24.5, camera: cam, title: "my cut" });
  assert.deepEqual(clipBody({ kind: "pickup", matchId: "789", round: 4 }, w, cam, "x"), { pickup: { matchId: 789, round: 4 }, from: 12.5, to: 24.5, camera: cam, title: "x" });
  assert.deepEqual(clipBody({ kind: "pickup", matchId: "pm-a1", round: 4 }, w, cam, "x").pickup, { matchId: "pm-a1", round: 4 });
  const file = "/tournament-replays/ladle100/final_a_vs_b/20151203-000047-r000002.rcgr";
  assert.deepEqual(clipBody({ kind: "tournament", file }, w, cam, "x"), { tournament: { file }, from: 12.5, to: 24.5, camera: cam, title: "x" });
  const device = clipBody({ kind: "device", mode: "fortress", server: "Snake Survival", startedAt: 1790000000, bytes: async () => null }, w, cam, "");
  assert.deepEqual(device, { device: { mode: "fortress", server: "Snake Survival", startedAt: 1790000000 }, from: 12.5, to: 24.5, camera: cam, title: "" });
  assert.equal(cleanTitle("a".repeat(100)).length, 80);
});

import { tournamentOrigin } from "../src/platform/clipsModel.ts";
test("tournamentOrigin is an archive round's or a pack round's address, and nothing else", () => {
  const archive = "/tournament-replays/ladle_19/semi2_x_vs_%2B/20080302-190000-r000001.rcgr";
  const pack = "/tournament-replays/live-fort4all-1/0123456789abcdef0123456789abcdef/round-12.rcgr";
  assert.deepEqual(tournamentOrigin(archive), { kind: "tournament", file: archive });
  assert.deepEqual(tournamentOrigin(pack), { kind: "tournament", file: pack });
  // the platform's address before it
  assert.deepEqual(tournamentOrigin("https://api.example.test" + pack), { kind: "tournament", file: pack });
  for (const other of ["", "pack/server-12/round-1.rcgr", "/tournament-replays/a/b", "/tournament-replays/a/b/c/d", "/x/tournament-replays/a/b/c", "/tournament-replays/a/b/chat.jsonl", "/tournament-replays/a/b/replay-0123456789abcdef.rcgp"])
    assert.equal(tournamentOrigin(other), null);
});

test("readClips reads GET /v1/me/clips and drops broken clips", () => {
  const clips = readClips({
    clips: [
      { id: 12, token: "tok1", url: "/clip/tok1", kind: "pickup", title: "Hole", from: 3, to: 15, camera: { cam: "follow", player: 2 }, createdAt: 1790000000, mode: "fort", startedAt: 1789990000, place: "Pickup Fort", players: ["Nova", 4, "Hex"], pickupMatchId: 789 },
      { id: "c2", token: "tok2", kind: "device", from: 1, to: 2, camera: { cam: "sideways" } },
      { id: "c3", token: "tok3", from: 5, to: 5 },
      { token: "tok4", from: 1, to: 3 },
      "junk"
    ]
  });
  assert.equal(clips.length, 2);
  assert.deepEqual(clips[0], { id: "12", token: "tok1", url: "/clip/tok1", kind: "pickup", title: "Hole", from: 3, to: 15, camera: { cam: "follow", player: 2 }, createdAt: 1790000000, mode: "fort", startedAt: 1789990000, place: "Pickup Fort", players: ["Nova", "Hex"], pickupMatchId: "789" });
  assert.equal(clips[1].url, "/clip/tok2");
  assert.deepEqual(clips[1].camera, { cam: "auto" });
  assert.deepEqual(readClips(null), []);
  assert.deepEqual(readClips({ clips: "no" }), []);
});

test("readClipInfo reads GET /v1/clips/by-token/{token}", () => {
  const pickup = readClipInfo({ title: "Cut", kind: "pickup", from: 40, to: 52, camera: { cam: "orbit" }, createdAt: 1, by: "Nova", mode: "fort", startedAt: 2, place: "Pickup Fort", pack: "v3", round: { pickup: { matchId: 789, round: 6 } } });
  assert.ok(pickup);
  assert.deepEqual(pickup.round, { pickup: { matchId: "789", round: 6 } });
  assert.equal(pickup.pack, "v3");
  assert.deepEqual(pickup.camera, { cam: "auto" });
  assert.deepEqual(readClipInfo({ kind: "room", from: 0, to: 9, camera: { cam: "spot", eye: [1, 2, 30], target: [5, 6, 0], fov: 60 } })?.camera, { cam: "spot", eye: [1, 2, 30], target: [5, 6, 0], fov: 60 });
  assert.deepEqual(readClipInfo({ kind: "room", from: 0, to: 9, camera: { cam: "follow", player: 12, name: "Okapi" } })?.camera, { cam: "follow", player: 12, name: "Okapi" });
  const tour = readClipInfo({ kind: "tournament", from: 0, to: 9, round: { tournament: { file: "/tournament-replays/a/b/c.rcgr" } } });
  assert.equal(tour?.kind, "tournament");
  assert.deepEqual(tour?.round, { tournament: { file: "/tournament-replays/a/b/c.rcgr" } });
  assert.equal(tour?.match, null);
  const teams = { a: { name: "kst", tag: "KST", colour: "#e5484d", roster: ["kst", 7, "marlo"] }, b: { name: "vexa", tag: "VEXA", colour: "red", roster: null } };
  const named = readClipInfo({ kind: "tournament", from: 0, to: 9, match: teams });
  assert.deepEqual(named?.match?.a, { name: "kst", tag: "KST", colour: "#e5484d", roster: ["kst", "marlo"] });
  assert.equal(named?.match?.b.name, "vexa");
  assert.match(named?.match?.b.colour ?? "", /^#[0-9a-f]{6}$/i);
  assert.deepEqual(named?.match?.b.roster, []);
  // one team is none: both sides or the record's
  assert.equal(readClipInfo({ kind: "tournament", from: 0, to: 9, match: { a: teams.a } })?.match, null);
  const room = readClipInfo({ kind: "room", from: 0, to: 9, round: { roundId: 55 } });
  assert.ok(room);
  assert.deepEqual(room.round, { roundId: 55 });
  assert.equal(room.by, null);
  assert.equal(readClipInfo({ from: 9, to: 3 }), null);
  assert.equal(readClipInfo(null), null);
});

test("readTronstats shows clips only when linked, and only links to tronstats", () => {
  const off = readTronstats({ linked: false, clips: [{ id: 1, tronstatsUrl: "https://tronstats.gg/clips?c=1" }] });
  assert.deepEqual(off, { linked: false, nickname: null, clips: [] });
  const on = readTronstats({
    linked: true,
    nickname: "nova",
    clips: [
      { id: 7, title: "Triple", mode: "fort", kills: 3, createdAt: 10, seconds: 14, focus: "nova@forums", tronstatsUrl: "https://tronstats.gg/clips?c=7", pickup: { matchId: 789, round: 2, from: 30, to: 44 } },
      { id: 8, title: "Cut", tronstatsUrl: "https://tronstats.gg/clips?c=8" },
      { id: 9, tronstatsUrl: "https://evil.example/clips?c=9" },
      { id: 10, tronstatsUrl: "https://tronstats.gg/clips?c=10", pickup: { matchId: 1, round: 2 } }
    ]
  });
  assert.equal(on.nickname, "nova");
  assert.deepEqual(on.clips.map((c) => c.id), ["7", "8", "10"]);
  assert.deepEqual(on.clips[0].pickup, { matchId: "789", round: 2, from: 30, to: 44 });
  assert.equal(on.clips[1].pickup, null);
  assert.equal(on.clips[2].pickup, null);
});

test("fileStem makes a plain file name", () => {
  assert.equal(fileStem("Nova's  triple — cut!", "clip"), "nova-s-triple-cut");
  assert.equal(fileStem("   ", "clip"), "clip");
});

test("videoBitrate keeps a clip under its limit and under the resolution's ceiling", () => {
  const bytes = (c: Parameters<typeof videoBitrate>[0], s: number) => (videoBitrate(c, s) * s) / 8;
  for (const res of ["720p", "1080p", "1440p", "2160p"] as const)
    for (const s of [1, 5, 12, 15, 30, 45, 60]) {
      assert.ok(bytes({ res, limit: "10" }, s) <= VIDEO_USE * LIMIT_BYTES["10"] + 1, res + " 10 MB " + s);
      assert.ok(bytes({ res, limit: "100" }, s) <= VIDEO_USE * LIMIT_BYTES["100"] + 1, res + " 100 MB " + s);
      assert.ok(videoBitrate({ res, limit: "100" }, s) <= RES_SPEC[res].ceiling);
    }
  // a short clip: the ceiling; no limit: its own higher ceiling, for a video edit
  assert.equal(videoBitrate({ res: "1440p", limit: "100" }, 15), 38_000_000);
  assert.equal(videoBitrate({ res: "720p", limit: "100" }, 60), 10_666_666);
  assert.equal(videoBitrate({ res: "1080p", limit: "none" }, 60), 50_000_000);
  assert.equal(videoBitrate({ res: "1440p", limit: "none" }, 5), 80_000_000);
  assert.equal(videoBitrate({ res: "540p", limit: "none" }, 5), 15_000_000);
  // a long one: the limit's share over its length
  assert.equal(videoBitrate({ res: "720p", limit: "10" }, 60), Math.floor((10_000_000 * 8 * 0.8) / 60));
  assert.equal(videoBitrate({ res: "1440p", limit: "100" }, 60), Math.floor((100_000_000 * 8 * 0.8) / 60));
  // past the bounds of a clip: as 1 s and 60 s
  assert.equal(videoBitrate({ res: "720p", limit: "10" }, 0), videoBitrate({ res: "720p", limit: "10" }, 1));
  assert.equal(videoBitrate({ res: "720p", limit: "10" }, 600), videoBitrate({ res: "720p", limit: "10" }, 60));
});

test("videoBytes says the file about: the bitrate over the length, a little over", () => {
  // 1440p, no limit, 60 s: 80 Mbit/s -> 600 MB, 630 MB with the 5%
  assert.equal(Math.round(videoBytes({ res: "1440p", limit: "none" }, 60) / 1e6), 630);
  // under 10 MB stays under 10 MB said
  assert.ok(videoBytes({ res: "720p", limit: "10" }, 60) < 10_000_000);
  assert.equal(videoBytes({ res: "720p", limit: "10" }, 0), 0);
});

test("legacyVideo reads the old BEST and SMALL setting", () => {
  assert.deepEqual(legacyVideo("best"), { res: "1440p", limit: "100" });
  assert.deepEqual(legacyVideo("small"), { res: "720p", limit: "10" });
  assert.equal(legacyVideo(null), null);
  assert.equal(legacyVideo("huge"), null);
});

test("readDrafts keeps good drafts of the last 8 days, newest first", () => {
  const now = 1_800_000_000_000;
  const d = (id: string, at: number, extra: Record<string, unknown> = {}) => ({ id, at, gameTime: 40, seconds: 20, kind: "room", serverId: "ab-qp1", server: "Quick Play", address: "wss://x", ...extra });
  const list = readDrafts([d("a", now - 5000), d("b", now - 1000, { kind: "device" }), d("old", now - 9 * 86_400_000), { id: "bad", at: now }, d("zero", now, { seconds: 0 }), null], now);
  assert.deepEqual(list.map((x) => x.id), ["b", "a"]);
  assert.equal(list[0].kind, "device");
  assert.deepEqual(readDrafts("nonsense", now), []);
  assert.equal(readDrafts(Array.from({ length: 60 }, (_, i) => d("n" + i, now - i)), now).length, 40);
  // the watched player and the round (this device's recording) come back
  const [w] = readDrafts([d("w", now, { kind: "device", self: "Pelu4", follow: "windchime", round: 1_795_899_851 })], now);
  assert.equal(w.follow, "windchime");
  assert.equal(w.round, 1_795_899_851);
  assert.equal(readDrafts([d("x", now)], now)[0].follow, undefined);
});

test("pressNames: the local player, and the one the camera followed", () => {
  const players = [
    { id: 3, name: "Pelu4", local: true },
    { id: 7, name: "windchime", local: false },
    { id: 9, name: "Sanity", local: false }
  ];
  // spectating windchime: the clip follows them
  assert.deepEqual(pressNames(players, 7), { self: "Pelu4", follow: "windchime" });
  // riding (the game says null), an older client (absent), a player who left, the local player
  assert.deepEqual(pressNames(players, null), { self: "Pelu4", follow: null });
  assert.deepEqual(pressNames(players, undefined), { self: "Pelu4", follow: null });
  assert.deepEqual(pressNames(players, 12), { self: "Pelu4", follow: null });
  assert.deepEqual(pressNames(players, 3), { self: "Pelu4", follow: null });
  assert.deepEqual(pressNames([], 7), { self: null, follow: null });
  // died within the clip's window: the camera went to a teammate, the clip still follows the player who pressed
  assert.deepEqual(pressNames(players, 7, true), { self: "Pelu4", follow: null });
});

test("roundAtPress finds the round that ran at the press", () => {
  const rounds = [
    { startedAt: 1000, endedAt: 60_000 },
    { startedAt: 62_000, endedAt: 120_000 },
    { startedAt: 125_000, endedAt: 200_000 }
  ];
  assert.equal(roundAtPress(rounds, 30_000), 0);
  assert.equal(roundAtPress(rounds, 60_500), 0); // the end a little late
  assert.equal(roundAtPress(rounds, 61_500), 1); // the next start a little early
  assert.equal(roundAtPress(rounds, 90_000), 1);
  assert.equal(roundAtPress(rounds, 300_000), -1);
  assert.equal(roundAtPress([], 5), -1);
});

test("draftWindow ends at the press on the round's clock", () => {
  // game time 40 in a record that starts at -3: 43 s on its clock
  assert.deepEqual(draftWindow({ gameTime: 40, seconds: 20 }, -3, 100), { from: 23, to: 43 });
  // early in the round: from its start
  assert.deepEqual(draftWindow({ gameTime: 5, seconds: 20 }, 0, 100), { from: 0, to: 5 });
  // past the round's end: its end; more than 60 s: 60
  assert.deepEqual(draftWindow({ gameTime: 150, seconds: 90 }, 0, 120), { from: 60, to: 120 });
});

test("betterRes suggests a lower resolution where the limit leaves too few bits, never one the browser cannot make", () => {
  // 60 s under 100 MB: 10.7 Mbit/s, below 1440p's floor, at 1080p's
  assert.equal(betterRes({ res: "1440p", limit: "100" }, 60), "1080p");
  assert.equal(betterRes({ res: "1440p", limit: "100" }, 15), null);
  // 60 s under 10 MB: 1.07 Mbit/s, only 540p (no floor)
  assert.equal(betterRes({ res: "720p", limit: "10" }, 60), "540p");
  assert.equal(betterRes({ res: "1440p", limit: "10" }, 60), "540p");
  // 15 s under 10 MB: 4.3 Mbit/s, enough for 720p
  assert.equal(betterRes({ res: "720p", limit: "10" }, 15), null);
  assert.equal(betterRes({ res: "1080p", limit: "10" }, 15), "720p");
  assert.equal(betterRes({ res: "540p", limit: "10" }, 60), null);
  assert.equal(betterRes({ res: "1080p", limit: "none" }, 60), null);
  assert.equal(betterRes({ res: "1080p", limit: "10" }, 15, (r) => r !== "720p"), "540p");
});

test("2160p is the desktop client's: offered only where the encoder said yes, its numbers scaled from 1440p's", () => {
  const all = Object.fromEntries(VIDEO_RES.map((r) => [r, true])) as Record<(typeof VIDEO_RES)[number], boolean>;
  assert.deepEqual(offeredRes(null), ["540p", "720p", "1080p", "1440p"]);
  assert.deepEqual(offeredRes({ ...all, "2160p": false }), ["540p", "720p", "1080p", "1440p"]);
  assert.deepEqual(offeredRes(all), ["540p", "720p", "1080p", "1440p", "2160p"]);
  // no limit: about 150 Mbit/s; a 15 s clip under 100 MB: its ceiling; 60 s under 100 MB: the limit's share
  assert.equal(videoBitrate({ res: "2160p", limit: "none" }, 60), 150_000_000);
  assert.equal(videoBitrate({ res: "2160p", limit: "100" }, 5), 72_000_000);
  assert.equal(videoBitrate({ res: "2160p", limit: "100" }, 60), Math.floor((100_000_000 * 8 * 0.8) / 60));
  // that is below 2160p's floor: 1080p looks better
  assert.equal(betterRes({ res: "2160p", limit: "100" }, 60), "1080p");
  assert.equal(betterRes({ res: "2160p", limit: "100" }, 15), null);
});

test("clipSay: what the clip key says in a game", () => {
  // a whole clip, and one of a round that is younger than the seconds
  assert.deepEqual(clipSay(95, true, -3, 20), { kind: "kept", seconds: 20, short: null });
  assert.deepEqual(clipSay(12.6, true, -3, 20), { kind: "kept", seconds: 12, short: "round" });
  // a round joined at 200 s: the recording is the younger one
  assert.deepEqual(clipSay(208, true, 200, 20), { kind: "kept", seconds: 8, short: "recording" });
  assert.deepEqual(clipSay(230, true, 200, 20), { kind: "kept", seconds: 20, short: null });
  // no round, the countdown, a recording that just began
  assert.deepEqual(clipSay(null, true, null, 20), { kind: "wait" });
  assert.deepEqual(clipSay(50, true, null, 20), { kind: "wait" });
  assert.deepEqual(clipSay(-2, true, -4, 20), { kind: "wait" });
  assert.deepEqual(clipSay(200.4, true, 200, 20), { kind: "wait" });
  assert.deepEqual(clipSay(50, false, null, 20), { kind: "off" });
  // the game says why none is recorded (getState().recordWhy); a recording that runs, or the page's own off, wins
  assert.deepEqual(clipSay(50, true, null, 20, "between"), { kind: "wait", why: "between" });
  assert.deepEqual(clipSay(50, true, null, 20, "dropped"), { kind: "wait", why: "dropped" });
  assert.deepEqual(clipSay(50, true, null, 20, "off"), { kind: "wait", why: "off" });
  assert.deepEqual(clipSay(50, true, null, 20, null), { kind: "wait" });
  assert.deepEqual(clipSay(95, true, -3, 20, "between"), { kind: "kept", seconds: 20, short: null });
  assert.deepEqual(clipSay(50, false, null, 20, "off"), { kind: "off" });
});

test("clipLastRound: the key right after a round means its end", () => {
  const ended = { start: -4, end: 45, at: 100_000 };
  assert.deepEqual(clipLastRound(-2, true, ended, 103_000, 20), { kind: "kept", seconds: 20, short: null, last: true });
  assert.deepEqual(clipLastRound(null, true, { start: 0, end: 8.7, at: 100_000 }, 101_000, 20), { kind: "kept", seconds: 8, short: null, last: true });
  assert.equal(clipLastRound(17, false, ended, 102_000, 20)?.kind, "kept"); // between the rounds
  assert.equal(clipLastRound(3, true, ended, 103_000, 20), null); // the new round runs
  assert.equal(clipLastRound(-2, true, ended, 113_000, 20), null); // long ago
  assert.equal(clipLastRound(-2, true, null, 103_000, 20), null);
});

test("a clip alone has its own length, clock and events", () => {
  const t = clipTrack({ from: 443, to: 463 }, 453, [{ t: 440, k: "a" }, { t: 444.7, k: "b" }, { t: 463, k: "c" }, { t: 470, k: "d" }]);
  assert.equal(t.length, 20);
  assert.equal(t.time, 10);
  assert.deepEqual(t.events.map((e) => [e.k, Math.round(e.t * 10) / 10]), [["b", 1.7], ["c", 20]]);
  // the rest of the round left the window: the clock stays on the track
  assert.equal(clipTrack({ from: 443, to: 463 }, 100, []).time, 0);
  assert.equal(clipTrack({ from: 443, to: 463 }, 479, []).time, 20);
});

test("a record that began late: the bar begins where the first cycle moves", () => {
  assert.equal(recordLead(new Map([[1, [404.19, 1, 1, 0, 1, 9]], [2, [402.82, 1, 1, 0, 1, 9]], [3, []]])), 402.8);
  assert.equal(recordLead(new Map([[1, [0.02, 1, 1, 0, 1, 9]], [2, [60, 1, 1, 0, 1, 9]]])), 0);
  assert.equal(recordLead(new Map()), 0);
  assert.equal(recordLead(undefined), 0);
});

test("a player's own view: the camera VIEW, its views in a clip's answer, a device clip's record id", () => {
  assert.deepEqual(clipCameraOf("view", { player: 7, name: " Nova " }), { cam: "view", player: 7, name: "Nova" });
  // VIEW keeps no saved camera settings: the view file is the player's camera
  assert.deepEqual(clipCameraOf("view", { player: 7, view: { mode: "custom" } }), { cam: "view", player: 7 });
  assert.deepEqual(readClipInfo({ kind: "room", from: 0, to: 9, camera: { cam: "view", player: 3 }, views: [3, -1, 2.5, "4"] })?.views, [3]);
  assert.deepEqual(readClipInfo({ kind: "room", from: 0, to: 9, camera: { cam: "auto" } })?.views, []);
  const w = { from: 1, to: 2 };
  const device = { kind: "device" as const, mode: null, server: "Room", startedAt: 100, bytes: () => Promise.resolve(null) };
  assert.deepEqual(clipBody({ ...device, recordId: 528 }, w, { cam: "view", player: 528 }, "").device, { mode: null, server: "Room", startedAt: 100, recordId: 528 });
  assert.deepEqual(clipBody({ ...device, recordId: null }, w, { cam: "auto" }, "").device, { mode: null, server: "Room", startedAt: 100 });
});

test("My POV: PLAYER'S VIEW on the maker's own record id, in a room or a device round", () => {
  const room = { kind: "room" as const, roundId: 901, recordId: 3 };
  const device = { kind: "device" as const, mode: null, server: "Room", startedAt: 100, bytes: () => Promise.resolve(null), recordId: 3 };
  assert.equal(isOwnPov("view", 3, room), true);
  assert.equal(isOwnPov("view", 3, device), true);
  // another player's view, FOLLOW on themself, no record id, a round not known yet, a pickup round: not their own view
  assert.equal(isOwnPov("view", 4, room), false);
  assert.equal(isOwnPov("follow", 3, room), false);
  assert.equal(isOwnPov("view", 3, { kind: "room", roundId: 901, recordId: null }), false);
  assert.equal(isOwnPov("view", 3, { kind: "room", roundId: 901 }), false);
  assert.equal(isOwnPov("view", 3, undefined), false);
  assert.equal(isOwnPov("view", null, room), false);
  assert.equal(isOwnPov("view", 3, { kind: "pickup", matchId: "7", round: 1 }), false);
  // the record id is the page's own: a room clip's body never sends it
  assert.deepEqual(clipBody(room, { from: 1, to: 2 }, { cam: "view", player: 3 }, ""), { room: { roundId: 901 }, from: 1, to: 2, camera: { cam: "view", player: 3 }, title: "" });
});
