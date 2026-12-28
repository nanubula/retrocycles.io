// 1v1 tournaments (src/platform/solo.ts): the bracket as a tree for every size from 4 to 64 with its byes, the
// parts a big one is shown in, the sub numbers, and a player's way through it.
import { test } from "node:test";
import assert from "node:assert/strict";
import { bracketTree, byRank, feederOf, forecastTree, isSolo, isSoloEvent, nextPlace, openRound, openSection, placeOfPlayer, playerFaces, playerGroups, roundOf, sectionsOf, seedOrder, seedsIn, soloEnd, subNumberOf, treeOf, wayOf, winnerOf } from "../src/platform/solo.ts";
import type { Cut, Match, Signup, Stage, Team, TeamRef, TournamentDetail } from "../src/platform/tournamentTypes.ts";

const su = (n: number, over: Partial<Signup> = {}): Signup => ({ id: "s" + n, name: "P" + n, position: n, checkedIn: true, status: "in", captain: false, rating: null, claimed: true, ...over });
const many = (n: number, max = 64): Signup[] => Array.from({ length: n }, (_, i) => su(i + 1, { status: i < max ? "in" : "reserve" }));
const cut = (over: Partial<Cut> = {}): Cut => ({ basis: "signups", counted: 0, teamSize: 1, teams: 0, playing: 0, nextTeamAt: null, locked: false, ...over });
const ref = (n: number): TeamRef => ({ id: "t" + n, name: "P" + n, tag: "P", colour: "#2b333f" });
const sizeFor = (players: number) => [4, 8, 16, 32, 64].find((s) => s >= players)!;

// a bracket as the platform makes it: seed n is player n, no match for a bye; `played` rounds are over (the better seed
// wins), the rest wait
function drawn(players: number, played: number, slots = true): { stage: Stage; size: number; byes: number } {
  const size = sizeFor(players);
  const n = Math.log2(size);
  const order = seedOrder(size);
  let line: (number | null)[] = order.map((s) => (s <= players ? s : null));
  const matches: Match[] = [];
  for (let r = 0; r < n; r++) {
    const next: (number | null)[] = [];
    for (let slot = 0; slot < line.length / 2; slot++) {
      const [a, b] = [line[slot * 2], line[slot * 2 + 1]];
      if (r === 0 && (a === null || b === null)) {
        next.push(a ?? b);
        continue;
      }
      const over = r < played && a !== null && b !== null;
      const winner = over ? (a! < b! ? "a" : "b") : null;
      matches.push({ id: "m" + r + "-" + slot, stageId: "b", round: r + 1, label: "", bestOf: 3, scoreLimit: 600, startsAt: null, state: over ? "done" : "scheduled", a: a ? ref(a) : null, b: b ? ref(b) : null, placeholderA: null, placeholderB: null, seriesA: winner === "a" ? 2 : 0, seriesB: winner === "b" ? 2 : 0, winner, games: [], ...(slots ? { slot, seedA: a, seedB: b } : {}) });
      next.push(over ? Math.min(a!, b!) : null);
    }
    line = next;
  }
  return { stage: { id: "b", kind: "bracket", name: "Bracket", state: "live", matches, tieBreakNeeded: false }, size, byes: size - players };
}

test("seed order: 1 and 2 meet only in the final, 1 to 4 only from the semifinals", () => {
  assert.deepEqual(seedOrder(4), [1, 4, 2, 3]);
  assert.deepEqual(seedOrder(8), [1, 8, 4, 5, 2, 7, 3, 6]);
  for (const size of [4, 8, 16, 32, 64]) {
    const o = seedOrder(size);
    assert.deepEqual([...o].sort((a, b) => a - b), Array.from({ length: size }, (_, i) => i + 1));
    assert.notEqual(o.indexOf(1) < size / 2, o.indexOf(2) < size / 2);
    assert.equal(new Set([1, 2, 3, 4].map((s) => Math.floor(o.indexOf(s) / (size / 4)))).size, 4);
  }
});

