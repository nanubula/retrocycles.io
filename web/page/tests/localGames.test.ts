// Recent games: rounds grouped into sessions, the size cap, the public chat kept
// (src/platform/localGamesModel.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { oneRoundEach, localMatches, MatchWatch, base64Size, chatLineOf, continues, modeOf, overCap, placeRound, summaryOf, youWon, SESSION_GAP_MS, type LocalRound, type LocalSession, type RecordRoundEvent } from "../src/platform/localGamesModel.ts";

const T0 = 1_800_000_000; // seconds

function ev(over: Partial<RecordRoundEvent> = {}): RecordRoundEvent {
  return {
    serial: 1,
    unixTime: T0,
    map: "Anonymous/polygon/regular/square-1.0.1.aamap.xml",
    server: "Room A",
    address: "wss://a.example/1",
    self: { id: 7, name: "Cycler", score: 3, team: "Team blue", spectating: false },
    start: 0,
    end: 60,
    winner: "Team blue",
    players: 8,
    bytes: "QUJDREVGR0g=", // 8 bytes
    ...over
  };
}

let ids = 0;
const newId = () => "s" + ++ids;

test("base64Size counts the decoded bytes", () => {
  assert.equal(base64Size("QUJDREVGR0g="), 8);
  assert.equal(base64Size("QUI="), 2);
  assert.equal(base64Size("QQ=="), 1);
  assert.equal(base64Size(""), 0);
});

test("the first round starts a session", () => {
  const { session, isNew } = placeRound([], ev(), [], "quick", newId);
  assert.equal(isNew, true);
  assert.equal(session.rounds.length, 1);
  assert.equal(session.mode, "deathmatch");
  assert.equal(session.startedAt, T0 * 1000);
  assert.equal(session.endedAt, (T0 + 60) * 1000);
  assert.equal(session.self, "Cycler");
  assert.equal(session.size, 8);
  assert.equal(session.keep, false);
});

test("the next round on the same server continues the session", () => {
  const a = placeRound([], ev(), [], null, newId).session;
  const { session, isNew } = placeRound([a], ev({ serial: 2, unixTime: T0 + 65 }), [], null, newId);
  assert.equal(isNew, false);
  assert.equal(session.id, a.id);
  assert.equal(session.rounds.length, 2);
  assert.equal(session.size, 16);
  assert.equal(session.endedAt, (T0 + 125) * 1000);
});

test("another server, or a long gap, starts a new session", () => {
  const a = placeRound([], ev(), [], null, newId).session;
  assert.equal(placeRound([a], ev({ serial: 2, unixTime: T0 + 70, server: "Room B", address: "wss://b.example/1" }), [], null, newId).isNew, true);
  const late = T0 + 60 + SESSION_GAP_MS / 1000 + 1;
  assert.equal(placeRound([a], ev({ serial: 2, unixTime: late }), [], null, newId).isNew, true);
  assert.equal(continues(a, { server: "Room A", address: "wss://a.example/1", unixTime: T0 + 60 + SESSION_GAP_MS / 1000 }), true);
});

test("only the newest session continues", () => {
  const old = placeRound([], ev({ unixTime: T0 - 3600 }), [], null, newId).session;
  const other = placeRound([old], ev({ unixTime: T0 - 600, server: "Room B", address: "b" }), [], null, newId).session;
  const { isNew } = placeRound([old, other], ev({ unixTime: T0 - 3500 }), [], null, newId);
  assert.equal(isNew, true);
});

test("the same round twice is kept once", () => {
  const a = placeRound([], ev(), [], null, newId).session;
  assert.equal(placeRound([a], ev(), [], null, newId).session.rounds.length, 1);
});

test("a restarted client's round 1 in the same session takes the next free number, with its chat", () => {
  const a = placeRound([], ev(), [], null, newId).session;
  const b = placeRound([a], ev({ serial: 2, unixTime: T0 + 65 }), [], null, newId).session;
  const line = { session: 0, clock: 0, round: 1, t: 1, kind: "chat", text: "hi" };
  // the client started again: its counter is at 1, the round is a new one
  const c = placeRound([b], ev({ serial: 1, unixTime: T0 + 140 }), [line], null, newId);
  assert.equal(c.isNew, false);
  assert.equal(c.serial, 3);
  assert.deepEqual(c.session.rounds.map((r) => r.serial), [1, 2, 3]);
  assert.equal(c.session.chat.at(-1)?.round, 3);
  // the same event again (a reload) is kept once, under the number it got
  const d = placeRound([c.session], ev({ serial: 1, unixTime: T0 + 140 }), [line], null, newId);
  assert.equal(d.serial, 3);
  assert.equal(d.session.rounds.length, 3);
  assert.equal(d.session.chat.length, 1);
});

