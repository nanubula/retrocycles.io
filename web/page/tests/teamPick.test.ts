// A team change the player asked for (src/teamPick.ts): what the player's teams and the server's lines say about it.
import { test } from "node:test";
import assert from "node:assert/strict";
import { pickByLine, pickByTeams, pickOf, teamGame } from "../src/teamPick.ts";
import type { AaTeam } from "../src/aa/types.ts";

const team = (id: number, name: string, players: number, extra: Partial<AaTeam> = {}): AaTeam => ({
  id, name, coloredName: name, color: [4, 8, 15], players, humans: players, joinable: true, current: false, next: false, ...extra
});
const BLUE = team(7, "Team blue", 3);
const GOLD = team(9, "0xffcc00Team gold", 2, { current: true, joinable: false });

test("the player's teams: on the team now, or from the next round", () => {
  const p = pickOf(BLUE, { teamId: 9, nextTeamId: 9 }, 0);
  assert.equal(pickByTeams(p, { teamId: 9, nextTeamId: 9 }), null);
  assert.equal(pickByTeams(p, { teamId: 9, nextTeamId: 7 }), "next");
  assert.equal(pickByTeams(p, { teamId: 7, nextTeamId: 7 }), "now");
  assert.equal(pickByTeams(p, { teamId: 7, nextTeamId: null }), "now");
});

test("a new team: a team the player was not on", () => {
  const p = pickOf("new", { teamId: null, nextTeamId: null }, 0);
  assert.equal(pickByTeams(p, { teamId: null, nextTeamId: null }), null);
  assert.equal(pickByTeams(p, { teamId: null, nextTeamId: 12 }), "next");
  assert.equal(pickByTeams(p, { teamId: 12, nextTeamId: 12 }), "now");
});

test("the server's lines, its own words without colour codes", () => {
  const p = pickOf(BLUE, { teamId: 9, nextTeamId: 9 }, 0);
  const me = "0x00ff00Tove";
  assert.deepEqual(pickByLine(p, "Tove wants to play for 0x4488ffTeam blue on the next respawn.", me), { state: "next" });
  assert.deepEqual(pickByLine(p, "Tove still wants to play for Team blue, but isn't currently allowed to.", me), { state: "waiting" });
  assert.deepEqual(pickByLine(p, "Tove cannot currently join Team blue.", me), { state: "refused" });
  assert.deepEqual(pickByLine(p, "Tove 0x7f7fffswitches from Team gold to Team blue.", me), { state: "now" });
  assert.deepEqual(pickByLine(p, "Sorry, the administrator disabled team changes.", me), { state: "refused", reason: "Sorry, the administrator disabled team changes." });
  assert.equal(pickByLine(p, "Ann cannot currently join Team blue.", me), null); // another player
  assert.equal(pickByLine(p, "Tove cannot currently join Team gold.", me), null); // another team
  assert.equal(pickByLine(p, "Sorry, that name is taken.", me), null);
});

test("a new team the server does not allow", () => {
  const p = pickOf("new", { teamId: null, nextTeamId: null }, 0);
  assert.deepEqual(pickByLine(p, "Tove cannot currently create a new team.", "Tove"), { state: "refused" });
  assert.deepEqual(pickByLine(p, "Tove founded Team violet.", "Tove"), { state: "now" });
});

test("a team game has teams of more than one, or a team the player may join", () => {
  assert.equal(teamGame([BLUE, GOLD]), true);
  assert.equal(teamGame([team(1, "Tove", 1, { joinable: false, current: true }), team(2, "Ann", 1, { joinable: false })]), false); // deathmatch
  assert.equal(teamGame([team(1, "Team blue", 1, { current: true, joinable: false }), team(2, "Team gold", 1)]), true); // two of one, room on gold
  assert.equal(teamGame([BLUE]), false);
});
