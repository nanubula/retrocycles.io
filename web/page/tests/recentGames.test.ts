// Recent games: the room's sessions and the device's in one list, a game in both
// shown once, the mode words, a round's place (src/platform/recentModel.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { PICKUP_GAP_S, deviceRoundOf, mergeSessions, nameKey, placeOf, recentRows, roundResult, sameGame, serverMatches, serverModeOf, heldCount, type MinePickup, type ServerRound, type ServerSession } from "../src/platform/recentModel.ts";
import type { LocalSession } from "../src/platform/localGamesModel.ts";
import type { PickupMatch } from "../src/platform/pickupModel.ts";

const T0 = 1_800_000_000; // seconds

function srv(id: number, over: Partial<ServerSession> = {}): ServerSession {
  return { id, serverId: "qp1", server: "Quick Play New York", source: "official", mode: "qp-ffa", map: null, startedAt: T0, endedAt: T0 + 1200, rounds: 8, score: 5, ...over };
}

function loc(id: string, startS: number, endS: number, server = "Quick Play New York"): LocalSession {
  return { id, server, address: "wss://x/1", mode: "deathmatch", startedAt: startS * 1000, endedAt: endS * 1000, self: "Me", rounds: [], chat: [], keep: false, size: 100 };
}

test("serverModeOf names the platform's modes in the page's words, and nothing else", () => {
  assert.equal(serverModeOf("qp-ffa"), "deathmatch");
  assert.equal(serverModeOf("qp-test"), "deathmatch");
  assert.equal(serverModeOf("qp-fort"), "fortress");
  assert.equal(serverModeOf("private-sumo"), "1v1");
  assert.equal(serverModeOf("sumo"), "sumo");
  assert.equal(serverModeOf("battle"), null);
  assert.equal(serverModeOf(null), null);
});

test("nameKey drops colour codes, case and extra spaces", () => {
  assert.equal(nameKey("0xffcc00Fortress  0xffffffUS "), "fortress us");
});

test("a device session that overlaps a room's session with the same name is the same game", () => {
  assert.equal(sameGame(srv(1), loc("a", T0 + 30, T0 + 1100)), true);
  // the names differ, but it covers most of the shorter one
  assert.equal(sameGame(srv(1), loc("b", T0 + 30, T0 + 1100, "Some Other Name")), true);
  // a short overlap with another name: not the same
  assert.equal(sameGame(srv(1), loc("c", T0 + 1150, T0 + 3000, "Some Other Name")), false);
  // no overlap at all
  assert.equal(sameGame(srv(1), loc("d", T0 + 2000, T0 + 2600)), false);
});

test("mergeSessions lists each game once, the room's copy first in its place, newest first", () => {
  const server = [srv(1), srv(2, { startedAt: T0 - 7200, endedAt: T0 - 6000, server: "Fortress US", mode: "qp-fort" })];
  const local = [loc("same", T0 + 10, T0 + 1190), loc("other", T0 - 3600, T0 - 3000, "Snake Survival"), loc("newest", T0 + 5000, T0 + 5600, "Snake Survival")];
  const list = mergeSessions(server, local);
  assert.deepEqual(
    list.map((e) => e.key),
    ["local-newest", "server-1", "local-other", "server-2"]
  );
  const first = list[1];
  assert.equal(first.kind === "server" && first.local?.id, "same");
  assert.equal(heldCount(list), 1);
});

test("mergeSessions with no room's games is the device's list", () => {
  const list = mergeSessions([], [loc("a", T0, T0 + 60), loc("b", T0 + 100, T0 + 160)]);
  assert.deepEqual(
    list.map((e) => e.key),
    ["local-b", "local-a"]
  );
});

test("placeOf is the player's place by score, ties sharing it", () => {
  const round = (scores: [number | null, boolean][]): ServerRound => ({
    id: 1,
    serial: 1,
    match: 1,
    round: 1,
    mode: null,
    map: null,
    startedAt: 0,
    endedAt: 60,
    score: null,
    players: scores.map(([score, you], i) => ({ name: "p" + i, team: null, score, you }))
  });
  assert.deepEqual(placeOf(round([[9, false], [5, true], [5, false], [1, false]])), { place: 2, of: 4 });
  assert.deepEqual(placeOf(round([[9, true], [5, false]])), { place: 1, of: 2 });
  assert.equal(placeOf(round([[null, true], [5, false]])), null);
  assert.equal(placeOf(round([[3, true]])), null);
});

test("roundResult says the room's winner, and the place only when the room names none", () => {
  const base: ServerRound = {
    id: 1, serial: 1, match: 1, round: 1, mode: null, map: null, startedAt: 0, endedAt: 60, score: 3,
    players: [{ name: "Nova", team: "Nova", score: 9, you: false }, { name: "Me", team: "Me", score: 3, you: true }]
  };
  assert.deepEqual(roundResult({ ...base, winner: "Me", won: true }), { kind: "you" });
  assert.deepEqual(roundResult({ ...base, winner: "Nova", won: false }), { kind: "team", team: "Nova" });
  assert.deepEqual(roundResult({ ...base, winner: null, won: false }), { kind: "place", place: 2, of: 2 }); // nobody won
  assert.deepEqual(roundResult(base), { kind: "place", place: 2, of: 2 }); // a room from before the winner
  assert.equal(roundResult({ ...base, players: [base.players[1]] }), null);
});

