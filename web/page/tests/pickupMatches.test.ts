// Pickup matches: the platform's answers read with care, the query, the
// pages (cursor, a match in two pages once, a stale answer dropped, 404 off, 429 limited), the names
// a row shows and the first section (src/platform/pickupModel.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import {
  EMPTY_LIST,
  errorOf,
  filterKey,
  firstSection,
  shownSection,
  hasSumobar,
  mergePages,
  namesLine,
  pickupModeOf,
  pickupModesShown,
  pickupQuery,
  pickupReducer,
  playerQuery,
  readDetail,
  readPage,
  winnerOf,
  dayGroups,
  finishOrder,
  isClose,
  rowNames,
  statsOrder,
  stripShares,
  topScorer,
  type PickupList,
  type PickupMatch
} from "../src/platform/pickupModel.ts";

const T0 = 1_800_000_000;

function match(id: string, over: Partial<PickupMatch> = {}): PickupMatch {
  return {
    id,
    room: "Fortress Pickup US",
    mode: "fort",
    startedAt: T0,
    endedAt: T0 + 900,
    rounds: 4,
    teams: [
      { name: "Team gold", score: 1, won: false, players: ["Nova", "Hex"] },
      { name: "Team purple", score: 3, won: true, players: ["Okapi", "Juno"] }
    ],
    source: "recorded",
    ...over
  };
}

test("pickupModeOf names the filter's modes from the platform's words", () => {
  assert.equal(pickupModeOf("fort"), "fort");
  assert.equal(pickupModeOf("qp-fort"), "fort");
  assert.equal(pickupModeOf("tst"), "tst");
  assert.equal(pickupModeOf("team-sumo"), "tst");
  assert.equal(pickupModeOf("sbt"), "sbt");
  assert.equal(pickupModeOf("sumobar"), "sbt");
  assert.equal(pickupModeOf("ffa"), null);
  assert.equal(pickupModeOf(null), null);
});

test("sumobar is a filter once a list showed one, or while it is chosen", () => {
  assert.equal(hasSumobar([match("a")]), false);
  assert.equal(hasSumobar([match("a", { mode: "sbt" })]), true);
  assert.deepEqual(pickupModesShown(false, null), ["fort", "tst"]);
  assert.deepEqual(pickupModesShown(true, "tst"), ["fort", "tst", "sbt"]);
  assert.deepEqual(pickupModesShown(false, "sbt"), ["fort", "tst", "sbt"]);
});

test("the query sends the mode, a search of 2 letters or more, the cursor and a limit of at most 50", () => {
  assert.equal(pickupQuery({ mode: null, player: "" }, null), "?limit=30");
  assert.equal(pickupQuery({ mode: "tst", player: "  No  va " }, "c42", 80), "?mode=tst&player=No+va&before=c42&limit=50");
  assert.equal(pickupQuery({ mode: null, player: "n" }, null, 10), "?limit=10");
  assert.equal(playerQuery("x".repeat(40)).length, 32);
  assert.equal(filterKey({ mode: "fort", player: "NOVA" }), filterKey({ mode: "fort", player: " nova " }));
});

test("readPage keeps good matches, drops bad ones, and has no next page when the page is empty", () => {
  const page = readPage({
    matches: [
      { id: 7, room: "Team Sumo Pickup", mode: "tst", startedAt: T0, endedAt: T0 - 5, rounds: 9, teams: [{ name: "Blue", score: 5, won: true, players: ["Nova", { name: "Hex" }, 3] }, { score: 2 }], source: "log" },
      { room: "no id" },
      null
    ],
    next: "abc"
  });
  assert.equal(page.matches.length, 1);
  const m = page.matches[0];
  assert.equal(m.id, "7");
  assert.equal(m.endedAt, T0); // never before the start
  assert.equal(m.source, "log");
  assert.equal(m.pack, null); // no version given
  assert.deepEqual(m.teams, [{ name: "Blue", score: 5, won: true, players: ["Nova", "Hex"] }]);
  assert.equal(page.next, "abc");
  assert.deepEqual(readPage({ matches: [], next: "abc" }), { matches: [], next: null });
  assert.deepEqual(readPage("nonsense"), { matches: [], next: null });
});

