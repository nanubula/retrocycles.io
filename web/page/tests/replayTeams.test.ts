// The replay viewer with three teams or more (team sumo, sumobar pickups): every team with its colour
// and points, in the record's order, split between the two edges; two sides never come here
// (src/components/tournaments/history/replay/model.ts manyTeams, teamColumns).
import { test } from "node:test";
import assert from "node:assert/strict";
import { manyTeams, teamColumns } from "../src/components/tournaments/history/replay/pure.ts";
import type { Side } from "../src/components/tournaments/history/replay/model.ts";
import type { ReplayState } from "../src/aa/types.ts";

const cycle = (c: [number, number, number]) => "rgb(" + c.join(",") + ")";

function state(teams: { id: number; name: string; score: number }[], players: { id: number; team: number; color?: [number, number, number] }[]): ReplayState {
  return {
    teams,
    players: players.map((p) => ({ id: p.id, name: "p" + p.id, team: p.team, score: 0, alive: true, color: p.color ?? [1, 2, 3] }))
  } as unknown as ReplayState;
}

test("two teams are the two sides: no team list of their own", () => {
  const rs = state([{ id: 1, name: "Team blue", score: 3 }, { id: 2, name: "Team gold", score: 1 }], []);
  assert.equal(manyTeams(rs, new Map(), undefined, cycle), null);
  assert.equal(manyTeams(null, new Map(), undefined, cycle), null);
});

test("three teams or more: in id order, each with its players, colour and points", () => {
  const rs = state(
    [
      { id: 7, name: "0xff0000tobin", score: 40 },
      { id: 2, name: "Team ugly", score: 10 },
      { id: 4, name: "Team purple", score: 30 }
    ],
    [
      { id: 11, team: 7, color: [15, 0, 0] },
      { id: 12, team: 2 },
      { id: 10, team: 2 },
      { id: 13, team: 4 }
    ]
  );
  const many = manyTeams(rs, new Map(), new Map([[2, "#00ffff"]]), cycle)!;
  assert.deepEqual(
    many.map((x) => [x.id, x.name, x.short, x.score, x.colour]),
    [
      [2, "Team ugly", "ugly", 10, "#00ffff"], // the round file's colour
      [4, "Team purple", "purple", 30, "#9a6cf2"], // the word in its name
      [7, "tobin", "tobin", 40, "rgb(15,0,0)"] // its first player's cycle
    ]
  );
  assert.deepEqual(
    many[0].players.map((p) => p.id),
    [10, 12]
  );
});

test("a team on a side keeps the two-side view", () => {
  const rs = state(
    [
      { id: 1, name: "a", score: 0 },
      { id: 2, name: "b", score: 0 },
      { id: 3, name: "c", score: 0 }
    ],
    []
  );
  assert.equal(manyTeams(rs, new Map<number, Side>([[1, "a"]]), undefined, cycle), null);
});

test("teamColumns puts the first half at the left", () => {
  assert.deepEqual(teamColumns([1, 2, 3, 4]), [
    [1, 2],
    [3, 4]
  ]);
  assert.deepEqual(teamColumns([1, 2, 3, 4, 5, 6, 7]), [
    [1, 2, 3, 4],
    [5, 6, 7]
  ]);
});
