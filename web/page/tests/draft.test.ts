// Fort4all (src/platform/draft.ts): the snake, whose pick it is, the sign-up list in whole teams, a rating in
// words, and the clock.
import { test } from "node:test";
import assert from "node:assert/strict";
import { boardColumns, clockText, moreForNextTeam, myPickNow, nextPick, notCounted, picksUntilMine, ratingWords, signupGroups, snakeTeam, tierOf, upcomingPicks } from "../src/platform/draft.ts";
import type { Cut, Draft, DraftPick, Me, Signup } from "../src/platform/tournamentTypes.ts";

test("snake: round 1 left to right, round 2 back, for 2 to 4 captains", () => {
  assert.deepEqual([1, 2, 3, 4, 5, 6].map((n) => snakeTeam(["a", "b"], n)), ["a", "b", "b", "a", "a", "b"]);
  assert.deepEqual([1, 2, 3, 4, 5, 6, 7].map((n) => snakeTeam(["a", "b", "c"], n)), ["a", "b", "c", "c", "b", "a", "a"]);
  assert.deepEqual([4, 5, 8, 9].map((n) => snakeTeam(["a", "b", "c", "d"], n)), ["d", "d", "a", "a"]);
  assert.equal(snakeTeam([], 1), null);
  assert.equal(snakeTeam(["a"], 0), null);
});

const su = (n: number, status: "in" | "reserve", checkedIn = true, captain = false): Signup => ({ id: "s" + n, name: "P" + n, position: n, checkedIn, status, captain, rating: null, claimed: true });
const cut = (over: Partial<Cut>): Cut => ({ basis: "signups", counted: 0, teamSize: 6, teams: 0, playing: 0, nextTeamAt: 6, locked: false, ...over });

test("groups: whole teams play, the reserve is the next team with its open places", () => {
  const list = [...Array.from({ length: 12 }, (_, i) => su(i + 1, "in")), su(13, "reserve"), su(14, "reserve")];
  const g = signupGroups(list, cut({ counted: 14, teams: 2, playing: 12, nextTeamAt: 18 }));
  assert.deepEqual(g.map((x) => [x.playing, x.rows.length, x.missing]), [[true, 6, 0], [true, 6, 0], [false, 2, 4]]);
  assert.equal(moreForNextTeam(cut({ counted: 14, teams: 2, playing: 12, nextTeamAt: 18 })), 4);
});

test("groups: no reserve shows an empty next team; at the cap there is none", () => {
  const list = Array.from({ length: 6 }, (_, i) => su(i + 1, "in"));
  assert.deepEqual(signupGroups(list, cut({ counted: 6, teams: 1, playing: 6, nextTeamAt: 12 })).map((x) => [x.playing, x.missing]), [[true, 0], [false, 6]]);
  assert.deepEqual(signupGroups(list, cut({ counted: 6, teams: 1, playing: 6, nextTeamAt: null })).map((x) => x.playing), [true]);
  assert.equal(moreForNextTeam(cut({ nextTeamAt: null })), null);
});

test("after check-in closes only the checked-in count; the others are listed apart", () => {
  const list = [su(1, "in"), su(2, "reserve", false), su(3, "in")];
  const c = cut({ basis: "checked_in", counted: 2 });
  assert.deepEqual(signupGroups(list, c).flatMap((g) => g.rows.map((r) => r.id)), ["s1", "s3"]);
  assert.deepEqual(notCounted(list, c).map((r) => r.id), ["s2"]);
  assert.deepEqual(notCounted(list, cut({})), []);
});

test("ratings: rank, division and points; Unranked has neither", () => {
  assert.deepEqual(ratingWords({ value: 812, rank: "Gold", division: "I", lp: 12, provisional: false, byOrganizer: false }), { rank: "Gold", division: "I", lp: 12 });
  assert.deepEqual(ratingWords({ value: 0, rank: "Unranked", division: null, lp: 0, provisional: true, byOrganizer: false }), { rank: "Unranked", division: null, lp: null });
  assert.equal(ratingWords(null), null);
  assert.equal(tierOf({ value: 1640, rank: "Master", division: null, lp: 140, provisional: false, byOrganizer: false }), "master");
  assert.equal(tierOf({ value: 950, rank: "Legend", division: null, lp: 0, provisional: false, byOrganizer: true }), "none");
  assert.equal(tierOf(null), "none");
});

// three captains a, b, c; two rounds; picks 1-3 made
function draft(made: number, state: Draft["state"] = "live"): Draft {
  const order = ["ta", "tb", "tc"];
  const picks: DraftPick[] = Array.from({ length: 6 }, (_, i) => ({ n: i + 1, round: Math.floor(i / 3) + 1, teamId: snakeTeam(order, i + 1)!, signupId: i < made ? "p" + (i + 1) : null, by: i < made ? "captain" : null, at: i < made ? 100 : null }));
  const next = picks.find((p) => !p.signupId);
  return {
    state,
    teamSize: 3,
    captains: [
      { signupId: "cc", teamId: "tc", order: 3 },
      { signupId: "ca", teamId: "ta", order: 1 },
      { signupId: "cb", teamId: "tb", order: 2 }
    ],
    picks,
    onClock: state === "live" && next ? { n: next.n, teamId: next.teamId, since: 1000 } : null,
    pool: ["p4", "p5", "p6"].slice(made - 3 < 0 ? 0 : made - 3),
    reserve: []
  };
}
const me = (over: Partial<Me>): Me => ({ teamId: null, role: null, rosterEntryId: null, freeAgentId: null, freeAgentCheckedIn: false, invites: [], ...over });

test("the board: a column per captain in round-1 order, picks by round", () => {
  const cols = boardColumns(draft(3));
  assert.deepEqual(cols.map((c) => c.teamId), ["ta", "tb", "tc"]);
  assert.deepEqual(cols[2].cells.map((p) => p.n), [3, 4]);
  assert.deepEqual(cols[0].cells.map((p) => p.n), [1, 6]);
});

test("whose pick: the clock's, else the first open one; my pick now and how many picks until mine", () => {
  const d = draft(3);
  assert.equal(nextPick(d)?.n, 4);
  assert.equal(nextPick(draft(3, "paused"))?.n, 4);
  assert.equal(nextPick(draft(6, "done")), null);
  assert.deepEqual(upcomingPicks(d, 4).map((p) => p.n), [5, 6]);
  assert.equal(myPickNow({ draft: d, me: me({ draftCaptain: true, draftTeamId: "tc" }) }), true);
  assert.equal(myPickNow({ draft: d, me: me({ draftCaptain: true, draftTeamId: "ta" }) }), false);
  assert.equal(myPickNow({ draft: draft(3, "paused"), me: me({ draftCaptain: true, draftTeamId: "tc" }) }), false);
  assert.equal(picksUntilMine({ draft: d, me: me({ draftCaptain: true, draftTeamId: "ta" }) }), 2);
  assert.equal(picksUntilMine({ draft: d, me: me({ draftCaptain: true, draftTeamId: "tc" }) }), 0);
  assert.equal(picksUntilMine({ draft: d, me: me({ draftTeamId: "ta" }) }), null);
});

test("the clock reads minutes and seconds", () => {
  assert.equal(clockText(1000, 1000 * 1000 + 72_400), "1:12");
  assert.equal(clockText(1000, 1000 * 1000 + 5_000), "0:05");
  assert.equal(clockText(1000, 999 * 1000), "0:00");
});