test("readDetail orders the rounds and puts each round's scores in the match's team order", () => {
  const d = readDetail({
    match: match("m1"),
    rounds: [
      { id: "r2", round: 2, startedAt: T0 + 200, endedAt: T0 + 400, winner: "Team purple", scores: { "Team purple": 1, "Team gold": 1 } },
      { id: "r1", round: 1, startedAt: T0, endedAt: T0 + 180, winner: "Team gold", scores: [{ team: "Team purple", score: 0 }, { team: "Team gold", score: 1 }] }
    ]
  });
  assert.ok(d);
  assert.deepEqual(
    d.rounds.map((r) => r.id),
    ["r1", "r2"]
  );
  assert.deepEqual(d.rounds[0].scores, [
    { team: "Team gold", score: 1 },
    { team: "Team purple", score: 0 }
  ]);
  assert.deepEqual(
    d.rounds[1].scores.map((s) => s.team),
    ["Team gold", "Team purple"]
  );
  // no match in the answer: the list's copy
  assert.equal(readDetail({ rounds: [] }, match("m2"))?.match.id, "m2");
  assert.equal(readDetail({ rounds: [] }), null);
});

test("errorOf: 404 is off, 429 is limited, the rest failed", () => {
  assert.equal(errorOf(404), "off");
  assert.equal(errorOf(429), "limited");
  assert.equal(errorOf(500), "failed");
  assert.equal(errorOf(0), "failed");
});

function run(...actions: Parameters<typeof pickupReducer>[1][]): PickupList {
  return actions.reduce(pickupReducer, EMPTY_LIST);
}

test("pages: the first, then the next by its cursor, a match in both pages once", () => {
  const s = run(
    { type: "start", key: "|" },
    { type: "page", key: "|", page: { matches: [match("a"), match("b")], next: "c1" }, append: false },
    { type: "more", key: "|" },
    { type: "page", key: "|", page: { matches: [match("b"), match("c")], next: null }, append: true }
  );
  assert.equal(s.status, "ready");
  assert.deepEqual(
    s.matches.map((m) => m.id),
    ["a", "b", "c"]
  );
  assert.equal(s.next, null);
  assert.equal(s.more, "idle");
  // at the end: no more read
  assert.equal(pickupReducer(s, { type: "more", key: "|" }), s);
});

test("pages: an answer for another filter is dropped; a new filter starts empty", () => {
  const a = run({ type: "start", key: "fort|" }, { type: "page", key: "fort|", page: { matches: [match("a")], next: "x" }, append: false });
  const b = pickupReducer(a, { type: "start", key: "tst|" });
  assert.equal(b.status, "loading");
  assert.deepEqual(b.matches, []);
  const late = pickupReducer(b, { type: "page", key: "fort|", page: { matches: [match("z")], next: null }, append: true });
  assert.equal(late, b);
  // the same filter again keeps its rows while it reads
  const again = pickupReducer(a, { type: "start", key: "fort|" });
  assert.equal(again.status, "ready");
  assert.equal(again.matches.length, 1);
});

test("pages: 429 on the first page is limited with Retry-After; on the next page the rows stay", () => {
  const first = run({ type: "start", key: "|" }, { type: "fail", key: "|", error: "limited", retryAfter: 30, append: false });
  assert.equal(first.status, "limited");
  assert.equal(first.retryAfter, 30);
  const more = run(
    { type: "start", key: "|" },
    { type: "page", key: "|", page: { matches: [match("a")], next: "c1" }, append: false },
    { type: "more", key: "|" },
    { type: "fail", key: "|", error: "limited", retryAfter: 12, append: true }
  );
  assert.equal(more.status, "ready");
  assert.equal(more.matches.length, 1);
  assert.equal(more.more, "limited");
  assert.equal(more.next, "c1"); // TRY AGAIN reads the same page
  const retried = pickupReducer(more, { type: "more", key: "|" });
  assert.equal(retried.more, "loading");
});

test("pages: 404 is off, even on a next page", () => {
  const s = run(
    { type: "start", key: "|" },
    { type: "page", key: "|", page: { matches: [match("a")], next: "c1" }, append: false },
    { type: "more", key: "|" },
    { type: "fail", key: "|", error: "off", retryAfter: null, append: true }
  );
  assert.equal(s.status, "off");
  assert.deepEqual(s.matches, []);
});

