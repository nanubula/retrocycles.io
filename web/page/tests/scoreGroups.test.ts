// The score table's groups (src/components/hudSides.ts scoreGroups, Scoreboard.tsx MatchView): a team is
// its id and its name, as a local game's team ids are all 0. `npm test` (node's runner, types stripped).
import { test } from "node:test";
import assert from "node:assert/strict";

const { scoreGroups, scoreNameColour } = await import("../src/components/hudSides.ts");
type AaPlayer = import("../src/aa/types.ts").AaPlayer;

const rider = (id: number, name: string, score: number, team: string | null, teamId: number | null, teamScore?: number): AaPlayer => ({
  id, name, coloredName: name, color: [15, 0, 0], score, team, teamId, teamScore, nextTeamId: null,
  ping: 0, local: false, alive: true, spectating: false, chatting: false, active: true
});

test("a local free for all: every id 0, every team named after its rider; one group, no heads", () => {
  const players = [rider(0, "Armagetron", 3, "Armagetron", 0, 3), rider(0, "Outlook", 1, "Outlook", 0, 1), rider(0, "Pelu4", 2, "Pelu4", 0, 2)];
  const groups = scoreGroups(players, new Map());
  assert.equal(groups.length, 1);
  assert.equal(groups[0].name, null);
  assert.deepEqual(groups[0].players.map((p) => p.name), ["Armagetron", "Pelu4", "Outlook"]);
});

test("a local team game: the ids are 0, the names part the teams", () => {
  const players = [
    rider(0, "a", 1, "Team blue", 0, 5),
    rider(0, "b", 2, "Team gold", 0, 7),
    rider(0, "c", 3, "Team blue", 0, 5),
    rider(0, "d", 4, "Team gold", 0, 7)
  ];
  const groups = scoreGroups(players, new Map([["0:Team gold", "#ffcc00"]]));
  assert.deepEqual(groups.map((g) => [g.name, g.score, g.color]), [["Team gold", 7, "#ffcc00"], ["Team blue", 5, "#ff0000"]]);
  assert.deepEqual(groups[0].players.map((p) => p.name), ["d", "b"]);
});

test("split: a player alone on a team has no head, placed by their own score among the teams", () => {
  const players = [
    rider(0, "Player 1", -2, "Player 1", 0, -2),
    rider(0, "Excel", 3, "AI team", 0, 3),
    rider(0, "Armagetron", 4, "Armagetron", 0, 9),
    rider(0, "Outlook", 0, "AI team", 0, 3)
  ];
  const groups = scoreGroups(players, new Map());
  assert.deepEqual(
    groups.map((g) => [g.name, g.score, g.players.map((p) => p.name)]),
    [[null, 4, ["Armagetron"]], ["AI team", 3, ["Excel", "Outlook"]], [null, -2, ["Player 1"]]]
  );
  // the names: in the AI team the team's colour, a player alone their own (as the swatch)
  const coloured = scoreGroups(players, new Map([["0:AI team", "#ffff33"]]));
  assert.deepEqual(
    coloured.flatMap((g) => g.players.map((p) => [p.name, scoreNameColour(g, p)])),
    [["Armagetron", "#ff0000"], ["Excel", "#ffff33"], ["Outlook", "#ffff33"], ["Player 1", "#ff0000"]]
  );
});

test("a free for all: every name in the player's own colour", () => {
  const players = [rider(0, "a", 2, "a", 0, 2), { ...rider(0, "b", 1, "b", 0, 1), color: [0, 15, 15] as [number, number, number] }];
  const [all] = scoreGroups(players, new Map());
  assert.deepEqual(all.players.map((p) => scoreNameColour(all, p)), ["#ff0000", "#00ffff"]);
});

// on no team now, but with one for the next round: joins at the next round
const joining = (p: AaPlayer): AaPlayer => ({ ...p, nextTeamId: 9 });

test("an online team game: split by team id; players joining at the next round stand alone", () => {
  const players = [rider(1, "a", 1, "Team blue", 7, 9), rider(2, "b", 2, "Team blue", 7, 9), joining(rider(3, "c", 5, null, null)), joining(rider(4, "d", 4, null, null))];
  const groups = scoreGroups(players, new Map());
  assert.deepEqual(groups.map((g) => [g.name, g.score, g.players.length]), [["Team blue", 9, 2], [null, 5, 1], [null, 4, 1]]);
});

test("not in the game: spectating, or on no team and none for the next round (a pickup's waiting players)", () => {
  const players = [
    rider(1, "a", 3, "Team blue", 7, 5),
    rider(2, "b", 2, "Team gold", 8, 4),
    rider(3, "waiting", 6, null, null),
    { ...rider(4, "spectator", 9, "Team gold", 8, 4), spectating: true },
    joining(rider(5, "joining", 0, null, null))
  ];
  const groups = scoreGroups(players, new Map(), true);
  assert.deepEqual(groups.flatMap((g) => g.players.map((p) => p.name)), ["a", "b", "joining"]);
});

test("a team game (a team takes more than one player): split while every team has one player, each with a head", () => {
  const players = [rider(1, "a", 4, "Team blue", 7, 4), rider(2, "b", 6, "Team gold", 8, 6), joining(rider(3, "c", 5, null, null))];
  const groups = scoreGroups(players, new Map([["7:Team blue", "#4477ff"]]), true);
  assert.deepEqual(
    groups.map((g) => [g.name, g.score, g.color, g.players.map((p) => p.name)]),
    [["Team gold", 6, "#ff0000", ["b"]], [null, 5, null, ["c"]], ["Team blue", 4, "#4477ff", ["a"]]]
  );
});

test("isTeamGame: a team that takes more than one player; a free for all and an older bundle are not", async () => {
  const { isTeamGame } = await import("../src/components/hudSides.ts");
  const team = (maxPlayers?: number) => ({ id: 1, name: "x", coloredName: "x", color: [15, 0, 0] as [number, number, number], players: 1, humans: 1, maxPlayers, joinable: false, current: false, next: false });
  assert.equal(isTeamGame([team(1), team(4)]), true);
  assert.equal(isTeamGame([team(1), team(1)]), false);
  assert.equal(isTeamGame([team(undefined)]), false);
  assert.equal(isTeamGame(undefined), false);
});

test("drawColor: the name takes the colour the cycle is drawn in, in a team too", () => {
  const players = [{ ...rider(1, "a", 2, "Team blue", 7, 9), drawColor: [40, 90, 210] as [number, number, number] }, rider(2, "b", 1, "Team blue", 7, 9)];
  const [g] = scoreGroups(players, new Map([["7:Team blue", "#4477ff"]]), true);
  assert.deepEqual(g.players.map((p) => scoreNameColour(g, p)), ["#285ad2", "#4477ff"]);
});