test("the mode: the page's, else a guess from the map", () => {
  assert.equal(modeOf("fort", "x"), "fortress");
  assert.equal(modeOf("custom", "x"), "1v1");
  assert.equal(modeOf("browser", "Z-Man/fortress/for_old_clients-0.1.0.aamap.xml"), "fortress");
  assert.equal(modeOf(null, "Someone/sumo/arena.aamap.xml"), "sumo");
  assert.equal(modeOf(null, "Anonymous/polygon/regular/square-1.0.1.aamap.xml"), null);
});

function session(id: string, endedAt: number, size: number, keep = false): LocalSession {
  return { id, server: "", address: "", mode: null, startedAt: endedAt - 1000, endedAt, self: "", rounds: [], chat: [], keep, size };
}

test("the cap deletes the oldest sessions first, down to the cap", () => {
  const list = [session("new", 3, 40), session("old", 1, 40), session("mid", 2, 40)];
  assert.deepEqual(overCap(list, 100, null), ["old"]);
  assert.deepEqual(overCap(list, 40, null), ["old", "mid"]);
  assert.deepEqual(overCap(list, 120, null), []);
});

test("the cap never deletes a kept session or the one being recorded", () => {
  const list = [session("new", 3, 40), session("old", 1, 40, true), session("mid", 2, 40)];
  assert.deepEqual(overCap(list, 40, null), ["mid", "new"]);
  assert.deepEqual(overCap(list, 40, "mid"), ["new"]);
  // nothing else can go: the rest stays over the cap
  assert.deepEqual(overCap([session("a", 1, 500, true), session("b", 2, 500)], 100, "b"), []);
});

test("the summary: rounds, the last known score, the time played", () => {
  const a = placeRound([], ev(), [], null, newId).session;
  const b = placeRound([a], ev({ serial: 2, unixTime: T0 + 65, self: { id: 7, name: "Cycler", score: null, team: null, spectating: true } }), [], null, newId).session;
  assert.deepEqual(summaryOf(b), { rounds: 2, score: 3, seconds: 125 });
});

test("only public lines of a recorded round are kept", () => {
  const e = { text: "Cycler: hi", playerId: 7, gameTime: 12.5, recordRound: 3 };
  assert.deepEqual(chatLineOf("say", e, 0), { session: 0, clock: 0, round: 3, t: 12.5, kind: "chat", text: "Cycler: hi", player: 7 });
  assert.equal(chatLineOf("team", e, 0), null);
  assert.equal(chatLineOf("whisper", e, 0), null);
  assert.equal(chatLineOf("say", { ...e, recordRound: null }, 0), null);
  assert.equal(chatLineOf("say", { ...e, playerId: null }, 0), null);
  assert.equal(chatLineOf("say", { ...e, gameTime: undefined }, 0), null);
});

test("chat lines count against the cap", () => {
  const line = chatLineOf("say", { text: "Cycler: hi", playerId: 7, gameTime: 1, recordRound: 1 }, 0)!;
  const s = placeRound([], ev(), [line], null, newId).session;
  assert.ok(s.size > 8);
  assert.equal(s.chat.length, 1);
});

test("youWon: the winning team is the player's own, colour codes aside; never while watching", () => {
  const r: LocalRound = { serial: 1, unixTime: 0, map: "m", length: 60, winner: "0xffcc00Team gold", score: 3, team: "Team gold", spectating: false, players: 6, size: 1 };
  assert.equal(youWon(r), true);
  assert.equal(youWon({ ...r, winner: "Team blue" }), false);
  assert.equal(youWon({ ...r, winner: null }), false);
  assert.equal(youWon({ ...r, team: null }), false);
  assert.equal(youWon({ ...r, spectating: true }), false);
});

