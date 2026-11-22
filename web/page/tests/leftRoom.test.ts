// The room the player just left (src/platform/leftRoom.ts): the board's line loses the player's own names for a minute,
// and nothing else changes.
import { test } from "node:test";
import assert from "node:assert/strict";
import { LEFT_FRESH_MS, withoutLeft } from "../src/platform/leftRoom.ts";
import type { ServerEntry } from "../src/aa/types.ts";

const fort: ServerEntry = {
  name: "Fort ATL",
  url: "wss://rooms.example/signal/fort",
  description: "",
  lobby: { humans: 2, roster: [{ name: "Ana" }, { name: "Kim" }, { name: "Bot 1", bot: true }] }
} as ServerEntry;
const other: ServerEntry = { ...fort, url: "wss://rooms.example/signal/tst", lobby: { humans: 1, roster: [{ name: "Ana" }] } } as ServerEntry;

test("the room just left: the player's name out, one player fewer", () => {
  const out = withoutLeft([fort, other], { url: fort.url, names: ["0xff5588Ana"], at: 1000 }, 1000 + 5000);
  assert.deepEqual(out[0].lobby?.roster?.map((p) => p.name), ["Kim", "Bot 1"]);
  assert.equal(out[0].lobby?.humans, 1);
  // another server keeps a player of the same name
  assert.equal(out[1], other);
});

test("after a minute the board's own line again", () => {
  const list = [fort];
  assert.equal(withoutLeft(list, { url: fort.url, names: ["Ana"], at: 0 }, LEFT_FRESH_MS + 1), list);
});

test("no change: the same list", () => {
  const list = [fort];
  assert.equal(withoutLeft(list, null, 0), list);
  assert.equal(withoutLeft(list, { url: fort.url, names: ["Someone"], at: 0 }, 10), list);
  assert.equal(withoutLeft(list, { url: fort.url, names: [], at: 0 }, 10), list);
});

test("a bot of the same name stays, and humans never go under zero", () => {
  const odd = { ...fort, lobby: { humans: 0, roster: [{ name: "Ana" }, { name: "Ana", bot: true }] } } as ServerEntry;
  const out = withoutLeft([odd], { url: fort.url, names: ["ana"], at: 0 }, 1);
  assert.deepEqual(out[0].lobby?.roster, [{ name: "Ana", bot: true }]);
  assert.equal(out[0].lobby?.humans, 0);
});
