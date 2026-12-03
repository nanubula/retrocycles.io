// The clip key on a pickup server (src/platform/clipsModel.ts pickupServerMode, clipPress, pickupAtPress): the platform
// keeps the pickup matches, so a press keeps a draft that finds its match and round in Replays once the match is in.
// `npm test` (node's runner, types stripped).
import { test } from "node:test";
import assert from "node:assert/strict";

(globalThis as { localStorage?: unknown }).localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };

const { clipPress, pickupAtPress, pickupServerMode, readDrafts } = await import("../src/platform/clipsModel.ts");
type PickupMatch = import("../src/platform/pickupModel.ts").PickupMatch;

test("a pickup server's mode by its name; other servers none", () => {
  assert.equal(pickupServerMode("- The Grid | discord #pickup | Fort | NJ -"), "fort");
  assert.equal(pickupServerMode("- The Grid | discord #pickup | SBT | Deli's UK -"), "sbt");
  assert.equal(pickupServerMode("- The Grid | discord #pickup | 4 Team Fort | NY - "), "fort");
  assert.equal(pickupServerMode("The Grid | discord #pickup | TST | ATL"), "tst");
  assert.equal(pickupServerMode("- The Grid | discord #pickup | 2s | RCL NY -"), null);
  assert.equal(pickupServerMode("Chicago Sumobar"), null);
});

const place = { serverId: null, server: "The Grid | discord #pickup | Fort | NJ", address: "udp://x", self: "Jam", follow: null };
const facts = { now: 1_000_000, gt: 40, room: false, device: false, seconds: 15, ended: null, offBefore: false };

test("a press on a pickup server with the device's recording off: kept, as a pickup draft", () => {
  const { say, draft } = clipPress({ ...facts, pickup: "fort" }, place);
  assert.equal(say.kind, "kept");
  assert.equal(say.kind === "kept" && say.pickup, true);
  assert.equal(draft?.kind, "pickup");
  assert.equal(draft?.mode, "fort");
  // the stored list keeps its kind and mode
  const back = readDrafts([{ id: "a", ...draft }], 1_000_000);
  assert.equal(back[0].kind, "pickup");
  assert.equal(back[0].mode, "fort");
});

test("this device recording too: its own copy, at once", () => {
  const { draft } = clipPress({ ...facts, pickup: "fort", device: true, recordSince: 0 }, place);
  assert.equal(draft?.kind, "device");
});

test("no pickup server, no recording: not recorded, as before", () => {
  assert.equal(clipPress({ ...facts, pickup: null }, place).say.kind, "off");
});

const match = (id: string, mode: string, from: number, to: number, players: string[]): PickupMatch => ({
  id, room: "Pickup " + mode.toUpperCase(), mode, startedAt: from, endedAt: to, rounds: 3, source: "log", pack: null,
  teams: [{ name: "Team gold", score: 1, won: true, players }]
});

test("the draft's match: its mode, at the press, with the player in it", () => {
  const at = 5000 * 1000;
  const list = [
    match("1", "tst", 4000, 6000, ["Jam"]),
    match("2", "fort", 4000, 6000, ["Other"]),
    match("3", "fort", 4500, 5500, ["0xff8800Jam"]),
    match("4", "fort", 6000, 7000, ["Jam"])
  ];
  assert.equal(pickupAtPress(list, at, "fort", "Jam"), 2);
  assert.equal(pickupAtPress(list, at, "fort", "Nobody"), -1);
  assert.equal(pickupAtPress(list, 9000 * 1000, "fort", "Jam"), -1);
});
