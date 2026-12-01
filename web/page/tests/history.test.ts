// Tournament history: the record's years and titles, the search, the knockout's
// columns, the replay reel and its chat in step with the round's time (src/platform/history.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { asideRole, bracketColumns, chatLines, chatSpeaker, chatUpTo, clockText, gameName, gamesNotRecorded, initialsOf, nameKey, nextPlayable, recordingCuts, recordingGames, reelOf, searchRows, speedStep, startItem, titleCounts, yearGroups } from "../src/platform/history.ts";
import { toRuns } from "../src/chat/sort.ts";
import { finalMatchOf } from "../src/platform/tournamentRules.ts";
import type { HistoryEventRow, Match, ReplayRound, Stage, TeamRef, TournamentSummary } from "../src/platform/tournamentTypes.ts";

const ref = (id: string, name = id): TeamRef => ({ id, name, tag: id.toUpperCase(), colour: "#3e9bf5" });

function row(n: number, year: number, champion: string | null, runnerUp: string | null, replays = 0): HistoryEventRow {
  const event: TournamentSummary = {
    slug: "ladle-" + n,
    series: "ladle",
    number: n,
    name: "Ladle " + n,
    kicker: "",
    mode: "fortress",
    state: "finished",
    startsAt: Date.UTC(year, 5, 1, 12) / 1000,
    checkInOpensAt: 0,
    checkInClosesAt: 0,
    timeZone: "UTC",
    teamCount: 4,
    maxTeams: 4,
    teamSize: { min: 5, target: 6, max: 10 },
    formatLine: "Round robin + final",
    keyArtUrl: null,
    thumbUrl: null,
    champion: champion ? ref(champion.toLowerCase().replace(/\s/g, ""), champion) : null,
    finalScore: "2-1"
  };
  return { event, historical: true, dateDoubtful: false, runnerUp: runnerUp ? ref(runnerUp.toLowerCase(), runnerUp) : null, championSlug: champion ? champion.toLowerCase().replace(/\s/g, "-") : null, replayMatches: replays };
}

test("the record by year keeps a year with no event, newest first", () => {
  const rows = [row(5, 2019, "Copper Voles", "Tin Badgers"), row(4, 2018, "Ember Newts", "Copper Voles"), row(3, 2016, "Copper Voles", "Ember Newts")];
  const g = yearGroups(rows);
  assert.deepEqual(g.map((x) => [x.year, x.rows.length]), [[2019, 1], [2018, 1], [2017, 0], [2016, 1]]);
  assert.deepEqual(yearGroups(rows, false).map((x) => x.year), [2019, 2018, 2016]);
  assert.deepEqual(yearGroups([]), []);
});

test("the most titles: by team page, the latest name, the span of numbers", () => {
  const rows = [row(9, 2020, "Copper Voles", "x"), row(8, 2019, "Ember Newts", "x"), row(7, 2018, "Copper Voles", "x"), row(2, 2008, "Copper Voles", "x")];
  const top = titleCounts(rows, 2);
  assert.equal(top[0].name, "Copper Voles");
  assert.equal(top[0].titles, 3);
  assert.deepEqual([top[0].first, top[0].last], [2, 9]);
  assert.equal(top[1].titles, 1);
});

test("a search finds a team in part, any case, or an event's number", () => {
  const rows = [row(12, 2020, "Copper Voles", "Tin Badgers", 3), row(11, 2019, "Ember Newts", "Quartz Moles", 0)];
  assert.deepEqual(searchRows(rows, "badg").map((r) => r.event.number), [12]);
  assert.deepEqual(searchRows(rows, "QUARTZ").map((r) => r.event.number), [11]);
  assert.deepEqual(searchRows(rows, "#11").map((r) => r.event.number), [11]);
  assert.deepEqual(searchRows(rows, "", true).map((r) => r.event.number), [12]);
  assert.equal(nameKey("0xff0000Copper  0xRESETTVoles"), "coppervoles");
});

function m(id: string, round: number, a: string | null, b: string | null, winner: "a" | "b" | null): Match {
  return { id, stageId: "s", round, label: "R" + round, bestOf: 3, scoreLimit: 100, startsAt: null, state: "done", a: a ? ref(a) : null, b: b ? ref(b) : null, placeholderA: null, placeholderB: a && b ? null : "Bye", seriesA: winner === "a" ? 2 : 0, seriesB: winner === "b" ? 2 : 0, winner, games: [] };
}

const stage = (matches: Match[]): Stage => ({ id: "s", kind: "bracket", name: "Bracket", state: "done", matches, tieBreakNeeded: false, standings: null });

