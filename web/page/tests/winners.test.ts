// The winners message (src/platform/winners.ts): the 72 hour window, once per visitor, and the
// home corner's order ("Your match" first, then a duel, then the winners).
import { test } from "node:test";
import assert from "node:assert/strict";
import { WINNERS_WINDOW, endOf, homeCorner, markSeen, parseSeen, winnersCandidate, winnersOf } from "../src/platform/winners.ts";
import type { Match, Team, TeamRef, TournamentDetail, TournamentList, TournamentSummary } from "../src/platform/tournamentTypes.ts";

const H = 3600;
const START = 1_800_000_000;
const RED: TeamRef = { id: "red", name: "Redemption", tag: "RDM", colour: "#e8453c" };
const PDM: TeamRef = { id: "pdm", name: "Paradigm", tag: "PDM", colour: "#3d7bff" };

function summary(extra: Partial<TournamentSummary> = {}): TournamentSummary {
  return {
    slug: "ladle-183",
    series: "ladle",
    number: 183,
    name: "Ladle 183",
    kicker: "Monthly Fortress Tournament",
    mode: "fortress",
    state: "finished",
    startsAt: START,
    checkInOpensAt: START - 2 * H,
    checkInClosesAt: START - 600,
    timeZone: "America/New_York",
    teamCount: 2,
    maxTeams: 8,
    teamSize: { min: 5, target: 6, max: 10 },
    formatLine: "Round robin + best of 3 final",
    keyArtUrl: null,
    thumbUrl: null,
    champion: RED,
    finalScore: "2-1",
    ...extra
  };
}

// Redemption on side b of the final: 62-104, 100-86, 100-56 for Redemption
function final(): Match {
  return {
    id: "f",
    stageId: "ladle-183-final",
    round: 1,
    label: "Final",
    bestOf: 3,
    scoreLimit: 100,
    startsAt: START + 3 * H,
    state: "done",
    a: PDM,
    b: RED,
    placeholderA: null,
    placeholderB: null,
    seriesA: 1,
    seriesB: 2,
    winner: "b",
    games: [
      { n: 1, scoreA: 104, scoreB: 62, state: "done", recordId: null },
      { n: 2, scoreA: 86, scoreB: 100, state: "done", recordId: "rec-2" },
      { n: 3, scoreA: 56, scoreB: 100, state: "done", recordId: "rec-3" }
    ]
  };
}

const team: Team = {
  ...RED,
  seed: 1,
  checkedIn: true,
  waiting: false,
  notFull: false,
  captainName: "Vex",
  roster: [
    { id: "r0", name: "Vex", role: "player", claimed: true, isCaptain: true },
    { id: "r6", name: "Ashby", role: "sub", claimed: true, isCaptain: false },
    { id: "r1", name: "Kestrel", role: "player", claimed: true, isCaptain: false }
  ]
};

function detail(extra: Partial<TournamentDetail> = {}): TournamentDetail {
  return {
    ...summary(),
    rules: null,
    teams: [team],
    freeAgents: [],
    stages: [{ id: "ladle-183-final", kind: "bracket", name: "Final", state: "done", standings: null, matches: [final()], tieBreakNeeded: false }],
    me: null,
    version: 1,
    ...extra
  };
}

const list = (...past: TournamentSummary[]): TournamentList => ({ featured: null, live: [], upcoming: [], past });

test("the end: finishedAt, else the final's start, else the event's", () => {
  assert.equal(endOf(detail({ finishedAt: START + 5 * H })), START + 5 * H);
  assert.equal(endOf(detail()), START + 3 * H);
  assert.equal(endOf(summary()), START);
});

test("72 hours after the final, then gone", () => {
  const end = START + 3 * H;
  assert.ok(winnersOf(detail(), end + 60));
  assert.ok(winnersOf(detail(), end + WINNERS_WINDOW - 1));
  assert.equal(winnersOf(detail(), end + WINNERS_WINDOW), null);
  // with finishedAt the window follows it
  assert.ok(winnersOf(detail({ finishedAt: START + 10 * H }), START + 10 * H + WINNERS_WINDOW - 1));
  assert.equal(winnersOf(detail({ finishedAt: START + 10 * H }), START + 10 * H + WINNERS_WINDOW), null);
});

test("only a finished event with a champion", () => {
  assert.equal(winnersOf(detail({ state: "live" }), START + 4 * H), null);
  assert.equal(winnersOf(detail({ champion: null }), START + 4 * H), null);
});

test("the champion's scores first, the roster with subs last, the first recording", () => {
  const w = winnersOf(detail(), START + 4 * H)!;
  assert.deepEqual(w.series, [2, 1]);
  assert.deepEqual(w.games, [[62, 104], [100, 86], [100, 56]]);
  assert.equal(w.opponent?.id, "pdm");
  assert.deepEqual(w.roster.map((r) => r.name), ["Vex", "Kestrel", "Ashby"]);
  assert.equal(w.recordId, "rec-2");
  assert.equal(w.finalTab, "ladle-183-final");
  assert.equal(w.until, START + 3 * H + WINNERS_WINDOW);
});

test("the list's candidate: the newest past event inside its window, not seen", () => {
  const now = START + 20 * H;
  assert.equal(winnersCandidate(list(summary()), now, []), "ladle-183");
  // no finishedAt: the event's start plus its length plus the window
  assert.equal(winnersCandidate(list(summary()), START + WINNERS_WINDOW + 11 * H, []), "ladle-183");
  assert.equal(winnersCandidate(list(summary()), START + WINNERS_WINDOW + 13 * H, []), null);
  // with finishedAt, exact
  assert.equal(winnersCandidate(list(summary({ finishedAt: START + 4 * H })), START + 4 * H + WINNERS_WINDOW, []), null);
  // seen on this browser: never again
  assert.equal(winnersCandidate(list(summary()), now, ["ladle-183"]), null);
  // only the newest: an older one is not shown in its place
  assert.equal(winnersCandidate(list(summary({ slug: "ladle-184", champion: null, state: "cancelled" }), summary()), now, []), "ladle-183");
  assert.equal(winnersCandidate(list(summary({ slug: "ladle-184", startsAt: START - 1000 * H }), summary()), now, []), null);
  assert.equal(winnersCandidate(null, now, []), null);
});

test("once per visitor: the seen list", () => {
  assert.deepEqual(parseSeen(null), []);
  assert.deepEqual(parseSeen("not json"), []);
  assert.deepEqual(parseSeen('["a", 3, "b"]'), ["a", "b"]);
  const seen = markSeen([], "ladle-183");
  assert.deepEqual(seen, ["ladle-183"]);
  assert.deepEqual(markSeen(seen, "ladle-183"), ["ladle-183"]);
  let many: string[] = [];
  for (let i = 0; i < 30; i++) many = markSeen(many, "e" + i);
  assert.equal(many.length, 20);
  assert.equal(many[19], "e29");
});

test("the home corner: Your match, then a duel, then the winners", () => {
  assert.equal(homeCorner(true, true, true), "match");
  assert.equal(homeCorner(true, false, true), "match");
  assert.equal(homeCorner(false, true, true), "duel");
  assert.equal(homeCorner(false, false, true), "winners");
  assert.equal(homeCorner(false, false, false), null);
});
