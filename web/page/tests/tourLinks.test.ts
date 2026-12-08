// Tournament replay addresses: a shared moment may name a player the camera follows.
import { test } from "node:test";
import assert from "node:assert/strict";
import { tourHashOf, watchHash } from "../src/platform/tourHash.ts";

const at = (hash: string) => tourHashOf(hash);

test("a moment without a player", () => {
  assert.deepEqual(at("#watch-abc-123/1.8/173"), { kind: "replay", matchId: "abc-123", rec: 1, round: 8, at: { round: 8, t: 173 } });
});

test("a moment that names a player to follow", () => {
  assert.deepEqual(at("#watch-abc-123/0.4/190/Nanu"), { kind: "replay", matchId: "abc-123", rec: 0, round: 4, at: { round: 4, t: 190, follow: "Nanu" } });
});

test("an encoded name is decoded", () => {
  const v = at("#watch-abc/0.1/34/Jennifer%20Lopez");
  assert.equal(v?.kind === "replay" ? v.at?.follow : null, "Jennifer Lopez");
});

test("a broken escape keeps the moment and drops the player", () => {
  const v = at("#watch-abc/0.1/34/%E0%A4%A");
  assert.ok(v?.kind === "replay");
  assert.deepEqual(v.kind === "replay" ? v.at : null, { round: 1, t: 34 });
});

test("a moment's hash reads back the same", () => {
  for (const a of [{ round: 4, t: 190 }, { round: 4, t: 190, follow: "Jennifer Lopez" }, { round: 0, t: 0, follow: "a/b%c" }]) {
    const back = tourHashOf(watchHash("m-1", 2, a));
    assert.deepEqual(back, { kind: "replay", matchId: "m-1", rec: 2, round: a.round, at: a });
  }
});

test("the whole replay and the match view are unchanged", () => {
  assert.deepEqual(at("#watch-abc"), { kind: "replay", matchId: "abc", rec: -1, round: 0 });
  assert.deepEqual(at("#match-abc"), { kind: "match", matchId: "abc" });
});
