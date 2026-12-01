// What the desktop client held while its page was closed in a game: its clip marks become drafts as a press makes them,
// its rounds become recordRound events, and a hand-over that runs twice keeps each once (src/platform/heldModel.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { SEEN_MAX, heldMarkDraft, heldRoundEvent, readHeldMark, takeHeld } from "../src/platform/heldModel.ts";
import { clipPress } from "../src/platform/clipsModel.ts";

const game = { serverId: null, server: "0xff0000Sumo Bar", room: false, device: true, seconds: 20 };
const mark = (o: Record<string, unknown> = {}) => ({
  id: "m1",
  at: 1_800_000_000_000,
  gameTime: 75.5,
  recordSince: 10,
  recordUnix: 1_799_999_990,
  recordWhy: null,
  address: "203.0.113.5:4534",
  self: "0x00ff00me",
  follow: null,
  game,
  ...o
});
const strip = (s: string) => s.replace(/0x[0-9a-f]{6}/gi, "");

test("a mark on another server is a device draft of its round, as a press is", () => {
  const d = heldMarkDraft(readHeldMark(mark())!, strip);
  assert.deepEqual(d, {
    id: "m1",
    at: 1_800_000_000_000,
    gameTime: 75.5,
    round: 1_799_999_990,
    seconds: 20,
    kind: "device",
    serverId: null,
    server: "Sumo Bar",
    address: "203.0.113.5:4534",
    self: "me"
  });
});

test("a mark makes the same draft as a live press with the same facts", () => {
  const m = readHeldMark(mark({ follow: "them", game: { ...game, room: true, serverId: "qp1" } }))!;
  const live = clipPress(
    { now: m.at, gt: m.gameTime, room: true, device: true, seconds: 20, ended: null, recordSince: 10, recordUnix: m.recordUnix, recordWhy: null, offBefore: false },
    { serverId: "qp1", server: m.game.server, address: m.address, self: m.self, follow: "them" }
  );
  assert.deepEqual(heldMarkDraft(m), { id: "m1", ...live.draft });
  assert.equal(live.draft?.kind, "room");
  assert.equal(live.draft?.follow, "them");
});

test("a mark in the first seconds of a round is the end of the round before", () => {
  const ended = { unixTime: 1_799_999_800, start: -3, end: 140, at: 1_800_000_000_000 - 4000 };
  const d = heldMarkDraft(readHeldMark(mark({ gameTime: 1, recordSince: 0, ended }))!);
  assert.equal(d?.round, 1_799_999_800);
  assert.equal(d?.gameTime, 140);
  assert.equal(d?.kind, "device");
});

test("a mark with no round recorded then is no draft", () => {
  assert.equal(heldMarkDraft(readHeldMark(mark({ recordSince: null, recordUnix: null, recordWhy: "between" }))!), null);
  // a round too young: under a second recorded
  assert.equal(heldMarkDraft(readHeldMark(mark({ gameTime: 10.5 }))!), null);
});

test("marks of the wrong shape are left out", () => {
  assert.equal(readHeldMark(null), null);
  assert.equal(readHeldMark(mark({ id: "" })), null);
  assert.equal(readHeldMark(mark({ at: "now" })), null);
  assert.equal(readHeldMark(mark({ game: null })), null);
  assert.equal(readHeldMark(mark({ game: { ...game, seconds: 0 } })), null);
  // an odd field is dropped, the mark stays
  assert.equal(readHeldMark(mark({ recordWhy: "later", ended: { unixTime: 1 } }))?.recordWhy, null);
});

test("the hand-over makes each new mark a draft and lets the game drop every id it sent", () => {
  const msg = { rounds: ["r1799999800-3", "r1799999990-4"], marks: [mark({ id: "m2", at: 1_800_000_005_000, gameTime: 80 }), mark(), { id: "bad" }] };
  const first = takeHeld(msg, [], strip);
  assert.deepEqual(
    first.drafts.map((d) => d.id),
    ["m1", "m2"]
  );
  assert.deepEqual(first.taken, ["r1799999800-3", "r1799999990-4", "m2", "m1"]);
  assert.deepEqual(first.seen, first.taken);
  // the same again (a page that loaded again before the game heard it): no draft twice, and the game may still drop all
  const again = takeHeld(msg, first.seen, strip);
  assert.deepEqual(again.drafts, []);
  assert.deepEqual(again.taken, first.taken);
  assert.deepEqual(again.seen, first.seen);
});

test("the ids remembered stay at the newest SEEN_MAX", () => {
  const old = Array.from({ length: SEEN_MAX }, (_, i) => "old" + i);
  const r = takeHeld({ rounds: ["new"], marks: [] }, old);
  assert.equal(r.seen.length, SEEN_MAX);
  assert.equal(r.seen[SEEN_MAX - 1], "new");
  assert.equal(r.seen[0], "old1");
});

test("a held round is a recordRound event with the room's name, once", () => {
  const round = { serial: 3, unixTime: 1_799_999_800, server: "", address: "203.0.113.5:4534", bytes: "AAAA" };
  const e = heldRoundEvent({ id: "r1799999800-3", server: "Sumo Bar", round }, []);
  assert.deepEqual(e, { id: "r1799999800-3", round: { ...round, server: "Sumo Bar", held: true } });
  // the game's own name stays
  assert.equal(heldRoundEvent({ id: "x", server: "Sumo Bar", round: { ...round, server: "Other" } }, [])?.round.server, "Other");
  // taken before: not again
  assert.equal(heldRoundEvent({ id: "r1799999800-3", server: "Sumo Bar", round }, ["r1799999800-3"]), null);
  assert.equal(heldRoundEvent({ id: "r", round: null }, []), null);
});
