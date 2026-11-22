// The tournament scoreboard (src/platform/tourBoard.ts): room teams to tournament sides (by name, by
// roster names, never a wrong label), the order for a player and for a spectator, the game on now,
// and the home score bar's featured match.
import { test } from "node:test";
import assert from "node:assert/strict";
import { featuredMatch, gameNow, liveScore, mapSides, orderBlocks, plainName, scoreBug, seedOrder, teamScoreOf, tourBoard, watchable, type BoardBlock } from "../src/platform/tourBoard.ts";
import type { AaPlayer } from "../src/aa/types.ts";
import type { Match, Stage, Team, TeamRef, TournamentDetail } from "../src/platform/tournamentTypes.ts";

function team(id: string, name: string, seed: number | null, roster: string[]): Team {
  return {
    id, name, tag: id.toUpperCase(), colour: "#3d7bff", seed, checkedIn: true, waiting: false, notFull: false, captainName: roster[0],
    roster: roster.map((n, i) => ({ id: id + i, name: n, role: "player", claimed: true, isCaptain: i === 0 }))
  };
}
const ref = (t: Team): TeamRef => ({ id: t.id, name: t.name, tag: t.tag, colour: t.colour });

const RED = team("red", "Redemption", 1, ["Vex", "Kestrel", "Morrow"]);
const PDM = team("pdm", "Paradigm", 2, ["Orbit", "Lumen", "Cask"]);

function final(extra: Partial<Match> = {}): Match {
  return {
    id: "f", stageId: "final", round: 1, label: "Final", bestOf: 3, scoreLimit: 100, startsAt: null, state: "live",
    a: ref(RED), b: ref(PDM), placeholderA: null, placeholderB: null, seriesA: 1, seriesB: 0, winner: null,
    games: [{ n: 1, scoreA: 100, scoreB: 86, state: "done", recordId: null }, { n: 2, scoreA: 40, scoreB: 52, state: "live", recordId: null }],
    ...extra
  };
}

function event(m: Match, teams: Team[] = [RED, PDM], state: TournamentDetail["state"] = "live"): TournamentDetail {
  const stage: Stage = { id: "final", kind: "bracket", name: "Final", state: "live", standings: null, matches: [m], tieBreakNeeded: false };
  return {
    slug: "ladle-184", series: "ladle", number: 184, name: "Ladle 184", kicker: "", mode: "fortress", state, startsAt: 0, checkInOpensAt: 0,
    checkInClosesAt: 0, timeZone: "UTC", teamCount: 2, maxTeams: 8, teamSize: { min: 5, target: 6, max: 10 }, formatLine: "",
    keyArtUrl: null, thumbUrl: null, champion: null, finalScore: null, rules: null, teams, freeAgents: [], stages: [stage], me: null, version: 1
  } as TournamentDetail;
}

let nextId = 1;
function player(name: string, teamId: number | null, team: string | null, score: number, extra: Partial<AaPlayer> = {}): AaPlayer {
  return { id: nextId++, name, coloredName: name, color: [15, 15, 15], score, team, teamId, nextTeamId: null, ping: 40, local: false, spectating: false, chatting: false, active: true, ...extra };
}

test("plainName drops colour codes, spaces and case", () => {
  assert.equal(plainName("0xff0000Redemption "), "redemption");
  assert.equal(plainName(null), "");
});

test("a room team named as a tournament team is that side, any case", () => {
  const sides = mapSides(
    [{ key: "1", name: "PARADIGM", players: [] }, { key: "2", name: "0x3d7bffRedemption", players: [] }],
    { name: "Redemption", roster: [] },
    { name: "Paradigm", roster: [] }
  );
  assert.equal(sides.get("1"), "b");
  assert.equal(sides.get("2"), "a");
});

test("else the side most of its roster names are on", () => {
  const sides = mapSides(
    [{ key: "1", name: "Team blue", players: ["vex", "Kestrel", "Lumen", "Stranger"] }, { key: "2", name: "Team gold", players: ["Orbit", "Cask"] }],
    { name: "Redemption", roster: RED.roster.map((r) => r.name) },
    { name: "Paradigm", roster: PDM.roster.map((r) => r.name) }
  );
  assert.equal(sides.get("1"), "a");
  assert.equal(sides.get("2"), "b");
});

