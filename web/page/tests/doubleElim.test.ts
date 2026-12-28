// A double elimination as one drawing (src/platform/doubleElim.ts): the parts from the archive's two shapes of stages,
// and each bracket's places read from the results.
import { test } from "node:test";
import assert from "node:assert/strict";
import { doubleOf, laneOf, openColumn } from "../src/platform/doubleElim.ts";
import type { Match, Stage, TeamRef } from "../src/platform/tournamentTypes.ts";

const ref = (id: string): TeamRef => ({ id, name: id, tag: id, colour: "#3e9bf5" });
const m = (id: string, round: number, a: string | null, b: string | null, winner: "a" | "b" | null, label = "Round " + round): Match =>
  ({ id, stageId: "s", round, label, bestOf: 3, scoreLimit: 600, startsAt: null, state: winner ? "done" : "scheduled", a: a ? ref(a) : null, b: b ? ref(b) : null, placeholderA: a ? null : "Bye", placeholderB: b ? null : "Bye", seriesA: 0, seriesB: 0, winner, games: [] }) as unknown as Match;
const stage = (name: string, matches: Match[]): Stage => ({ id: name, kind: "bracket", name, state: "done", matches, standings: null, tieBreakNeeded: false }) as unknown as Stage;
const ids = (l: Match[]) => l.map((x) => x.id);

const W = [m("w1", 1, "a", "b", "a"), m("w2", 1, "c", "d", "a"), m("w3", 2, "a", "c", "a", "Winners final")];
const L = [m("l1", 1, "b", "d", "b", "Losers round"), m("l2", 2, "d", "c", "b", "Losers round")];

test("three stages: the final's own stage holds the finals, in order", () => {
  const f = [m("f2", 2, "a", "c", "a", "Second final"), m("f1", 1, "a", "c", "b", "Final")];
  const d = doubleOf({ stages: [stage("Winners bracket", W), stage("Final", f), stage("Losers bracket", L)] })!;
  assert.deepEqual([ids(d.winners), ids(d.losers), ids(d.finals)], [["w1", "w2", "w3"], ["l1", "l2"], ["f1", "f2"]]);
  assert.equal(d.stages.length, 3);
});

test("two stages: the final is the match of a side that lost in the bracket before; byes are left out", () => {
  const d = doubleOf({ stages: [stage("Losers bracket", L), stage("Bracket", [...W, { ...m("bye", 1, "e", null, "a"), state: "walkover" } as Match, m("f", 4, "a", "c", "b", "4th Round")])] })!;
  assert.deepEqual([ids(d.winners), ids(d.finals)], [["w1", "w2", "w3"], ["f"]]);
});

test("one bracket, or no final yet: not a double elimination's drawing", () => {
  assert.equal(doubleOf({ stages: [stage("Bracket", W)] }), null);
  assert.equal(doubleOf({ stages: [stage("Losers bracket", L)] }), null);
  assert.equal(doubleOf({ stages: [stage("Winners bracket", W), stage("Losers bracket", L)] }), null);
});

test("a match stands in the middle of the ones it came from; a player who comes down needs no line", () => {
  const w = laneOf(W);
  assert.equal(w.rows, 2);
  assert.deepEqual(w.places.map((p) => [p.m.id, p.col, p.row]), [["w1", 0, 0.5], ["w2", 0, 1.5], ["w3", 1, 1]]);
  assert.deepEqual(w.links.map((x) => x.from.m.id + ">" + x.to.m.id), ["w1>w3", "w2>w3"]);
  const l = laneOf(L);
  assert.equal(l.rows, 1);
  assert.deepEqual(l.places.map((p) => [p.m.id, p.col, p.row]), [["l1", 0, 0.5], ["l2", 1, 0.5]]);
});

test("side a's match stands over side b's, and no two matches of a round share a place", () => {
  const x = laneOf([m("p", 1, "c", "d", "a"), m("q", 1, "a", "b", "a"), m("r", 1, "e", "f", "a"), m("s", 2, "a", "c", "a"), m("t", 3, "a", "e", "a")]);
  assert.deepEqual(x.places.filter((p) => p.col === 0).map((p) => p.m.id), ["q", "p", "r"]);
  const seen = new Set(x.places.map((p) => p.col + ":" + p.row));
  assert.equal(seen.size, 5);
  assert.deepEqual(x.links.find((k) => k.from.m.id === "r"), { from: x.places.find((p) => p.m.id === "r"), to: x.places.find((p) => p.m.id === "t") });
});

test("a phone opens on the first round still to end, else on the last", () => {
  assert.equal(openColumn(laneOf(W)), 1);
  assert.equal(openColumn(laneOf([W[0], m("w2", 1, "c", "d", null), W[2]])), 0);
});