test("mergePages keeps the order and drops repeats inside a page", () => {
  assert.deepEqual(
    mergePages([match("a")], [match("b"), match("b"), match("a")]).map((m) => m.id),
    ["a", "b"]
  );
});

test("namesLine: as many names as fit, the rest as a count, the searched player first", () => {
  const names = ["Nova", "Mantis", "Wren", "Kestrel", "Marlowe the Patient", "Okapi"];
  const all = namesLine(names, 200);
  assert.deepEqual(all, { shown: names, more: 0 });
  const some = namesLine(names, 24);
  assert.deepEqual(some.shown, ["Nova", "Mantis", "Wren"]);
  assert.equal(some.more, 3);
  const hit = namesLine(names, 24, "okap");
  assert.equal(hit.shown[0], "Okapi");
  assert.equal(hit.shown.length + hit.more, names.length);
  // one name always shows, however long
  assert.deepEqual(namesLine(["0xff0000Averyveryverylongname"], 4), { shown: ["0xff0000Averyveryverylongname"], more: 0 });
});

test("winnerOf: the one team that won, else none", () => {
  assert.equal(winnerOf(match("a"))?.name, "Team purple");
  const tie = match("b", { teams: match("b").teams.map((x) => ({ ...x, won: false })) });
  assert.equal(winnerOf(tie), null);
});

test("firstSection: My games with games, else Pickup matches; a choice of this session stays; off is My games", () => {
  assert.equal(firstSection(null, true, true), "mine");
  assert.equal(firstSection(null, false, true), "pickup");
  assert.equal(firstSection("pickup", true, true), "pickup");
  assert.equal(firstSection("mine", false, true), "mine");
  assert.equal(firstSection("pickup", false, false), "mine");
  assert.equal(firstSection("junk", false, true), "pickup");
  assert.equal(firstSection("clips", true, true), "clips");
  assert.equal(shownSection("clips", { pickup: true, clips: true }), "clips");
  assert.equal(shownSection("clips", { pickup: true, clips: false }), "mine");
  assert.equal(shownSection("pickup", { pickup: false, clips: true }), "mine");
  assert.equal(shownSection("mine", { pickup: false, clips: false }), "mine");
});

test("a pickup pack plays with its public chat and its names, with no rounds info", async () => {
  const { packViewer } = await import("../src/platform/recentViewer.ts");
  const b = new ArrayBuffer(4);
  const pack = {
    rounds: new Map([
      ["round-1.rcgr", b],
      ["round-2.rcgr", b]
    ]),
    chat: [
      { session: 0, clock: 1, round: 1, t: 1, kind: "chat", text: "Nova: gl", player: 1 },
      { session: 0, clock: 2, round: 2, t: 2, kind: "chat", text: "Hex: gg", player: 2 },
      { session: 0, clock: 3, round: 9, t: 3, kind: "chat", text: "out of the pack", player: 2 }
    ],
    sides: [],
    names: { Nova: "nova@forums" },
    events: null,
    played: null
  };
  const { source } = packViewer(pack as never, "pickup-1", true, true);
  const lines = await source.chat("x");
  assert.deepEqual(
    lines.map((l) => l.round),
    [1, 2]
  );
  const kept = await source.pack("x");
  assert.deepEqual(kept.names, { Nova: "nova@forums" });
  // a share link's pack keeps no names
  assert.equal((await packViewer(pack as never, "s", false).source.pack("x")).names, null);
});

test("namesLine never ends in +1 when the last name fits in its place", () => {
  const four = ["Nova", "Mantis", "Wren", "Kestrel"]; // 4 + 8 + 6 + 9 = 27 letters with the gaps
  assert.deepEqual(namesLine(four, 26), { shown: four, more: 0 });
  assert.deepEqual(namesLine([...four, "Okapi"], 26).more, 2);
});

// ---- how a match reads (the Replays page) ---------------------------------------------------

const team = (name: string, score: number | null, won = false, players: string[] = []) => ({ name, score, won, players });

