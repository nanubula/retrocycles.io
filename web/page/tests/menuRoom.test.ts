// The Esc menu's room panel (src/menuRoom.ts): the players by team, and the columns that keep a big room on one screen.
import { test } from "node:test";
import assert from "node:assert/strict";
import { ROOM_HEAD_U, ROOM_ROW_U, roomColumns, roomGroups, roomRows } from "../src/menuRoom.ts";
import type { AaPlayer, AaTeam } from "../src/aa/types.ts";

const team = (id: number, name: string, players: number, extra: Partial<AaTeam> = {}): AaTeam => ({
  id, name, coloredName: name, color: [4, 8, 15], players, humans: players, joinable: true, current: false, next: false, ...extra
});
const player = (id: number, name: string, teamId: number | null, extra: Partial<AaPlayer> = {}): AaPlayer => ({
  id, name, coloredName: name, color: [15, 15, 15], score: 0, team: teamId === null ? null : "Team " + teamId, teamId, nextTeamId: teamId,
  ping: 40, local: false, spectating: false, chatting: false, active: true, ...extra
});

// a room of `teams` teams, four players each, the local player on team 2
function room(teams: number): { players: AaPlayer[]; teams: AaTeam[] } {
  const players: AaPlayer[] = [];
  for (let i = 0; i < teams * 4; i++) players.push(player(100 + i, "p" + String(i).padStart(2, "0"), (i % teams) + 1, { local: i === 1, bot: i === 4 }));
  return { players, teams: Array.from({ length: teams }, (_, k) => team(k + 1, "Team " + (k + 1), 4)) };
}

test("a team game: one group a team, the player's own first, people by name then bots, no team last", () => {
  const r = room(3);
  r.players.push(player(200, "watcher", null));
  const groups = roomGroups(r.players, r.teams);
  assert.deepEqual(groups.map((g) => g.team?.id), [2, 1, 3, null]);
  assert.equal(groups[0].team?.own, true);
  // team 2 holds p01 (you), p04 (a bot), p07, p10
  assert.deepEqual(groups[0].players.map((p) => p.name), ["p01", "p07", "p10", "p04"]);
  assert.equal(groups[3].players[0].name, "watcher");
});

test("not a team game: one group with no head", () => {
  const players = [player(1, "b", 1), player(2, "a", 2), player(3, "c", 3, { bot: true })];
  const groups = roomGroups(players, [team(1, "b", 1), team(2, "a", 1), team(3, "c", 1)]);
  assert.equal(groups.length, 1);
  assert.equal(groups[0].team, null);
  assert.deepEqual(groups[0].players.map((p) => p.name), ["a", "b", "c"]);
  assert.equal(roomRows(groups).length, 3);
});

test("with a team choice, an empty team is a row where it can be joined", () => {
  const r = room(2);
  const teams = [...r.teams, team(3, "Team 3", 0), team(4, "Team 4", 0, { joinable: false })];
  const ids = roomGroups(r.players, teams, true).map((g) => g.team?.id);
  assert.deepEqual(ids, [2, 1, 3]);
});

test("8 teams of 4 at 1280 x 720: on one screen, cut between teams", () => {
  const r = room(8);
  const rows = roomRows(roomGroups(r.players, r.teams));
  assert.equal(rows.length, 40);
  // what the menu has for its columns at 1280 x 720 (864u less the margins and the panel's head)
  const fit = 864 - 80 - 44 - 56;
  const cols = roomColumns(rows, fit, 3);
  assert.ok(cols.length >= 2 && cols.length <= 3);
  for (const col of cols) {
    assert.equal(col[0].kind, "head");
    const h = col.reduce((n, row) => n + (row.kind === "head" ? ROOM_HEAD_U : ROOM_ROW_U), 0);
    assert.ok(h <= fit, "column " + h + " fits " + fit);
  }
  assert.equal(cols.flat().length, 40);
});

test("the fewest columns that fit: a small room is one column", () => {
  const r = room(2);
  assert.equal(roomColumns(roomRows(roomGroups(r.players, r.teams)), 700, 3).length, 1);
});

test("too many for three columns: three, cut between players, never just after a head", () => {
  const players = Array.from({ length: 64 }, (_, i) => player(i + 1, "p" + i, (i % 2) + 1));
  const rows = roomRows(roomGroups(players, [team(1, "Team 1", 32), team(2, "Team 2", 32)]));
  const cols = roomColumns(rows, 300, 3);
  assert.equal(cols.length, 3);
  for (const col of cols) assert.notEqual(col[col.length - 1].kind, "head");
  assert.equal(cols.flat().length, rows.length);
});

test("one column at most (a phone): everything in it", () => {
  const r = room(8);
  const rows = roomRows(roomGroups(r.players, r.teams));
  assert.deepEqual(roomColumns(rows, 100, 1), [rows]);
});