test("a knockout's rounds are columns, each match beside the two it came from", () => {
  // the archive lists the quarterfinals out of the tree's order
  const s = stage([m("q1", 1, "a", "b", "a"), m("q2", 1, "e", "f", "b"), m("q3", 1, "c", "d", "b"), m("q4", 1, "g", "h", "a"), m("s1", 2, "a", "d", "a"), m("s2", 2, "f", "g", "b"), m("f", 3, "a", "g", "b")]);
  const cols = bracketColumns(s);
  assert.deepEqual(cols.map((c) => c.matches.map((x) => x.id)), [["q1", "q3", "q2", "q4"], ["s1", "s2"], ["f"]]);
  assert.deepEqual(cols.map((c) => c.next), ["pairs", "pairs", "none"]);
});

test("a round that does not lead where its place says draws no lines", () => {
  const s = stage([m("a1", 1, "a", "b", "a"), m("a2", 1, "c", "d", "a"), m("a3", 1, "e", "f", "a"), m("f", 2, "x", "y", "a")]);
  assert.equal(bracketColumns(s)[0].next, "none");
});

test("the final is the last bracket stage's last round (a double elimination lists its losers first)", () => {
  const losers: Stage = { ...stage([m("l1", 1, "a", "b", "a"), m("l2", 2, "a", "c", "b")]), id: "l", name: "Losers bracket" };
  const main: Stage = { ...stage([m("w1", 1, "c", "d", "a"), m("w2", 3, "c", "e", "a"), m("gf", 5, "c", "a", "a")]), id: "w" };
  assert.equal(finalMatchOf({ stages: [losers, main] })?.id, "gf");
});

test("the reel plays recording by recording, rounds by serial; the next round with a file", () => {
  const reel = reelOf({
    matchId: "x",
    recordings: [
      { key: "a", confidence: "high", startsLate: false, endsEarly: false, clientVersion: null, recordedAt: 1, chatUrl: null, rounds: [{ n: 3, game: 1, fileUrl: "/3", partial: false, end: "reset" }, { n: 2, game: 1, fileUrl: null, partial: false }] },
      { key: "b", confidence: "high", startsLate: false, endsEarly: false, clientVersion: null, recordedAt: 2, chatUrl: null, rounds: [{ n: 1, game: 2, fileUrl: "/b1", partial: true }] }
    ]
  });
  assert.deepEqual(reel.map((x) => [x.rec, x.n]), [[0, 2], [0, 3], [1, 1]]);
  assert.deepEqual(reel.map((x) => x.end), [null, "reset", null]); // how a round ended comes with it
  assert.equal(nextPlayable(reel, -1), 1);
  assert.equal(nextPlayable(reel, 1), 2);
  assert.equal(nextPlayable(reel, 2), null);
});

test("a recording opens at the match's first game, not at the warm-up; the games are named by role", () => {
  const rec = (key: string, rounds: ReplayRound[]) => ({ key, confidence: "high", startsLate: false, endsEarly: false, clientVersion: null, recordedAt: 1, chatUrl: null, rounds });
  const reel = reelOf({
    matchId: "x",
    recordings: [
      rec("a", [
        { n: 1, game: 1, fileUrl: "/1", partial: false, role: "warmup", matchGame: null },
        { n: 2, game: 2, fileUrl: null, partial: false, role: "match", matchGame: 1 },
        { n: 3, game: 2, fileUrl: "/3", partial: false, role: "match", matchGame: 1 },
        { n: 4, game: 3, fileUrl: "/4", partial: false, role: "after", matchGame: null }
      ]),
      rec("b", [{ n: 1, game: 1, fileUrl: "/b1", partial: false }])
    ]
  });
  assert.equal(startItem(reel, 0), 2); // round 3: the first round of game 1 of the match with a file
  assert.equal(startItem(reel, 1), 4); // no roles: the recording's first round with a file
  assert.equal(startItem(reel, -1), 2); // the match, wherever it starts
  // a late start that is only a warm-up's, an early stop after the match was decided: no cut
  const whole = { ...rec("c", [{ n: 1, game: 1, fileUrl: null, partial: false, role: "warmup" }, { n: 2, game: 2, fileUrl: null, partial: false, role: "match", matchGame: 1 }]), startsLate: true, endsEarly: true, complete: true };
  assert.deepEqual(recordingCuts(whole), { startsLate: false, lateGame: null, endsEarly: false });
  assert.deepEqual(recordingCuts({ ...whole, complete: false }), { startsLate: false, lateGame: null, endsEarly: true });
  assert.deepEqual(recordingCuts({ ...whole, rounds: [{ n: 1, game: 1, fileUrl: null, partial: false }] }), { startsLate: true, lateGame: null, endsEarly: true });
  // the late start cuts round 1 of the recording: when the index starts at a later round (the game
  // played again before the match is not published), the match is whole at its start
  const later = { ...whole, rounds: [{ n: 4, game: 2, fileUrl: "/4", partial: false, role: "match" as const, matchGame: 1 }] };
  assert.deepEqual(recordingCuts(later), { startsLate: false, lateGame: null, endsEarly: false });
  assert.deepEqual(recordingCuts({ ...whole, rounds: [{ n: 1, game: 1, fileUrl: "/1", partial: true, role: "match", matchGame: 2 }] }), { startsLate: true, lateGame: 2, endsEarly: false });
  assert.deepEqual(gamesNotRecorded([later]), []);
  assert.deepEqual(
    gamesNotRecorded([
      { ...later, rounds: [{ n: 1, game: 1, fileUrl: "/1", partial: false, role: "match", matchGame: 2 }] },
      { ...later, rounds: [{ n: 1, game: 1, fileUrl: "/1", partial: false, role: "match", matchGame: 5 }] }
    ]),
    [1, 3, 4]
  );
  assert.deepEqual(gameName("match", 2, 3), { kind: "match", n: 2 });
  assert.deepEqual(gameName("warmup", null, 1), { kind: "warmup" });
  assert.deepEqual(gameName(undefined, undefined, 4), { kind: "game", n: 4 });
  assert.equal(asideRole("after"), true);
  assert.equal(asideRole("match"), false);
  assert.deepEqual(
    recordingGames([
      { n: 1, game: 1, fileUrl: null, partial: false, role: "warmup" },
      { n: 2, game: 2, fileUrl: null, partial: false, role: "restart" },
      { n: 3, game: 3, fileUrl: null, partial: false, role: "match", matchGame: 1 },
      { n: 4, game: 3, fileUrl: null, partial: false, role: "match", matchGame: 1 },
      { n: 5, game: 4, fileUrl: null, partial: false, role: "match", matchGame: 2 },
      { n: 6, game: 5, fileUrl: null, partial: false, role: "after" },
      { n: 7, game: 6, fileUrl: null, partial: false, role: "after" }
    ]),
    { match: [1, 2], aside: { warmup: 1, restart: 1, after: 2 }, unknown: [] }
  );
});