test("the tree of every bracket from 3 to 64 players: places, byes, and each winner's next match", () => {
  for (let players = 3; players <= 64; players++) {
    const { stage, size, byes } = drawn(players, 7);
    const tree = treeOf(stage, size)!;
    assert.ok(tree, players + " players");
    assert.equal(tree.size, size);
    assert.deepEqual(tree.rounds.map((r) => r.length), Array.from({ length: Math.log2(size) }, (_, r) => size >> (r + 1)));
    const free = tree.rounds[0].filter((x) => x.isBye);
    assert.equal(free.length, byes, players + " players: byes");
    // the best seeds have the byes, and each stands in its next match
    assert.deepEqual(free.map((x) => x.byeSeed).sort((a, b) => a! - b!), Array.from({ length: byes }, (_, i) => i + 1));
    for (const x of free) assert.equal(x.bye?.id, "t" + x.byeSeed);
    for (const row of tree.rounds.slice(1)) for (const x of row) assert.ok(x.match && !x.isBye);
    for (const row of tree.rounds.slice(0, -1))
      for (const x of row) {
        const next = tree.rounds[x.round + 1][x.slot >> 1].match!;
        assert.equal((x.slot % 2 ? next.b : next.a)?.id, (x.isBye ? x.bye : winnerOf(x.match))?.id);
      }
    assert.equal(winnerOf(tree.rounds[tree.rounds.length - 1][0].match)?.id, "t1");
  }
});

test("an archive event with no slots gets the same tree from its results", () => {
  for (const players of [4, 6, 21, 32, 48, 57, 64]) {
    const a = treeOf(drawn(players, 7).stage)!;
    const shuffled = drawn(players, 7, false).stage;
    shuffled.matches = [...shuffled.matches].reverse();
    const b = treeOf(shuffled)!;
    assert.deepEqual(b.rounds.map((r) => r.map((x) => x.match?.id ?? "bye " + x.bye?.id)), a.rounds.map((r) => r.map((x) => x.match?.id ?? "bye " + x.bye?.id)), players + " players");
  }
});

test("a first round where nobody plays is not lost: the size says how many rounds there are", () => {
  const { stage } = drawn(16, 7, true);
  stage.matches = stage.matches.map((m) => ({ ...m, round: m.round + 1 }));
  const tree = treeOf(stage, 32)!;
  assert.equal(tree.rounds.length, 5);
  assert.ok(tree.rounds[0].every((x) => x.isBye && x.bye));
});

test("a double elimination's main bracket (a final played twice) is not a tree", () => {
  const m = (id: string, round: number, a: number, b: number): Match => ({ ...drawn(4, 7, false).stage.matches[0], id, round, a: ref(a), b: ref(b), winner: "a" });
  assert.equal(treeOf({ matches: [m("s1", 1, 1, 4), m("s2", 1, 2, 3), m("f", 2, 1, 2), m("f2", 3, 1, 2)] }), null);
  assert.equal(treeOf({ matches: [] }), null);
  // two matches in one place
  const twice = drawn(4, 7).stage;
  twice.matches[1].slot = 0;
  assert.equal(treeOf(twice), null);
});

test("the forecast: the seeds stand on their places, byes go to seed 1 first, the rest is by lot", () => {
  for (let players = 3; players <= 64; players++) {
    const size = sizeFor(players);
    const seeds = size / 4;
    const list = many(players).map((s) => ({ ...s, seed: s.position <= seeds ? s.position : null }));
    const tree = forecastTree({ size, seeds, byes: size - players }, list);
    assert.equal(tree.forecast, true);
    const byes = tree.rounds[0].filter((x) => x.isBye);
    assert.equal(byes.length, Math.min(seeds, size - players));
    assert.deepEqual(seedsIn(tree.rounds), Array.from({ length: seeds }, (_, i) => i + 1));
    assert.equal(tree.rounds[0][0].byeSeed ?? tree.rounds[0][0].match?.seedA, 1);
  }
});

