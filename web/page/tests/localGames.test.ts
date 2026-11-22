// Recent games: rounds grouped into sessions, the size cap, the public chat kept
// (src/platform/localGamesModel.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { base64Size, chatLineOf, continues, modeOf, overCap, placeRound, summaryOf, youWon, SESSION_GAP_MS, type LocalRound, type LocalSession, type RecordRoundEvent } from "../src/platform/localGamesModel.ts";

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