test("mergeSessions puts the player's pickup matches in the list by their start", () => {
  const m: PickupMatch = { id: "7", room: "Pickup TST", mode: "tst", startedAt: T0 + 600, endedAt: T0 + 900, rounds: 3, teams: [], source: "recorded", pack: null };
  const list = mergeSessions([srv(1)], [loc("x", T0 + 2000, T0 + 2600)], [{ m, team: "Team gold", won: true }]);
  assert.deepEqual(list.map((e) => e.key), ["local-x", "pickup-7", "server-1"]);
  // a pickup match never holds a device session (its rounds are not the device's)
  assert.equal(mergeSessions([], [loc("y", T0 + 610, T0 + 890)], [{ m, team: null, won: false }]).length, 2);
});

const pick = (id: string, start: number, end: number, room = "Fortress Pickup US", mode = "fort"): MinePickup => ({ m: { id, room, mode, startedAt: start, endedAt: end, rounds: 4, teams: [], source: "recorded", pack: null } as PickupMatch, team: null, won: false });

test("pickup matches in a row in one room are one row, in the order played; another room, a longer pause or a game between ends it", () => {
  const list = [pick("a", T0, T0 + 900), pick("b", T0 + 1500, T0 + 2400), pick("c", T0 + 3000, T0 + 3900), pick("d", T0 + 4000, T0 + 4600, "Team Sumo Pickup", "tst"), pick("e", T0 + 4700, T0 + 5600), pick("f", T0 + 5600 + PICKUP_GAP_S + 1, T0 + 9000)];
  const rows = recentRows(mergeSessions([], [], list));
  assert.deepEqual(rows.map((r) => r.key), ["pickup-f", "pickup-e", "pickup-d", "visit-a"]);
  const v = rows[3];
  assert.deepEqual(v.kind === "visit" && v.items.map((x) => x.p.m.id), ["a", "b", "c"]);
  // a game on this device between two of them
  const mixed = recentRows(mergeSessions([], [loc("x", T0 + 950, T0 + 1400, "Snake Survival")], list.slice(0, 2)));
  assert.deepEqual(mixed.map((r) => r.key), ["pickup-b", "local-x", "pickup-a"]);
});

test("a room's session is cut into its matches by the room's numbers; in Quick Play each round is one", () => {
  const r = (i: number, match: number | null, round: number | null, won: boolean | null = null): ServerRound => ({ id: i, serial: i, match, round, mode: null, map: null, startedAt: T0 + i * 100, endedAt: T0 + i * 100 + 90, score: i, won, players: [] });
  const fort = serverMatches([r(0, 4, 2, true), r(1, 4, 3, false), r(2, 5, 1, true), r(3, 1, 1)], "qp-fort");
  assert.deepEqual(fort.map((m) => [m.first, m.rounds, m.won, m.score]), [[0, 2, 1, 1], [2, 1, 1, 2], [3, 1, null, 3]]);
  // the room restarted into a match of the same number
  assert.equal(serverMatches([r(0, 1, 3), r(1, 1, 1)], "qp-fort").length, 2);
  assert.equal(serverMatches([r(0, 1, 1), r(1, 1, 2)], "qp-ffa").length, 2);
});

test("deviceRoundOf finds the device's own round, with its view, under a round of the same game", () => {
  const round = (serial: number, unixTime: number, hasView = true) => ({ serial, unixTime, map: "m", length: 60, winner: null, score: 0, team: null, spectating: false, players: 4, size: 100, hasView });
  const mine = { ...loc("a", T0 + 30, T0 + 1100), rounds: [round(3, T0 + 40), round(4, T0 + 120, false), round(5, T0 + 200)] };
  const elsewhere = { ...loc("b", T0 + 5000, T0 + 6000), rounds: [round(5, T0 + 200)] };
  assert.deepEqual(deviceRoundOf(srv(1), [elsewhere, mine], { serial: 5, unixTime: T0 + 200 }), { session: "a", serial: 5 });
  // no view kept, another serial, or another start: none
  assert.equal(deviceRoundOf(srv(1), [mine], { serial: 4, unixTime: T0 + 120 }), null);
  assert.equal(deviceRoundOf(srv(1), [mine], { serial: 6, unixTime: T0 + 200 }), null);
  assert.equal(deviceRoundOf(srv(1), [mine], { serial: 3, unixTime: T0 + 52 }), null);
  // a device session of another game
  assert.equal(deviceRoundOf(srv(1), [elsewhere], { serial: 5, unixTime: T0 + 200 }), null);
});