test("the chat runs in step with the round's game time, the rounds before it whole", () => {
  const text = [
    JSON.stringify({ session: 0, clock: 5, round: 1, t: 30, kind: "chat", text: "Lo: gl", player: 2, scope: 0 }),
    "not json",
    JSON.stringify({ session: 0, clock: 9, round: 2, t: -3, kind: "console", text: "Round 2 starts" }),
    JSON.stringify({ session: 0, clock: 12, round: 2, t: 10, kind: "chat", text: "Mi: left gate", player: 3, scope: 1 }),
    JSON.stringify({ session: 0, clock: 20, round: 2, t: 40, kind: "chat", text: "Mi: gg", player: 3, scope: 0 })
  ].join("\n");
  const lines = chatLines(text);
  assert.equal(lines.length, 4);
  assert.deepEqual(chatUpTo(lines, 2, 10).map((l) => l.text), ["Lo: gl", "Round 2 starts", "Mi: left gate"]);
  assert.deepEqual(chatUpTo(lines, 1, 0).map((l) => l.text), []);
  assert.deepEqual(chatSpeaker(lines[2]), { name: "Mi", words: "left gate" });
  assert.deepEqual(chatSpeaker(lines[1]), { name: null, words: "Round 2 starts" });
});

test("a device's chat line keeps the name's colour codes, as the game's chat line has them", () => {
  // ChatLine in src/tron/gBrowserApi.cpp: "line" is the game's line with the sender's colours, then 0xffff7f ": "
  const line = { session: 0, clock: 0, round: 1, t: 3, kind: "chat", text: "0xff2200Re0x22ff00d0xffff7f: gg 0x00ffffall", player: 4 };
  const { name, words } = chatSpeaker(line);
  assert.equal(name, "0xff2200Re0x22ff00d0xffff7f");
  assert.equal(words, "gg 0x00ffffall");
  assert.deepEqual(toRuns(name!).filter((r) => r.text), [{ text: "Re", color: "#ff2200" }, { text: "d", color: "#22ff00" }]);
});

test("the viewer's clock, speeds and plain marks", () => {
  assert.equal(clockText(187.9), "3:07");
  assert.equal(clockText(3765), "1:02:45");
  assert.equal(speedStep(1, true), 1.5);
  assert.equal(speedStep(2.5, true), 4);
  assert.equal(speedStep(3, true), 2.5);
  assert.equal(speedStep(0.25, false), 0.25);
  assert.equal(speedStep(8, true), 8);
  assert.equal(initialsOf("Copper Voles"), "CV");
  assert.equal(initialsOf("ragu"), "Ra");
  assert.equal(initialsOf("_~Rn~_"), "Rn");
});
