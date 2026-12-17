// The game feed's victims (src/chat/sort.ts death / victim / fault, src/components/hudSides.ts
// downSide): who went down in an event line, and on which side. `npm test` (node's runner, types stripped).
import { test } from "node:test";
import assert from "node:assert/strict";

(globalThis as { localStorage?: unknown }).localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };

const { sortConsole } = await import("../src/chat/sort.ts");
const { colourOf, downSide, sidesOf, victimOf } = await import("../src/components/hudSides.ts");
type AaPlayer = import("../src/aa/types.ts").AaPlayer;

const rider = (id: number, name: string, team: string, local = false): AaPlayer => ({
  id, name, coloredName: name, color: [15, 0, 0], score: 0, team, teamId: team === "blue" ? 1 : 2, nextTeamId: null,
  ping: 0, local, alive: true, spectating: false, chatting: false, active: true
});

const players = [rider(1, "Me", "blue", true), rider(2, "Pal", "blue"), rider(3, "Foe", "red")];
const teams = [
  { id: 1, name: "blue", coloredName: "blue", color: [0, 0, 15] as [number, number, number], players: 2, humans: 2, joinable: false, current: true, next: false },
  { id: 2, name: "red", coloredName: "red", color: [15, 0, 0] as [number, number, number], players: 1, humans: 1, joinable: true, current: false, next: false }
];

test("a kill names its victim; a crash, a rim hit and a zone name the rider", () => {
  assert.equal(victimOf(sortConsole("Foe core dumped Pal for 1 point.", 0)!), "Pal");
  assert.equal(victimOf(sortConsole("Foe committed suicide.", 0)!), "Foe");
  assert.equal(victimOf(sortConsole("Pal lost 1 point for trying to escape from the game grid.", 0)!), "Pal");
  assert.equal(victimOf(sortConsole("Me exploded on a deathzone and lost 1 point.", 0)!), "Me");
  assert.equal(victimOf(sortConsole("Go (round 2 of 10)!", 0)!), null);
});

test("a teammate or the player down is the ally side; a rider of another team the enemy", () => {
  const s = sidesOf(players, teams);
  assert.equal(downSide(sortConsole("Foe core dumped Pal for 1 point.", 0)!, s), "ally");
  assert.equal(downSide(sortConsole("Me committed suicide.", 0)!, s), "me");
  assert.equal(downSide(sortConsole("Pal core dumped Foe for 1 point.", 0)!, s), "enemy");
  assert.equal(downSide(sortConsole("Nobody committed suicide.", 0)!, s), null);
});

test("a team of two takes the team's colour; a rider alone keeps their own", () => {
  const s = sidesOf(players, teams);
  assert.equal(s.teamColour.get("1:blue"), "#0000ff");
  assert.equal(s.teamColour.has("2:red"), false);
});

test("a rider with drawColor is named in their cycle's colour (their own blended with the team's)", () => {
  const s = sidesOf(players, teams);
  assert.equal(colourOf(s, { ...players[1], drawColor: [38, 38, 210] }), "#2626d2");
  assert.equal(colourOf(s, players[1]), "#0000ff");
  assert.equal(colourOf(s, players[2]), "#ff0000");
});
