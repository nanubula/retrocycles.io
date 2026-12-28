// Match day (src/platform/matchDay.ts): which "Your match" panel a rostered player sees, and how
// the page follows its events (the list, one stream each, the reads), with mocked parts.
import { test } from "node:test";
import assert from "node:assert/strict";
import { applyMatch, createFollow, etaLines, matchOver, nextMatchHere, presenceOf, fold, isFolded, minutesTo, needsPoll, panelOf, pickPanel, placeOf, readyKey, type FollowDeps, type Where } from "../src/platform/matchDay.ts";
import type { Match, MatchRoom, Me, MyEvents, Stage, TeamRef, TournamentDetail } from "../src/platform/tournamentTypes.ts";

const team = (id: string, name: string): TeamRef => ({ id, name, tag: id.toUpperCase().slice(0, 3), colour: "#3d7bff" });
const HMM = team("hmm", "hmm");
const TDM = team("tdm", "Tidemark");
const RED = team("red", "Driftglass");
const RAGU = team("ragu", "ragu");

const room = (id: string, name: string): MatchRoom => ({ serverId: id, name, region: "ewr", address: "203.0.113.10:4560", live: true, humans: 0 });
const MAIN = room("nj-t1", "NJ Tournament 1");
const BACKUP = room("lhr-t1", "London Tournament 1");

function match(id: string, a: TeamRef | null, b: TeamRef | null, state: Match["state"], extra: Partial<Match> = {}): Match {
  return {
    id,
    stageId: id.startsWith("f") ? "final" : "rr",
    round: 1,
    label: id.startsWith("f") ? "Final" : "Round 2",
    bestOf: id.startsWith("f") ? 3 : 1,
    scoreLimit: 150,
    startsAt: 1_800_000_000,
    state,
    a,
    b,
    placeholderA: a ? null : "1st in round robin",
    placeholderB: b ? null : "2nd in round robin",
    seriesA: 0,
    seriesB: 0,
    winner: null,
    games: [],
    ...extra
  };
}

const ME: Me = { teamId: "hmm", role: "player", rosterEntryId: "hmm-2", freeAgentId: null, freeAgentCheckedIn: false, invites: [], matchId: null, canJoin: true, helpId: null };

function event(matches: Match[], me: Partial<Me> = {}, opts: { finalMatch?: Match; rrDone?: boolean; ranks?: string[]; state?: TournamentDetail["state"] } = {}): TournamentDetail {
  const ranks = opts.ranks ?? ["tdm", "red", "hmm", "ragu"];
  const rr: Stage = {
    id: "rr",
    kind: "round_robin",
    name: "Round robin",
    state: opts.rrDone ? "done" : "live",
    tieBreakNeeded: false,
    matches,
    standings: ranks.map((id, i) => ({ teamId: id, played: 1, won: 0, lost: 0, pointsFor: 0, pointsAgainst: 0, diff: 0, rank: i + 1, qualifies: i < 2 }))
  };
  const fin: Stage = { id: "final", kind: "bracket", name: "Final", state: "pending", tieBreakNeeded: false, standings: null, matches: [opts.finalMatch ?? match("f1", null, null, "scheduled")] };
  return {
    slug: "ladle-184",
    series: "ladle",
    number: 184,
    name: "Ladle 184",
    kicker: "",
    mode: "fortress",
    state: opts.state ?? "live",
    startsAt: 0,
    checkInOpensAt: 0,
    checkInClosesAt: 0,
    timeZone: "America/New_York",
    teamCount: 4,
    maxTeams: 8,
    teamSize: { min: 5, target: 6, max: 10 },
    formatLine: "",
    keyArtUrl: null,
    thumbUrl: null,
    champion: null,
    finalScore: null,
    rules: null,
    teams: [],
    freeAgents: [],
    stages: [rr, fin],
    me: { ...ME, ...me },
    version: 1
  };
}

const HOME: Where = { inGame: false, serverId: null, viaMatch: null, wasIn: () => false };
const OTHER_GAME: Where = { inGame: true, serverId: "ab-qp1", viaMatch: null, wasIn: () => false };