test("the parts: up to 16 in one, 32 in halves, 64 in quarters, then the final stages", () => {
  const shape = (players: number) => {
    const d = drawn(players, 7);
    return sectionsOf(treeOf(d.stage, d.size)!).map((s) => [s.key, s.columns.map((c) => c.length)]);
  };
  assert.deepEqual(shape(4), [["all", [2, 1]]]);
  assert.deepEqual(shape(16), [["all", [8, 4, 2, 1]]]);
  assert.deepEqual(shape(21), [["p0", [8, 4, 2, 1]], ["p1", [8, 4, 2, 1]], ["finals", [4, 2, 1]]]);
  assert.deepEqual(shape(64).map((x) => x[0]), ["p0", "p1", "p2", "p3", "finals"]);
  const d = drawn(64, 7);
  const parts = sectionsOf(treeOf(d.stage, d.size)!);
  assert.deepEqual(parts.slice(0, 4).map((s) => seedsIn(s.columns).filter((x) => x <= 16)), [[1, 8, 9, 16], [4, 5, 12, 13], [2, 7, 10, 15], [3, 6, 11, 14]]);
  // every first round place is in one part only
  assert.equal(new Set(parts.slice(0, 4).flatMap((s) => s.columns[0].map((x) => x.slot))).size, 32);
});

test("what opens: my match, the final stages once they are on, else the part and round being played", () => {
  const d = drawn(64, 2);
  const tree = treeOf(d.stage, d.size)!;
  const parts = sectionsOf(tree);
  assert.equal(openSection(tree, parts, "t2"), "p2");
  assert.equal(openRound(tree, "t2"), 2);
  assert.equal(openRound(tree, "t64"), 0); // out in the first round
  assert.equal(openRound(tree, null), 2);
  tree.rounds[2][7].match!.state = "live";
  assert.equal(openSection(tree, parts, null), "p3");
  const over = drawn(64, 7);
  const end = treeOf(over.stage, over.size)!;
  assert.equal(openSection(end, sectionsOf(end), null), "finals");
  assert.equal(openRound(end, null), 5);
});

test("a player's way: on it until the match lost; the match that decides a side", () => {
  const d = drawn(57, 7);
  const tree = treeOf(d.stage, d.size)!;
  const way = (id: string) => tree.rounds.map((r) => r.map((x) => wayOf(x, id)).find((w) => w.on)?.through ?? null);
  assert.deepEqual(way("t1"), [true, true, true, true, true, true]);
  assert.deepEqual(way("t2"), [true, true, true, true, true, false]);
  assert.deepEqual(way("t57"), [false, null, null, null, null, null]);
  assert.equal(placeOfPlayer(tree, "t3")?.round, 4);
  assert.equal(placeOfPlayer(tree, "nobody"), null);
  const e = { stages: [d.stage], bracket: { drawn: true, size: 64, seeds: 16, byes: 7 }, signups: [] } as unknown as TournamentDetail;
  const fin = tree.rounds[5][0].match!;
  assert.equal(feederOf(e, fin, "b")?.id, tree.rounds[4][1].match!.id);
  // seed 1 had a bye: no match decided its side
  assert.equal(feederOf(e, tree.rounds[1][0].match!, "a"), null);
  assert.equal(soloEnd(e, "t1").won, true);
  assert.equal(soloEnd(e, "t2").out?.id, fin.id);
  assert.deepEqual(soloEnd(e, "nobody"), { out: null, won: false });
  const early = { stages: [drawn(57, 2).stage] } as unknown as TournamentDetail;
  assert.deepEqual(soloEnd(early, "t1"), { out: null, won: false });
});

test("the event's bracket: its matches once drawn, else the forecast, else none", () => {
  const d = drawn(8, 0);
  const base = { stages: [], signups: many(8), bracket: { drawn: false, size: 8, seeds: 2, byes: 0 } } as unknown as TournamentDetail;
  assert.equal(bracketTree(base)?.forecast, true);
  assert.equal(bracketTree({ ...base, stages: [d.stage], bracket: { drawn: true, size: 8, seeds: 2, byes: 0 } })?.forecast, false);
  assert.equal(bracketTree({ ...base, bracket: null }), null);
  assert.equal(bracketTree({ ...base, bracket: undefined }), null);
});

