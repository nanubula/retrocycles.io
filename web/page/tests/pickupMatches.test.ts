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
  mergePages,
  PICKUP_MODES,
  pickupIdOf,
  pickupMomentOf,
  pickupMomentQuery,
  withoutMoment,
  pickupModeOf,
  placesOf,
  rowShape,
  pickupQuery,
  pickupReducer,
  playerQuery,
  readDetail,
  readMatch,
  readPage,
  winnerOf,
  dayGroups,
  finishOrder,
  inkOf,
  isClose,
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
  // a tournament clip's pack: the names and the sides; a pickup's has no sides
  const sides = [{ ladle: 1, match: 0, a: ["Team gold"], b: ["Team blue"] }];
  assert.deepEqual((await packViewer({ ...pack, sides } as never, "c", false, true, true).source.pack("x")).sides, sides);
  assert.deepEqual((await packViewer({ ...pack, sides } as never, "p", true, true).source.pack("x")).sides, []);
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

test("sumobar is always a filter: its matches can stand past the first pages", () => {
  assert.deepEqual(PICKUP_MODES, ["fort", "tst", "sbt"]);
});

test("rowShape: two teams lines, more teams columns, a free for all places", () => {
  const team = (name: string, n: number, score = 0, won = false) => ({ name, score, won, players: Array.from({ length: n }, (_, i) => name + i) });
  assert.equal(rowShape([]), "lines");
  assert.equal(rowShape([team("Team blue", 6), team("Team gold", 7)]), "lines");
  assert.equal(rowShape([team("a", 1), team("b", 1)]), "lines");
  assert.equal(rowShape([team("Team gold", 2), team("Team ugly", 1), team("Team orange", 2), team("Team purple", 3)]), "columns");
  assert.equal(rowShape([team("a", 1), team("b", 1), team("c", 0)]), "places");
});

test("placesOf: equal scores share a place, the winner keeps the first", () => {
  const team = (name: string, score: number | null, won = false) => ({ name, score, won, players: [name] });
  const order = finishOrder([team("a", 2000), team("b", 2000, true), team("c", 900), team("d", 900), team("e", 100), team("f", null), team("g", null)]);
  assert.deepEqual(order.map((x) => x.name), ["b", "a", "c", "d", "e", "f", "g"]);
  assert.deepEqual(placesOf(order), [1, 2, 3, 3, 5, 6, 7]);
  assert.deepEqual(placesOf([]), []);
});

test("pickupIdOf: a match's link, in /2/ too; nothing else", () => {
  assert.equal(pickupIdOf("/pickup/1854"), "1854");
  assert.equal(pickupIdOf("/2/pickup/1854/"), "1854");
  for (const path of ["/", "/pickup", "/pickup/", "/pickup/x1", "/pickup/12/34", "/clip/1854", "/pickup/" + "1".repeat(19)]) assert.equal(pickupIdOf(path), null);
});

test("a team's color: the platform's hex alone; a dark one lifted to read, its hue kept", () => {
  const team = (color: unknown) => readMatch({ id: 1, teams: [{ name: "alice", players: ["alice"], color }] })?.teams[0].color;
  assert.equal(team("#0f88ff"), "#0f88ff");
  for (const bad of [null, "red", "#12345", "#11223344", "url(x)", 7]) assert.equal(team(bad), undefined);
  assert.equal(inkOf("#f9d45d"), "#f9d45d");
  const blue = inkOf("#0000ff");
  assert.match(blue, /^#[0-9a-f]{4}ff$/);
  assert.notEqual(blue, "#0000ff");
  assert.match(inkOf("#000000"), /^#([0-9a-f]{2})\1\1$/);
});

test("a match link's moment: ?round=<n from 1>&t=<seconds>, the viewer's round from 0; bad ones are none", () => {
  assert.deepEqual(pickupMomentOf("?round=3&t=85"), { round: 2, t: 85 });
  assert.deepEqual(pickupMomentOf("?t=40"), { round: 0, t: 40 });
  assert.deepEqual(pickupMomentOf("?round=2"), { round: 1, t: 0 });
  for (const q of ["", "?", "?x=1", "?round=0&t=5", "?round=a", "?t=-3", "?t=1.5", "?round=9999"]) assert.equal(pickupMomentOf(q), null, q);
  assert.equal(pickupMomentQuery(2, 85.7), "?round=3&t=85");
  assert.deepEqual(pickupMomentOf(pickupMomentQuery(4, 12)), { round: 4, t: 12 });
  assert.equal(withoutMoment("?round=3&t=85"), "");
  assert.equal(withoutMoment("?cookies&round=3&t=85&out"), "?cookies&out");
  assert.equal(withoutMoment("?transport=websocket"), "?transport=websocket");
  assert.equal(withoutMoment(""), "");
});