test("no roster names, a tie, or two teams on one side: no side (never a wrong label)", () => {
  const a = { name: "Redemption", roster: ["Vex", "Kestrel"] };
  const b = { name: "Paradigm", roster: ["Orbit", "Lumen"] };
  const none = mapSides([{ key: "1", name: "Team blue", players: ["Nobody"] }, { key: "2", name: "Team gold", players: ["Vex", "Orbit"] }], a, b);
  assert.equal(none.get("1"), null);
  assert.equal(none.get("2"), null);
  const twice = mapSides([{ key: "1", name: "Team blue", players: ["Vex"] }, { key: "2", name: "Team gold", players: ["Kestrel"] }], a, b);
  assert.equal(twice.get("1"), null);
  assert.equal(twice.get("2"), null);
});

test("the player's own team is on top; the board shows the room's name where it has no side", () => {
  const players = [
    player("Vex", 1, "Team blue", 30),
    player("Kestrel", 1, "Team blue", 12),
    player("Orbit", 2, "Team gold", 20, { local: true }),
    player("Lumen", 2, "Team gold", 25),
    player("Watcher", null, null, 0, { spectating: true })
  ];
  const model = tourBoard(event(final()), "f", players, "player", "pdm")!;
  assert.deepEqual(model.blocks.map((b) => [b.name, b.side, b.score, b.series, b.mine]), [
    ["Paradigm", "b", 45, 0, true],
    ["Redemption", "a", 42, 1, false]
  ]);
  assert.deepEqual(model.blocks[0].players.map((p) => p.name), ["Lumen", "Orbit"]);
  assert.deepEqual(model.head, { event: "Ladle 184", stage: "Final", game: 2, bestOf: 3 });

  const strangers = [player("A", 1, "Team blue", 5, { local: true }), player("B", 2, "Team gold", 9)];
  const unmapped = tourBoard(event(final()), "f", strangers, "player", "pdm")!;
  assert.deepEqual(unmapped.blocks.map((b) => [b.name, b.side, b.series]), [["Team blue", null, null], ["Team gold", null, null]]);
});

test("without a local player in a team, the player's tournament side goes on top", () => {
  const players = [player("Vex", 1, "Redemption", 30), player("Orbit", 2, "Paradigm", 20)];
  const model = tourBoard(event(final()), "f", players, "player", "pdm")!;
  assert.deepEqual(model.blocks.map((b) => b.side), ["b", "a"]);
});

test("a spectator sees seed order, whoever leads and whatever the room's team order", () => {
  const players = [player("Orbit", 1, "Paradigm", 90), player("Vex", 2, "Redemption", 10)];
  const model = tourBoard(event(final()), "f", players, "spectator")!;
  assert.deepEqual(model.blocks.map((b) => b.name), ["Redemption", "Paradigm"]);
  const bug = scoreBug(model)!;
  assert.deepEqual([bug[0].name, bug[0].series, bug[0].score, bug[1].score, bug[1].series, bug[1].name], ["Redemption", 1, 10, 90, 0, "Paradigm"]);
  // seed 1 on side b: side b first
  const flipped = final({ a: ref(PDM), b: ref(RED), seriesA: 0, seriesB: 1 });
  assert.deepEqual(seedOrder(flipped, [RED, PDM]), ["b", "a"]);
  assert.deepEqual(tourBoard(event(flipped), "f", players, "spectator")!.blocks.map((b) => b.name), ["Redemption", "Paradigm"]);
});

test("teams without a side follow the sided ones in the game's team order", () => {
  const block = (key: string, side: "a" | "b" | null, score: number): BoardBlock => ({ key, side, team: null, name: key, score, series: null, players: [], mine: false });
  const order = orderBlocks([block("3", null, 50), block("2", null, 90), block("1", "b", 0)], "spectator", final(), [RED, PDM], null);
  assert.deepEqual(order.map((b) => b.key), ["1", "2", "3"]);
});