test("a round that still runs is kept once, the longer one, and its end takes its place", () => {
  const line = (round: number) => chatLineOf("say", { text: "Cycler: hi", playerId: 7, gameTime: 1, recordRound: round }, 0)!;
  const a = placeRound([], ev({ end: 20, winner: null, joined: true, ended: false, running: true }), [line(1)], "quick", newId);
  assert.equal(a.session.rounds[0].cut, true);
  // more of it
  const b = placeRound([a.session], ev({ end: 50, winner: null, ended: false, running: true, bytes: "QUJDREVGR0hJSg==" }), [line(1), line(1)], "quick", newId);
  assert.equal(b.session.rounds.length, 1);
  assert.equal(b.serial, 1);
  assert.equal(b.session.rounds[0].length, 50);
  assert.equal(b.session.rounds[0].size, 10);
  assert.equal(b.session.chat.length, 2);
  // less of it (late): nothing is written
  assert.equal(placeRound([b.session], ev({ end: 20, ended: false }), [], "quick", newId).kept, true);
  // its end
  const c = placeRound([b.session], ev({ end: 60, ended: true }), [line(1), line(1), line(1)], "quick", newId);
  assert.equal(c.session.rounds.length, 1);
  assert.equal(c.session.rounds[0].cut, undefined);
  assert.equal(c.session.rounds[0].winner, "Team blue");
  assert.equal(c.session.chat.length, 3);
  assert.equal(c.session.endedAt, (T0 + 60) * 1000);
});

test("a round left, then the room joined again: two rounds of one session", () => {
  const a = placeRound([], ev({ end: 30, ended: false }), [], "quick", newId).session;
  const b = placeRound([a], ev({ serial: 2, unixTime: T0 + 45, end: 90, start: 45, joined: true }), [], "quick", newId);
  assert.equal(b.isNew, false);
  assert.equal(b.session.rounds.length, 2);
});

test("a session is one visit: no gap ends it, leaving the server does, and the name of the room does not matter", () => {
  const a = placeRound([], ev({ visit: "v1" }), [], "fort", newId).session;
  assert.equal(a.visit, "v1");
  // an hour later in the same visit, the room's name not known this time
  const b = placeRound([a], ev({ serial: 2, unixTime: T0 + 3600, server: "", visit: "v1" }), [], "fort", newId);
  assert.equal(b.isNew, false);
  assert.equal(b.session.rounds.length, 2);
  // left and back at once
  const c = placeRound([b.session], ev({ serial: 3, unixTime: T0 + 3665, visit: "v2" }), [], "fort", newId);
  assert.equal(c.isNew, true);
  assert.notEqual(c.session.id, b.session.id);
  // a late event of the first visit still goes to it
  const d = placeRound([b.session, c.session], ev({ serial: 4, unixTime: T0 + 3662, visit: "v1" }), [], "fort", newId);
  assert.equal(d.session.id, b.session.id);
  // a round of which the visit is not known never goes into a visit
  assert.equal(placeRound([b.session], ev({ serial: 5, unixTime: T0 + 3662 }), [], "fort", newId).isNew, true);
});

test("a visit's rounds are numbered by match; a running round keeps its number", () => {
  let s = placeRound([], ev({ visit: "v" }), [], "fort", newId).session;
  s = placeRound([s], ev({ serial: 2, unixTime: T0 + 65, visit: "v" }), [], "fort", newId).session;
  s = placeRound([s], ev({ serial: 3, unixTime: T0 + 130, visit: "v", startsMatch: true, end: 20, ended: false, running: true }), [], "fort", newId).session;
  s = placeRound([s], ev({ serial: 3, unixTime: T0 + 130, visit: "v", startsMatch: true }), [], "fort", newId).session;
  assert.deepEqual(s.rounds.map((r) => r.match), [1, 1, 2]);
  const ms = localMatches(s);
  assert.deepEqual(ms.map((m) => [m.n, m.first, m.rounds]), [[1, 0, 2], [2, 2, 1]]);
  assert.equal(oneRoundEach(ms), false);
  // the score over the matches, each one's last
  assert.equal(summaryOf(s).score, (s.rounds[1].score as number) + (s.rounds[2].score as number));
});

test("recorded before the matches were known: a Quick Play round is a match, else the session is one", () => {
  const r = (i: number): LocalRound => ({ serial: i, unixTime: T0 + i * 500, map: "m", length: 480, winner: null, score: i, team: null, spectating: false, players: 6, size: 1 });
  const quick = localMatches({ mode: "deathmatch", rounds: [r(1), r(2), r(3)] });
  assert.equal(quick.length, 3);
  assert.equal(oneRoundEach(quick), true);
  assert.equal(localMatches({ mode: "fortress", rounds: [r(1), r(2), r(3)] }).length, 1);
  assert.equal(oneRoundEach([{ rounds: 1 }]), false);
});

