// The round's win in the replay feed: "being last active team" is a win as much as
// "holding the base", and a win known only from the record is put at the round's last event, where the feed can
// show it before the reel moves on (replay/model.ts eventsOfChat, withConsole).
import { test } from "node:test";
import assert from "node:assert/strict";
import { eventsOfChat, withConsole, type ReplayEvent, type Side } from "../src/components/tournaments/history/replay/model.ts";

const sides = new Map<number, Side>([[1, "a"], [2, "b"]]);
const teams = [{ id: 1, name: "Team gold" }, { id: 2, name: "Team blue" }];
const line = (t: number, text: string) => ({ session: 1, clock: t, round: 7, t, kind: "console", text });

test("the last active team's points are the round's win", () => {
  const out = eventsOfChat([line(40, "0xffff44Team gold0xRESETT was awarded 4 points for being last active team.")], 7, 0, [], sides, teams);
  assert.equal(out.length, 1);
  assert.equal(out[0].kind, "win");
  assert.equal(out[0].team, "a");
  assert.equal(out[0].points, 4);
});

test("holding the base is still the round's win", () => {
  const out = eventsOfChat([line(50, "Team blue was awarded 6 points for holding the base.")], 7, 0, [], sides, teams);
  assert.deepEqual(out.map((e) => [e.kind, e.team, e.points]), [["win", "b", 6]]);
});

test("a win known only from the record shows at the round's last event, not after its end", () => {
  const kill: ReplayEvent = { key: "k", t: 31.5, kind: "kill", actor: null, target: null, team: null, lost: null, x: null, y: null };
  const out = withConsole([kill], [], "a", 36);
  const win = out.find((e) => e.kind === "win");
  assert.ok(win);
  assert.equal(win.t, 31.5);
  assert.equal(win.team, "a");
});

test("with no event in the round, the record's win is at its end", () => {
  const out = withConsole([], [], "b", 20);
  assert.deepEqual(out.map((e) => [e.kind, e.t]), [["win", 20]]);
});
