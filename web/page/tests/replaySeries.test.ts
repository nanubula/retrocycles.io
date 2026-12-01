// The replay viewer's games score (src/components/tournaments/history/replay/model.ts seriesOf): a best of
// counts games to win, a two-game match shows both its games.
import { test } from "node:test";
import assert from "node:assert/strict";
import { seriesOf, type RoundFacts, type Side } from "../src/components/tournaments/history/replay/model.ts";
import type { ReelItem } from "../src/platform/history.ts";

const item = (matchGame: number): ReelItem => ({ rec: 0, round: matchGame, n: matchGame, game: matchGame, fileUrl: null, partial: false, end: "match", role: "match", matchGame });
const facts = (a: number, b: number): RoundFacts =>
  ({ length: 60, start: 0, winner: (a > b ? "a" : "b") as Side, score: { a, b }, events: [], zones: [], bounds: null, colours: { a: null, b: null } }) as unknown as RoundFacts;

test("series: a two-game match counts both games, a side can win the two", () => {
  const reel = [item(1), item(2), item(3)];
  const f = new Map([[0, facts(100, 40)], [1, facts(100, 70)]]);
  // the third item stands for the next match's first game: both games of this one are done
  const s = seriesOf(2, reel.slice(0, 2), f, 1, null);
  assert.equal(s.need, 2);
  assert.deepEqual(s.wins, { a: 1, b: 0 }, "game 2 plays: game 1 counts");
  const atEnd = seriesOf(2, reel.slice(0, 2), f, 1, { atEnd: true } as never);
  assert.deepEqual(atEnd.wins, { a: 2, b: 0 }, "both games won by one side");
});

test("series: a best of 3 needs two", () => {
  const reel = [item(1), item(2), item(3)];
  const f = new Map([[0, facts(100, 40)], [1, facts(100, 70)]]);
  const s = seriesOf(3, reel, f, 2, null);
  assert.equal(s.need, 2);
  assert.deepEqual(s.wins, { a: 2, b: 0 });
  assert.equal(seriesOf(1, reel, f, 0, null).need, 1);
});