test("a match begins where the scores go back to 0 in a round's first seconds", () => {
  const w = new MatchWatch();
  const one = [{ score: 0, teamScore: 0 }, { score: 1, teamScore: 1 }];
  const none = [{ score: 0, teamScore: 0 }, { score: 0, teamScore: 0 }];
  w.round(none, 0);
  assert.equal(w.starts, false); // the first round seen
  w.scores(one, 60_000);
  w.round(one, 70_000);
  w.scores(one, 70_500);
  assert.equal(w.starts, false); // the next round of the match
  w.scores([{ score: 0, teamScore: 0 }, { score: 0, teamScore: 10 }], 71_000);
  assert.equal(w.starts, false); // a team's own points stand
  w.round(one, 100_000);
  w.scores(none, 100_700); // the server's reset, a moment after
  assert.equal(w.starts, true);
  w.scores(one, 150_000);
  assert.equal(w.starts, true);
  w.round(one, 160_000);
  w.scores(none, 190_000); // +1 and then -1 in play: no match
  assert.equal(w.starts, false);
  w.round(none, 200_000); // the reset came first
  assert.equal(w.starts, true);
  w.round(none, 260_000); // nobody scored: the match goes on
  assert.equal(w.starts, false);
  w.scores(one, 280_000);
  w.reset();
  w.round(none, 300_000); // another room
  assert.equal(w.starts, false);
});

test("a saved game's upload facts: whole-number clocks and ids, no file, no page fields", async () => {
  const { savedMeta } = await import("../src/platform/localGamesModel.ts");
  const m = savedMeta(
    { serial: 3, unixTime: 1764100000.6, map: "m", server: "S", address: "wss://x/signal/a", self: { id: 7, name: "vexa", score: 2.0, team: null, spectating: false }, start: 1.5, end: 90.25, winner: null, players: 4, bytes: "QUJD", joined: true, ended: false, visit: "v", startsMatch: true },
    1764100123987
  );
  assert.equal(m.sentAt, 1764100123);
  assert.equal(m.unixTime, 1764100001);
  assert.equal(m.serial, 3);
  assert.deepEqual(m.self, { id: 7, name: "vexa", score: 2, team: null, spectating: false });
  assert.equal(m.joined, true);
  assert.equal(m.ended, false);
  assert.equal(m.start, 1.5);
  for (const k of ["bytes", "visit", "startsMatch", "winner"]) assert.equal(k in m, false, k);
  for (const k of ["sentAt", "unixTime", "serial", "players"]) assert.ok(Number.isInteger(m[k]), k);
});

test("the only players with points leave in a round's first seconds: the match goes on", () => {
  const w = new MatchWatch();
  w.round([{ id: 1, score: 0 }, { id: 2, score: 0 }, { id: 3, score: 0 }], 0);
  w.scores([{ id: 1, score: 3 }, { id: 2, score: 0 }, { id: 3, score: 0 }], 60_000);
  w.round([{ id: 1, score: 3 }, { id: 2, score: 0 }, { id: 3, score: 0 }], 70_000);
  w.scores([{ id: 2, score: 0 }, { id: 3, score: 0 }], 71_000); // player 1 left
  assert.equal(w.starts, false);
  // a real reset: a player who had points is still there with 0
  w.scores([{ id: 2, score: 2 }, { id: 3, score: 0 }], 90_000);
  w.round([{ id: 2, score: 2 }, { id: 3, score: 0 }], 100_000);
  w.scores([{ id: 2, score: 0 }, { id: 3, score: 0 }], 100_700);
  assert.equal(w.starts, true);
});

test("recording on by default on a computer after the change; a device that recorded keeps its choice and cap", async () => {
  const { recordDefaultsChange, recordDefaultOn } = await import("../src/platform/localGamesModel.ts");
  assert.equal(recordDefaultOn(false), true);
  assert.equal(recordDefaultOn(true), false);
  // already recording: its cap stays (an absent cap was 100 and is now written as 100)
  assert.deepEqual(recordDefaultsChange({ record: "1", cap: null, done: null }, false), { done: "1", cap: "100" });
  assert.deepEqual(recordDefaultsChange({ record: "1", cap: "500", done: null }, false), { done: "1" });
  assert.deepEqual(recordDefaultsChange({ record: "1", cap: "25", done: null }, true), { done: "1" });
  // not recording on a computer: on, with the smallest cap
  assert.deepEqual(recordDefaultsChange({ record: null, cap: null, done: null }, false), { done: "1", record: null, cap: null });
  assert.deepEqual(recordDefaultsChange({ record: null, cap: "250", done: null }, false), { done: "1", record: null, cap: null });
  // a phone or tablet: no change, it stays off
  assert.deepEqual(recordDefaultsChange({ record: null, cap: "250", done: null }, true), { done: "1" });
  // once only: a player who turns it off afterwards stays off
  assert.deepEqual(recordDefaultsChange({ record: "0", cap: null, done: "1" }, false), {});
});