test("a best of 1 has no series and no game number; the game on now in a best of 3", () => {
  const rr = final({ bestOf: 1, label: "Round 2", games: [{ n: 1, scoreA: 10, scoreB: 4, state: "live", recordId: null }] });
  const model = tourBoard(event(rr), "f", [player("Vex", 1, "Redemption", 3), player("Orbit", 2, "Paradigm", 1)], "spectator")!;
  assert.equal(model.head.game, null);
  assert.deepEqual(model.blocks.map((b) => b.series), [null, null]);
  assert.equal(gameNow(final({ games: [{ n: 1, scoreA: 100, scoreB: 3, state: "done", recordId: null }] })), 2);
  assert.equal(gameNow(final({ games: [{ n: 1, scoreA: 100, scoreB: 3, state: "done", recordId: null }, { n: 2, scoreA: 100, scoreB: 3, state: "done", recordId: null }, { n: 3, scoreA: 100, scoreB: 3, state: "done", recordId: null }] })), 3);
  assert.equal(gameNow(final({ games: [{ n: 1, scoreA: 30, scoreB: 33, state: "interrupted", recordId: null }] })), 1);
  assert.equal(tourBoard(event(final()), "nope", [], "player"), null);
});

test("the home bar features the live final, else a live match; its score is the game on now", () => {
  const e = event(final());
  const f = featuredMatch(e)!;
  assert.equal(f.match.id, "f");
  assert.equal(f.stage, "Final");
  assert.deepEqual(liveScore(f.match), [40, 52]);
  assert.equal(featuredMatch(event(final({ state: "scheduled" }))), null);
  assert.equal(featuredMatch(event(final(), [RED, PDM], "check_in")), null);
  const rr: Stage = { id: "rr", kind: "round_robin", name: "Round robin", state: "live", standings: [], tieBreakNeeded: false, matches: [final({ id: "r1", stageId: "rr", label: "Round 1", bestOf: 1 })] };
  const both = event(final({ state: "scheduled" }));
  both.stages = [rr, ...both.stages];
  assert.equal(featuredMatch(both)!.match.id, "r1");
  assert.equal(featuredMatch(both)!.stage, "Round robin");
});

test("the home bar features my own match first while it is live or ready", () => {
  const rr: Stage = {
    id: "rr", kind: "round_robin", name: "Round robin", state: "live", standings: [], tieBreakNeeded: false,
    matches: [final({ id: "r1", stageId: "rr", label: "Round 1", bestOf: 1 }), final({ id: "r2", stageId: "rr", label: "Round 1", bestOf: 1, state: "ready" })]
  };
  const e = event(final({ state: "scheduled" }));
  e.stages = [rr, ...e.stages];
  assert.equal(featuredMatch(e, "r2")!.match.id, "r2");
  assert.equal(featuredMatch(e, "f")!.match.id, "r1"); // my match not on yet: the live one
  assert.equal(featuredMatch(e, null)!.match.id, "r1");
});

test("a team's board score is the room's team score (Fortress gives most points to the team), else its players' sum", () => {
  const p = (score: number, teamScore?: number | null) => ({ score, teamScore }) as unknown as AaPlayer;
  assert.equal(teamScoreOf([p(0, 12), p(0, 12), p(2, 12)]), 12);
  assert.equal(teamScoreOf([p(3), p(4)]), 7); // a client built before teamScore
  assert.equal(teamScoreOf([p(1, null), p(2, null)]), 3);
  assert.equal(teamScoreOf([]), 0);
});

test("a match can be watched while its room is up: live or ready, with both teams", () => {
  assert.equal(watchable(final({ state: "live" })), true);
  assert.equal(watchable(final({ state: "ready" })), true); // the room open before its first game
  assert.equal(watchable(final({ state: "scheduled" })), false);
  assert.equal(watchable(final({ state: "done" })), false);
  assert.equal(watchable(final({ state: "live", b: null })), false);
});
