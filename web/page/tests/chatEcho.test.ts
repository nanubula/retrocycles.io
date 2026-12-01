// a sty+ct room's console copy of the player's own /msg (chat/sort.ts sortEcho): the whisper sent
import test from "node:test";
import assert from "node:assert/strict";
import { sortEcho } from "../src/chat/sort.ts";
import type { AaPlayer } from "../src/aa/types.ts";

const player = (id: number, name: string, local: boolean, bot = false) => ({ id, name, local, bot }) as unknown as AaPlayer;
const players = [player(1, "Gdb", true), player(2, "Nanu", false), player(3, "Zed", true, true)];

test("the player's own /msg printed to the console is a whisper sent, to the other player", () => {
  const e = sortEcho("0xff0000Gdb0xffff7f --> 0x00ff00Nanu0xffff7f: psst\n", players, 5);
  assert.ok(e);
  assert.equal(e.kind, "whisper");
  assert.equal(e.from?.local, true);
  assert.equal(e.to, "Nanu");
  assert.equal(e.toYou, false);
  assert.equal(e.text, "psst");
  assert.equal(e.at, 5);
});

test("someone else's /msg, team chat, a bot's line and other lines are no echo", () => {
  assert.equal(sortEcho("Nanu --> Gdb: hi", players, 0), null);
  assert.equal(sortEcho("Gdb --> Teammates: go", players, 0), null);
  assert.equal(sortEcho("Zed --> Nanu: hi", players, 0), null);
  assert.equal(sortEcho("Gdb: hi --> there: x", players, 0), null);
  assert.equal(sortEcho("Gdb --> Nanu: hi", [], 0), null);
});
