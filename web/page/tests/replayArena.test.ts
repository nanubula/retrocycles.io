// A round the client built but cannot play: its record does not say the arena's size and its cycles drive outside
// the rim (replayState().wrongArena, API.md "Replays"). The viewer says so and does not play it
// (src/components/tournaments/history/replay/pure.ts cannotBuild).
import { test } from "node:test";
import assert from "node:assert/strict";
import { cannotBuild } from "../src/components/tournaments/history/replay/pure.ts";
import type { ReplayState } from "../src/aa/types.ts";

function state(over: Partial<ReplayState> = {}): ReplayState {
  return {
    time: 0, gameTime: 0, start: 0, length: 30, playing: true, speed: 1, loading: false, atEnd: false, ended: true, partial: false, next: false,
    winner: null, serial: 1, rounds: 0, unixTime: 1795329570, map: "Z-Man/fortress/for_old_clients-0.1.0.aamap.xml", follow: null, camera: "smart",
    alive: 0, players: [], teams: [], ...over
  };
}

test("a round the client cannot build is not played", () => {
  assert.equal(cannotBuild(state({ wrongArena: true })), true);
});

test("a round that plays, an older bundle without the field, and a round still loading are not refused", () => {
  assert.equal(cannotBuild(state()), false);
  assert.equal(cannotBuild(state({ wrongArena: false })), false);
  assert.equal(cannotBuild(state({ wrongArena: true, loading: true })), false);
  assert.equal(cannotBuild(null), false);
});