test("dayGroups puts the rows under their local day: today, yesterday, then dates", () => {
  const now = new Date(2026, 10, 19, 21, 0).getTime();
  const at = (d: number, h: number) => new Date(2026, 10, d, h, 30).getTime();
  const rows = [at(19, 20), at(19, 1), at(18, 23), at(18, 0), at(16, 12)];
  const g = dayGroups(rows, (x) => x, now);
  assert.deepEqual(
    g.map((x) => [x.rel, x.items.length]),
    [
      [0, 2],
      [1, 2],
      [null, 1]
    ]
  );
  assert.equal(g[2].day, new Date(2026, 10, 16).getTime());
  assert.deepEqual(dayGroups([], (x: number) => x, now), []);
});

test("isClose: two teams within 10%, more teams the first two within 5%", () => {
  assert.equal(isClose([team("Team blue", 200, true), team("Team gold", 182)]), true);
  assert.equal(isClose([team("Team blue", 200, true), team("Team gold", 179)]), false);
  assert.equal(isClose([team("Team gold", 2060, true), team("Team orange", 1850), team("Team purple", 1850), team("Team ugly", 1470)]), false);
  assert.equal(isClose([team("Team gold", 2050, true), team("Team ugly", 1960), team("Team purple", 1630), team("Team orange", 1240)]), true);
  // no scores, or nothing scored: not close
  assert.equal(isClose([team("Team blue", null), team("Team gold", 3)]), false);
  assert.equal(isClose([team("Team blue", 0), team("Team gold", 0)]), false);
});

test("finishOrder: the winner first, then by score", () => {
  const order = finishOrder([team("Team ugly", 1470), team("Team gold", 2060, true), team("Team purple", 1850), team("Team orange", 1900)]);
  assert.deepEqual(
    order.map((x) => x.name),
    ["Team gold", "Team orange", "Team purple", "Team ugly"]
  );
});

test("stripShares: in proportion to the length, a short round keeps a floor, the sum is 1", () => {
  const sum = (xs: number[]) => xs.reduce((a, x) => a + x, 0);
  const even = stripShares([60, 60, 60, 60]);
  assert.deepEqual(even, [0.25, 0.25, 0.25, 0.25]);
  const s = stripShares([30, 90, 180]);
  assert.ok(Math.abs(sum(s) - 1) < 1e-9);
  assert.ok(Math.abs(s[2] / s[1] - 2) < 1e-9);
  // a 2-second round next to long ones still gets 35% of an even share
  const t = stripShares([2, 300, 300, 300]);
  assert.ok(Math.abs(t[0] - 0.25 * 0.35) < 1e-9);
  assert.ok(Math.abs(sum(t) - 1) < 1e-9);
  assert.deepEqual(stripShares([]), []);
  assert.deepEqual(stripShares([0, 0]), [0.5, 0.5]);
});

test("rowNames: the winners first, a searched player of another team after them", () => {
  const teams = [team("Team gold", 104, false, ["lanternfox", "Okra"]), team("Team blue", 200, true, ["Brindle", "Wren", "Gorse"])];
  assert.deepEqual(rowNames(teams, 40), { shown: ["Brindle", "Wren", "Gorse"].map((name) => ({ name, team: "Team blue" })), more: 2 });
  const hit = rowNames(teams, 40, "okr");
  assert.deepEqual(hit.shown[hit.shown.length - 1], { name: "Okra", team: "Team gold" });
  assert.equal(hit.more, 1);
  // a tight row: the searched player still shows
  const tight = rowNames(teams, 6, "okr");
  assert.ok(tight.shown.some((x) => x.name === "Okra"));
});

test("player numbers: read when the platform has them, sorted by points, one top scorer", () => {
  const d = readDetail({
    match: {
      id: 1,
      teams: [
        { name: "Team blue", score: 200, won: true, players: ["A", "B"], stats: [{ name: "A", kills: 3, deaths: 5, points: 40 }, { name: "B", kills: 9, deaths: 2, points: 90 }, { kills: 1 }] },
        { name: "Team gold", score: 104, players: ["C"] }
      ]
    },
    rounds: []
  });
  assert.ok(d);
  const [blue, gold] = d.match.teams;
  assert.equal(blue.stats?.length, 2);
  assert.equal(gold.stats, undefined);
  assert.deepEqual(
    statsOrder(blue.stats ?? []).map((s) => s.name),
    ["B", "A"]
  );
  assert.equal(topScorer(d.match.teams), "B");
  assert.equal(topScorer([team("Team blue", 1)]), null);
});