const played = match("m1", HMM, RED, "done", { winner: "a", games: [{ n: 1, scoreA: 150, scoreB: 90, state: "done", recordId: null }] });
const rooms = { mainRoom: MAIN, backupRoom: BACKUP, activeRoom: "main" as const, backupVotes: { a: false, b: false }, interrupted: null };

// ---- the panel ---------------------------------------------------------------------------------

test("the first match ahead is scheduled: the opponent and its time", () => {
  const p = panelOf(event([match("m2", TDM, HMM, "scheduled")], { matchId: "m2" }, { state: "ready" }), HOME);
  assert.equal(p?.kind, "scheduled");
  assert.equal(p?.opponentName, "Tidemark");
  assert.equal(p?.kind === "scheduled" && p.at, 1_800_000_000);
});

test("the panel carries the organiser's announcement, also over another game", () => {
  const e = { ...event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2" }), announcement: { text: "  Round 2 at 19:40.  ", at: 1_800_000_100, by: "" } };
  assert.deepEqual(panelOf(e, HOME)?.announcement, { text: "Round 2 at 19:40.", at: 1_800_000_100, by: "" });
  assert.equal(panelOf(e, OTHER_GAME)?.kind, "elsewhere");
  assert.equal(panelOf(e, OTHER_GAME)?.announcement?.text, "Round 2 at 19:40.");
  assert.equal(panelOf({ ...e, announcement: null }, HOME)?.announcement, null);
});

test("a next match after one played is between matches, with the team's place", () => {
  const p = panelOf(event([played, match("m2", TDM, HMM, "scheduled")], { matchId: "m2" }), HOME);
  assert.equal(p?.kind, "between");
  assert.equal(p?.kind === "between" && p.place, 3);
});

test("a ready match on the menu is ready, with the main room active and the backup the other", () => {
  const p = panelOf(event([played, match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2" }), HOME);
  assert.equal(p?.kind, "ready");
  if (p?.kind !== "ready") return;
  assert.equal(p.active?.name, "NJ Tournament 1");
  assert.equal(p.otherIs, "backup");
  assert.equal(p.side, "b");
  assert.equal(p.canJoin, true);
});

test("in another game the ready match is an offer (elsewhere); in its own room, nothing", () => {
  const e = event([match("m2", TDM, HMM, "live", rooms)], { matchId: "m2" });
  assert.equal(panelOf(e, OTHER_GAME)?.kind, "elsewhere");
  assert.equal(panelOf(e, { ...OTHER_GAME, serverId: "nj-t1" }), null);
  assert.equal(panelOf(e, { ...OTHER_GAME, serverId: "lhr-t1" }), null, "the backup room is the match too");
  assert.equal(panelOf(e, { ...OTHER_GAME, serverId: null, viaMatch: "m2" }), null, "a bare address room, joined for the match");
});

test("joined for the match, and the organizer moved it to another room: the offer to go there", () => {
  const m = { ...match("m2", TDM, HMM, "ready", rooms), activeRoom: "main" as const };
  const e = event([m], { matchId: "m2" });
  assert.equal(panelOf(e, { ...OTHER_GAME, serverId: "nj-t9", viaMatch: "m2" })?.kind, "elsewhere");
  assert.equal(panelOf(e, { ...OTHER_GAME, serverId: "nj-t1", viaMatch: "m2" }), null, "still in its room");
  assert.equal(panelOf(event([{ ...m, activeRoom: null }], { matchId: "m2" }), { ...OTHER_GAME, serverId: "nj-t9", viaMatch: "m2" }), null, "a room outside the pair");
});

test("a match is over once it is decided, for a player who stays in its room", () => {
  const e = event([match("m2", TDM, HMM, "done", rooms), match("m3", TDM, HMM, "ready", rooms)], { matchId: "m3" });
  assert.equal(matchOver([e], "m2"), true);
  assert.equal(matchOver([e], "m3"), false);
  assert.equal(matchOver([e], null), false);
});

test("left the match's room: disconnected (REJOIN), never ready again for an auto-move", () => {
  const e = event([match("m2", TDM, HMM, "live", rooms)], { matchId: "m2" });
  assert.equal(panelOf(e, { ...HOME, wasIn: (id) => id === "m2" })?.kind, "disconnected");
});

test("the backup made active: GO TO MATCH takes it, the main room is the other; the key changes", () => {
  const main = panelOf(event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2" }), HOME)!;
  const p = panelOf(event([match("m2", TDM, HMM, "ready", { ...rooms, activeRoom: "backup" })], { matchId: "m2" }), HOME)!;
  assert.equal(p.kind === "ready" && p.active?.name, "London Tournament 1");
  assert.equal(p.kind === "ready" && p.otherIs, "main");
  assert.notEqual(readyKey(main), readyKey(p));
});

test("a captain sees the other captain's vote and the interrupted score from their own side", () => {
  const m = match("m2", TDM, HMM, "live", { ...rooms, backupVotes: { a: true, b: false }, interrupted: { scoreA: 64, scoreB: 52 } });
  const p = panelOf(event([m], { matchId: "m2", role: "captain" }), HOME)!;
  assert.equal(p.kind, "ready");
  if (p.kind !== "ready") return;
  assert.equal(p.captain, true);
  assert.equal(p.theirVote, true);
  assert.equal(p.myVote, false);
  assert.deepEqual(p.interrupted, { mine: 52, theirs: 64 });
});

test("an unclaimed name cannot join; the open help request rides along", () => {
  const p = panelOf(event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2", canJoin: false, helpId: "h1" }), HOME)!;
  assert.equal(p.kind === "ready" && p.canJoin, false);
  assert.equal(p.helpId, "h1");
});

test("out of the final once it is set: done, with the place and the final on", () => {
  const f = match("f1", TDM, RED, "live");
  const p = panelOf(event([played], { matchId: null }, { finalMatch: f, rrDone: true }), HOME)!;
  assert.equal(p.kind, "done");
  if (p.kind !== "done") return;
  assert.equal(p.place, 3);
  assert.equal(p.finalOn, true);
  assert.equal(p.won, false);
});

test("the final won: done, 1st, won", () => {
  const f = match("f1", HMM, TDM, "done", { winner: "a" });
  const p = panelOf(event([played], { matchId: null }, { finalMatch: f, rrDone: true }), HOME)!;
  assert.equal(p.kind === "done" && p.won, true);
  assert.equal(placeOf(event([played], {}, { finalMatch: f, rrDone: true }), "tdm"), 2);
});

test("matches done for now while others play: between with no next match", () => {
  const p = panelOf(event([played, match("m9", RED, RAGU, "live")], { matchId: null }), HOME)!;
  assert.equal(p.kind, "between");
  assert.equal(p.match, null);
});

test("no team, no schedule, no session: no panel", () => {
  assert.equal(panelOf(event([], { teamId: null, freeAgentId: "fa" }), HOME), null);
  assert.equal(panelOf(event([], { matchId: null }, { state: "check_in" }), HOME), null);
  assert.equal(panelOf({ ...event([]), me: null }, HOME), null);
});

test("the urgent panel first: a room waiting beats a schedule beats a result", () => {
  const ready = panelOf(event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2" }), HOME);
  const sched = panelOf(event([match("m2", TDM, HMM, "scheduled")], { matchId: "m2" }, { state: "ready" }), HOME);
  assert.equal(pickPanel([sched, null, ready])?.kind, "ready");
  assert.equal(pickPanel([null, sched])?.kind, "scheduled");
  assert.equal(pickPanel([null]), null);
});

test("a match from the stream replaces its copy; an unknown one changes nothing", () => {
  const e = event([match("m2", TDM, HMM, "live", rooms)]);
  const next = applyMatch(e, match("m2", TDM, HMM, "live", { ...rooms, games: [{ n: 1, scoreA: 12, scoreB: 9, state: "live", recordId: null }] }));
  assert.equal(next.stages[0].matches[0].games[0].scoreA, 12);
  assert.equal(applyMatch(e, match("zz", TDM, HMM, "live")), e);
});

// ---- following -----------------------------------------------------------------------------------

function rig(lists: MyEvents[]) {
  const calls = { mine: 0, reads: [] as string[], opened: [] as string[], closed: [] as string[] };
  const streams = new Map<string, { changed: () => void; match: (m: Match) => void }>();
  const pending: Array<{ slug: string; resolve: (d: TournamentDetail) => void }> = [];
  const timers = new Map<number, () => void>();
  let nextTimer = 1;
  let updates: TournamentDetail[][] = [];
  let listAt = 0;
  const deps: FollowDeps = {
    mine: async () => {
      calls.mine++;
      return lists[Math.min(listAt++, lists.length - 1)];
    },
    event: (slug) =>
      new Promise((resolve) => {
        calls.reads.push(slug);
        pending.push({ slug, resolve });
      }),
    watch: (slug, changed, onMatch) => {
      calls.opened.push(slug);
      streams.set(slug, { changed, match: onMatch });
      return () => {
        calls.closed.push(slug);
        streams.delete(slug);
      };
    },
    setTimer: (fn) => {
      const id = nextTimer++;
      timers.set(id, fn);
      return id;
    },
    clearTimer: (id) => void timers.delete(id),
    onUpdate: (events) => updates.push(events)
  };
  const settle = () => new Promise((r) => setTimeout(r, 0));
  const answer = async (slug: string, d: TournamentDetail = { ...event([match("m2", TDM, HMM, "live", rooms)]), slug }) => {
    const i = pending.findIndex((p) => p.slug === slug);
    assert.ok(i >= 0, "a read of " + slug + " is out");
    pending.splice(i, 1)[0].resolve(d);
    await settle();
  };
  const tick = async () => {
    const [id, fn] = [...timers.entries()][0];
    timers.delete(id);
    fn();
    await settle();
  };
  return { deps, calls, streams, pending, answer, tick, settle, timers, last: () => updates[updates.length - 1], clearUpdates: () => (updates = []) };
}

const LIST = (...slugs: string[]): MyEvents => ({ events: slugs.map((slug) => ({ slug, state: "live", teamId: "hmm", matchId: null })) });

test("no event listed: no stream and no event read", async () => {
  const r = rig([LIST()]);
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  assert.equal(r.calls.mine, 1);
  assert.deepEqual(r.calls.opened, []);
  assert.deepEqual(r.calls.reads, []);
  assert.equal(r.timers.size, 1, "the list is asked again later");
  f.stop();
  assert.equal(r.timers.size, 0);
});

test("one stream per event, one read each; the stream's opening change needs no second read", async () => {
  const r = rig([LIST("ladle-184")]);
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  assert.deepEqual(r.calls.opened, ["ladle-184"]);
  assert.deepEqual(r.calls.reads, ["ladle-184"]);
  r.streams.get("ladle-184")!.changed(); // the live source says `changed` on open
  await r.answer("ladle-184");
  assert.deepEqual(r.calls.reads, ["ladle-184"], "no second read for the open");
  assert.equal(r.last()?.length, 1);
});

test("a change reads the event again; changes during a read make one more read, not one each", async () => {
  const r = rig([LIST("ladle-184")]);
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  await r.answer("ladle-184");
  const s = r.streams.get("ladle-184")!;
  s.changed();
  assert.equal(r.calls.reads.length, 2);
  s.changed();
  s.changed();
  assert.equal(r.calls.reads.length, 2, "one read out at a time");
  await r.answer("ladle-184");
  assert.equal(r.calls.reads.length, 3, "then one more");
  await r.answer("ladle-184");
  assert.equal(r.pending.length, 0);
});

test("a match event updates the event in place without a read", async () => {
  const r = rig([LIST("ladle-184")]);
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  await r.answer("ladle-184");
  r.streams.get("ladle-184")!.match(match("m2", TDM, HMM, "live", { ...rooms, games: [{ n: 1, scoreA: 40, scoreB: 30, state: "live", recordId: null }] }));
  assert.equal(r.calls.reads.length, 1);
  assert.equal(r.last()[0].stages[0].matches[0].games[0].scoreA, 40);
});

test("an event that leaves the list loses its stream; stop closes the rest", async () => {
  const r = rig([LIST("ladle-184", "sbt-12"), LIST("sbt-12")]);
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  assert.deepEqual(r.calls.opened, ["ladle-184", "sbt-12"]);
  await r.answer("ladle-184");
  await r.answer("sbt-12");
  await r.tick(); // the next list read
  assert.deepEqual(r.calls.closed, ["ladle-184"]);
  assert.deepEqual(f.following(), ["sbt-12"]);
  assert.equal(r.calls.opened.length, 2, "the event kept is not opened again");
  await r.answer("sbt-12"); // each list read reads the events kept, once
  f.stop();
  assert.deepEqual(r.calls.closed, ["ladle-184", "sbt-12"]);
  assert.equal(r.streams.size, 0);
});

test("a finished event in the list is not followed", async () => {
  const r = rig([{ events: [{ slug: "ladle-183", state: "finished", teamId: "hmm", matchId: null }] }]);
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  assert.deepEqual(r.calls.opened, []);
});

test("a failed list read keeps the streams as they are", async () => {
  const r = rig([LIST("ladle-184")]);
  let fail = false;
  const mine = r.deps.mine;
  r.deps.mine = () => (fail ? Promise.reject(new Error("down")) : mine());
  const f = createFollow(r.deps);
  f.start();
  await r.settle();
  await r.answer("ladle-184");
  fail = true;
  await r.tick();
  assert.deepEqual(f.following(), ["ladle-184"]);
  assert.deepEqual(r.calls.closed, []);
});

// ---- folding -----------------------------------------------------------------------------------

test("a folded panel stays folded in its state; a new state opens it; over a game it never folds", () => {
  const scheduled = panelOf(event([match("m2", TDM, HMM, "scheduled")], { matchId: "m2" }, { state: "ready" }), HOME)!;
  const ready = panelOf(event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2" }), HOME)!;
  const folds = fold({}, scheduled, true);
  assert.equal(isFolded(folds, scheduled), true);
  assert.equal(isFolded(folds, ready), false); // scheduled -> ready: open again
  const readyFolded = fold(folds, ready, true);
  assert.equal(isFolded(readyFolded, ready), true);
  assert.equal(isFolded(fold(readyFolded, ready, false), ready), false);
  assert.equal(isFolded(readyFolded, { ...ready, kind: "elsewhere" }), false);
  assert.equal(isFolded(readyFolded, null), false);
});

// ---- the live poll (a stream that is down leaves the panel stale for 25 s at most) ----

test("needsPoll: only while my team's match is ready or live", () => {
  assert.equal(needsPoll(event([match("m2", TDM, HMM, "live")], { matchId: "m2" })), true);
  assert.equal(needsPoll(event([match("m2", TDM, HMM, "ready")], { matchId: "m2" })), true);
  assert.equal(needsPoll(event([match("m2", TDM, HMM, "scheduled")], { matchId: "m2" })), false);
  assert.equal(needsPoll(event([match("m2", TDM, HMM, "live")], { matchId: null })), false);
  assert.equal(needsPoll(event([match("m2", TDM, HMM, "live")], { matchId: "m2", teamId: null })), false);
});

test("a ready or live match reads its event again every 25 s; none once it is over", async () => {
  const r = rig([LIST("ladle-184")]);
  const f = createFollow(r.deps, 240000, 25000);
  f.start();
  await r.settle();
  const live = { ...event([match("m2", TDM, HMM, "live", rooms)], { matchId: "m2" }) };
  await r.answer("ladle-184", live);
  assert.equal(r.timers.size, 2, "the list's timer and the poll");
  // the poll is the newest timer
  const [pollId, pollFn] = [...r.timers.entries()][1];
  r.timers.delete(pollId);
  pollFn();
  await r.settle();
  assert.equal(r.calls.reads.length, 2, "the poll read the event");
  await r.answer("ladle-184", event([match("m2", TDM, HMM, "done", rooms)], { matchId: "m2" }));
  assert.equal(r.timers.size, 1, "no poll once the match is done");
  f.stop();
  assert.equal(r.timers.size, 0);
});

test("a failed read keeps the poll going while the match was live", async () => {
  const r = rig([LIST("ladle-184")]);
  let n = 0;
  const failing = { ...r.deps, event: (slug: string) => (n++ === 0 ? r.deps.event(slug) : Promise.reject(new Error("502"))) };
  const f = createFollow(failing, 240000, 25000);
  f.start();
  await r.settle();
  await r.answer("ladle-184", event([match("m2", TDM, HMM, "live", rooms)], { matchId: "m2" }));
  const [pollId, pollFn] = [...r.timers.entries()][1];
  r.timers.delete(pollId);
  pollFn();
  await r.settle();
  assert.equal(r.timers.size, 2, "asked again in 25 s");
  f.stop();
});

test("the panel offers ADD A PLAYER to the captain only, and only when the platform says so", () => {
  const where: Where = { inGame: false, serverId: null, viaMatch: null, wasIn: () => false };
  const m = [match("m2", TDM, HMM, "scheduled")];
  assert.equal(panelOf(event(m, { matchId: "m2", role: "captain", canAddPlayers: true }), where)?.canAddPlayers, true);
  assert.equal(panelOf(event(m, { matchId: "m2", role: "captain" }), where)?.canAddPlayers, false, "an older platform: absent");
  assert.equal(panelOf(event(m, { matchId: "m2", role: "player", canAddPlayers: true }), where)?.canAddPlayers, false);
  assert.equal(panelOf(event(m, { matchId: "m2", role: "captain", canAddPlayers: true }), where)?.teamId, "hmm");
});

// ---- the estimate -----------------------------------------------------------------------------

test("etaLines: what a scheduled match waits for, and about when it starts", () => {
  const now = 1_800_000_000 * 1000;
  const w = match("m1", TDM, RED, "live", { games: [{ n: 1, scoreA: 64, scoreB: 52, state: "live", recordId: null }] });
  const mine = match("m2", HMM, RAGU, "scheduled", { waitingOn: "m1", expectedAt: 1_800_000_000 + 8 * 60 });
  const e = event([w, mine]);
  assert.deepEqual(etaLines(e, mine, now), [
    { key: "tour.eta.waitLive", vars: { a: "Tidemark", b: "Driftglass", sa: 64, sb: 52, limit: 150 } },
    { key: "tour.eta.min", vars: { n: 8 } }
  ]);
});

test("etaLines: a series says its game and series; a ready one waits to start; soon, later, none", () => {
  const now = 1_800_000_000 * 1000;
  const fin = match("f1", TDM, RED, "live", { seriesA: 1, games: [{ n: 1, scoreA: 100, scoreB: 80, state: "done", recordId: null }, { n: 2, scoreA: 10, scoreB: 30, state: "live", recordId: null }] });
  const a = match("m2", HMM, RAGU, "scheduled", { waitingOn: "f1", expectedAt: 1_800_000_000 + 30 });
  assert.deepEqual(etaLines(event([a], {}, { finalMatch: fin }), a, now), [
    { key: "tour.eta.waitLiveSeries", vars: { a: "Tidemark", b: "Driftglass", n: 2, sa: 10, sb: 30, limit: 150, wa: 1, wb: 0 } },
    { key: "tour.eta.soon", vars: {} }
  ]);
  const r = match("m1", TDM, RED, "ready");
  const b = match("m3", HMM, RAGU, "scheduled", { waitingOn: "m1", expectedAt: 1_800_000_000 + 3 * 3600 });
  assert.deepEqual(etaLines(event([r, b]), b, now), [
    { key: "tour.eta.waitReady", vars: { a: "Tidemark", b: "Driftglass" } },
    { key: "tour.eta.at", vars: { at: 1_800_000_000 + 3 * 3600 } }
  ]);
  // an older platform: no fields; the schedule's time is said elsewhere, and with none, "none"
  const old = match("m4", HMM, RAGU, "scheduled");
  assert.deepEqual(etaLines(event([old]), old, now), []);
  const bare = match("m5", HMM, RAGU, "scheduled", { startsAt: null });
  assert.deepEqual(etaLines(event([bare]), bare, now), [{ key: "tour.eta.none", vars: {} }]);
  // a waited-on match that is over says nothing; a live one says nothing about itself
  const over = match("m6", TDM, RED, "done");
  const c = match("m7", HMM, RAGU, "scheduled", { waitingOn: "m6", expectedAt: null });
  assert.deepEqual(etaLines(event([over, c]), c, now), []);
  assert.deepEqual(etaLines(event([over]), match("m8", HMM, RAGU, "live"), now), []);
});

test("minutesTo rounds and never goes below 0", () => {
  assert.equal(minutesTo(1000 + 90, 1000 * 1000), 2);
  assert.equal(minutesTo(900, 1000 * 1000), 0);
});

test("in the match's room on another client: no panel; a page that left the room itself still gets REJOIN", () => {
  const me = { matchId: "m2", rosterEntryId: "w1", presence: { room: "main" as const, inRoom: ["w3", "w1"], total: 4 } };
  const e = event([match("m2", TDM, HMM, "ready", rooms)], me);
  assert.equal(panelOf(e, HOME), null);
  assert.equal(panelOf(e, OTHER_GAME), null);
  assert.equal(panelOf(e, { ...HOME, wasIn: () => true })?.kind, "disconnected");
  assert.equal(panelOf(event([match("m2", TDM, HMM, "ready", rooms)], { ...me, rosterEntryId: "w2" }), HOME)?.kind, "ready");
});

test("presenceOf: my team's names in the room and not yet, in roster order", () => {
  const e = event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2", presence: { room: "main", inRoom: ["w3", "w1"], total: 4 } });
  e.teams = [{ ...HMM, seed: 1, checkedIn: true, waiting: false, notFull: false, captainName: "a", roster: ["a", "b", "c", "d"].map((n, i) => ({ id: "w" + i, name: n, role: "player" as const, claimed: true, isCaptain: i === 0 })) }];
  assert.deepEqual(presenceOf(e), { inRoom: ["b", "d"], away: ["a", "c"], total: 4 });
  const where: Where = { inGame: false, serverId: null, viaMatch: null, wasIn: () => false };
  const p = panelOf(e, where);
  assert.equal(p?.kind, "ready");
  assert.deepEqual(p && p.kind === "ready" ? p.presence?.inRoom : null, ["b", "d"]);
  assert.equal(presenceOf(event([match("m2", TDM, HMM, "ready")], { matchId: "m2" })), null, "an older platform: none");
});

// ---- S4: the board follows the next match in the same room; the join's retry ------------------------

test("nextMatchHere: my next match when it is ready or live in the room this game runs in", () => {
  const done = match("m1", TDM, HMM, "done", rooms);
  const next = match("m2", HMM, RAGU, "ready", rooms);
  const e = event([done, next], { matchId: "m2" });
  assert.equal(nextMatchHere(e, "m1", "nj-t1"), "m2");
  assert.equal(nextMatchHere(e, "m1", "lhr-t1"), "m2", "its backup room too");
  assert.equal(nextMatchHere(e, "m1", "elsewhere"), null, "another room: the panel moves the player");
  assert.equal(nextMatchHere(e, "m2", "nj-t1"), null, "already followed");
  assert.equal(nextMatchHere(e, "zz", "nj-t1"), null, "a match of another event");
  assert.equal(nextMatchHere(event([done, match("m2", HMM, RAGU, "scheduled", rooms)], { matchId: "m2" }), "m1", "nj-t1"), null, "not started yet");
  assert.equal(nextMatchHere(e, "m1", null), null, "an address room: not known");
});

test("the panel knows a desktop-only event (clients desktop); absent or any: not", () => {
  const where: Where = { inGame: false, serverId: null, viaMatch: null, wasIn: () => false };
  const e = event([match("m2", TDM, HMM, "ready", rooms)], { matchId: "m2" });
  assert.equal(panelOf(e, where)?.desktopOnly, false);
  assert.equal(panelOf({ ...e, clients: "any" }, where)?.desktopOnly, false);
  assert.equal(panelOf({ ...e, clients: "desktop" }, where)?.desktopOnly, true);
});

test("a reload in the middle of a match: the tab's sessionStorage keeps REJOIN", () => {
  const kept = new Map<string, string>();
  const g = globalThis as { sessionStorage?: unknown };
  g.sessionStorage = { getItem: (k: string) => kept.get(k) ?? null, setItem: (k: string, v: string) => void kept.set(k, v) };
  try {
    const me = { matchId: "m7", rosterEntryId: "w1", presence: { room: "main" as const, inRoom: ["w1"], total: 4 } };
    const e = event([match("m7", TDM, HMM, "live", rooms)], me);
    assert.equal(panelOf(e, HOME), null, "not played here yet: another client");
    assert.equal(panelOf(e, { ...OTHER_GAME, serverId: "nj-t1" }), null, "in the room");
    // the reload: App's own list is empty again, the heartbeat still names the player
    assert.equal(panelOf(e, HOME)?.kind, "disconnected");
  } finally {
    delete g.sessionStorage;
  }
  // with no storage nothing is kept
  const e = event([match("m8", TDM, HMM, "live", rooms)], { matchId: "m8", rosterEntryId: "w1", presence: { room: "main" as const, inRoom: ["w1"], total: 4 } });
  panelOf(e, { ...OTHER_GAME, serverId: "nj-t1" });
  assert.equal(panelOf(e, HOME), null);
});

// ---- one player a side ---------------------------------------------------------------

const TERN = team("tern", "Tern");
const PIKE = team("pike", "Pike");

function solo(rounds: Match[][], me: Partial<Me> = {}): TournamentDetail {
  const matches = rounds.flatMap((list, r) => list.map((m, i) => ({ ...m, stageId: "br", round: r + 1, slot: i, label: r === 0 ? "Semifinal" : "Final", bestOf: 3 })));
  const e = event([], me);
  return { ...e, mode: "sumo_1v1", entry: "players", teamSize: { min: 1, target: 1, max: 1 }, format: { kind: "single_elimination", bestOf: 3, scoreLimit: 600, places: 64, seeds: 0 }, stages: [{ id: "br", kind: "bracket", name: "Bracket", state: "live", tieBreakNeeded: false, standings: null, matches }] };
}

test("1v1: a won match and an open one: my next opponent is the winner of that match", () => {
  const e = solo([[match("a1", HMM, TERN, "done", { winner: "a", seriesA: 2 }), match("a2", PIKE, RED, "live", rooms)], [match("b1", HMM, null, "scheduled")]]);
  const p = panelOf(e, HOME);
  assert.equal(p?.kind, "between");
  assert.equal(p?.match?.id, "b1");
  assert.deepEqual(p?.solo?.winnerOf, { a: "Pike", b: "Driftglass" });
  assert.equal(p?.waitingOn?.id, "a2");
  assert.equal(p?.solo?.lost, null);
});

test("1v1: a lost match ends my event at once, while the bracket goes on", () => {
  const e = solo([[match("a1", HMM, TERN, "done", { winner: "b", seriesB: 2 }), match("a2", PIKE, RED, "live", rooms)], [match("b1", TERN, null, "scheduled")]]);
  const p = panelOf(e, HOME);
  assert.equal(p?.kind, "done");
  assert.deepEqual(p?.solo?.lost, { by: "Tern", label: "Semifinal", final: false });
  assert.equal(p?.kind === "done" && p.won, false);
});

test("1v1: the final won, and the final lost", () => {
  const e = (w: "a" | "b") => ({ ...solo([[match("a1", HMM, TERN, "done", { winner: "a" }), match("a2", PIKE, RED, "done", { winner: "a" })], [match("b1", HMM, PIKE, "done", { winner: w })]]), state: "finished" as const });
  const won = panelOf(e("a"), HOME);
  assert.equal(won?.kind === "done" && won.won, true);
  const lost = panelOf(e("b"), HOME);
  assert.equal(lost?.kind === "done" && lost.won, false);
  assert.equal(lost?.solo?.lost?.final, true);
});

test("a team event has no 1v1 part", () => {
  assert.equal(panelOf(event([match("m2", TDM, HMM, "scheduled")], { matchId: "m2" }), HOME)?.solo, null);
});