test("subs: past 64 the list goes on as sub 1, sub 2, and the next sign-up knows its number", () => {
  const e = { signups: many(66), signupCount: 66, cut: cut(), maxTeams: 64 };
  const g = playerGroups(e);
  assert.deepEqual([g.playing.length, g.subs.length, g.out.length], [64, 2, 0]);
  assert.deepEqual(g.subs.map((s) => [s.position, subNumberOf(s, g.subs)]), [[65, 1], [66, 2]]);
  assert.equal(subNumberOf(g.playing[0], g.subs), null);
  assert.deepEqual(nextPlace(e), { position: 67, sub: 3, left: 0 });
  assert.deepEqual(nextPlace({ ...e, signups: many(64) }), { position: 65, sub: 1, left: 0 });
  assert.deepEqual(nextPlace({ ...e, signups: many(63) }), { position: 64, sub: null, left: 1 });
  assert.deepEqual(nextPlace({ ...e, signups: [] }), { position: 1, sub: null, left: 64 });
  // a hub's event with the count only
  assert.deepEqual(nextPlace({ signupCount: 70, cut: null, maxTeams: 64 }), { position: 71, sub: 7, left: 0 });
});

test("subs: the platform's number wins; after check-in the missing players are out and the subs move up", () => {
  const own = [su(65, { status: "reserve", subNumber: 2 }), su(66, { status: "reserve", subNumber: 1 })];
  const g = playerGroups({ signups: [...many(64), ...own], cut: cut() });
  assert.deepEqual(g.subs.map((s) => s.position), [66, 65]);
  assert.equal(subNumberOf(own[0], g.subs), 2);
  const list = [su(1), su(2, { checkedIn: false, status: "reserve" }), su(3), su(4, { status: "reserve" })];
  const after = playerGroups({ signups: list, cut: cut({ basis: "checked_in" }) });
  assert.deepEqual([after.playing, after.subs, after.out].map((x) => x.map((s) => s.position)), [[1, 3], [4], [2]]);
  assert.equal(subNumberOf(list[3], after.subs), 1);
});

test("by rank: seeds first, then the rating, then sign-up order", () => {
  const r = (value: number) => ({ value, rank: "Gold", division: null, lp: 0, provisional: false, byOrganizer: false });
  const list = [su(1), su(2, { rating: r(300) }), su(3, { rating: r(900), seed: 2 }), su(4, { rating: r(950), seed: 1 }), su(5)];
  assert.deepEqual(byRank(list).map((s) => s.position), [4, 3, 2, 1, 5]);
});

test("which events are 1v1, and the round labels", () => {
  const size = (target: number) => ({ min: 1, target, max: target });
  assert.equal(isSolo({ series: "other", teamSize: size(1) }), true);
  assert.equal(isSolo({ series: "fort4all", teamSize: size(6) }), false);
  assert.equal(isSoloEvent({ series: "1v1", teamSize: size(1), entry: "players" }), true);
  assert.equal(isSoloEvent({ series: "1v1", teamSize: size(1) }), false);
  assert.deepEqual(["Round of 64", "Quarterfinal", "Semifinal", "Final", "Round 2"].map(roundOf), [64, 8, 4, 2, null]);
});

test("a player's picture is found by the sign-up, also when the team has another name now", () => {
  const signups = [su(1, { name: "Pelu", avatarUrl: "/a/1" }), su(2, { name: "Zip" })];
  const teams = [{ id: "t1", name: "Pelu2", signupId: "s1" }, { id: "t2", name: "Zip", signupId: "s2" }] as unknown as Team[];
  const faces = playerFaces(signups, teams);
  assert.equal(faces.get("t1"), "/a/1");
  assert.equal(faces.get("t2"), undefined);
  // an older platform: no signupId, so by name
  assert.equal(playerFaces(signups, [{ id: "t1", name: "Pelu" }] as unknown as Team[]).get("pelu"), "/a/1");
  assert.equal(playerFaces(undefined, undefined).size, 0);
});
