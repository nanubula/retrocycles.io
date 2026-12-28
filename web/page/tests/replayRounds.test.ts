import { test } from "node:test";
import assert from "node:assert/strict";
import { cutGroup, matchStarts, type ReelGroup } from "../src/components/tournaments/history/replay/rounds.ts";

const facts = (list: ([number, number] | null)[]) => new Map(list.flatMap((p, i) => (p ? [[i, { points: { start: p[0], end: p[1] } }] as const] : [])));

test("a visit's matches begin where the points begin again", () => {
  // the first two rounds end with no points: still the first match
  const f = facts([[0, 0], [0, 10], [10, 40], [40, 60], [0, 10], [10, 30], [30, 50], [50, 70]]);
  assert.deepEqual(matchStarts(8, f), [4]);
});

test("the points of three sumo matches (1v1 Sumo Tournament #3, the final) go back inside a match's first round", () => {
  const list = [[0, 90], [90, 180], [180, 1020], [1020, 90], [90, 150], [150, 1080], [1080, 90], [120, 180], [180, 1080]] as [number, number][];
  assert.deepEqual(matchStarts(9, facts(list)), [3, 6]);
  // the recording begins in such a round: that is its first match
  assert.deepEqual(matchStarts(6, facts([[900, 60], [60, 90], [90, 120], [120, 100], [100, 200], [200, 300]])), []);
});

test("a round not read yet cuts nothing, and the next one is compared with the last one read", () => {
  assert.deepEqual(matchStarts(8, facts([[0, 10], [10, 40], null, [0, 20], [20, 30], null, null, null])), [3]);
  assert.deepEqual(matchStarts(8, new Map()), []);
  assert.deepEqual(matchStarts(2, new Map([[0, {}], [1, {}]])), []);
});

test("points that begin again each round are no matches", () => {
  assert.deepEqual(matchStarts(6, facts([[0, 10], [0, 10], [0, 10], [0, 20], [0, 10], [0, 10]])), []);
});

test("a group is cut into its matches, no round lost", () => {
  const g = { key: "r0-1", role: null, label: "rounds", items: Array.from({ length: 7 }, (_, index) => ({ index, item: {} })) } as unknown as ReelGroup;
  const out = cutGroup(g, [3, 5], (n) => "Match " + n);
  assert.deepEqual(out.map((x) => [x.label, x.items.map((i) => i.index)]), [["Match 1", [0, 1, 2]], ["Match 2", [3, 4]], ["Match 3", [5, 6]]]);
  assert.deepEqual(cutGroup(g, [], () => ""), [g]);
});
