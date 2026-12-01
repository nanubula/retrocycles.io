// The organiser's announcement (src/platform/announce.ts): who follows an event, the notice once per
// announcement, what CLOSE keeps (rc.announceSeen), and the https addresses set apart in the text.
import { test } from "node:test";
import assert from "node:assert/strict";
import { DISMISSED_KEY, MAX_LENGTH, announcementOf, dismiss, follows, noticeOf, parseDismissed, textParts, type Dismissed } from "../src/platform/announce.ts";
import type { Announcement, Me, TournamentDetail } from "../src/platform/tournamentTypes.ts";

const T = 1_800_000_000;
const NOBODY: Me = { teamId: null, role: null, rosterEntryId: null, freeAgentId: null, freeAgentCheckedIn: false, invites: [] };
const PLAYER: Me = { ...NOBODY, teamId: "hmm", role: "player", rosterEntryId: "hmm-2" };
const CAPTAIN: Me = { ...NOBODY, teamId: "ragu", role: "captain", rosterEntryId: "ragu-0" };
const AGENT: Me = { ...NOBODY, freeAgentId: "fa-1" };

// only the fields announce.ts reads
function event(slug: string, me: Me | null, announcement: Announcement | null | undefined, state: TournamentDetail["state"] = "live"): TournamentDetail {
  return { slug, name: "Ladle " + slug.slice(-3), state, me, announcement } as unknown as TournamentDetail;
}

const say = (at: number, text = "Round 2 starts at 19:40.", by = ""): Announcement => ({ text, at, by });

// the page's memory across loads, as App keeps it
class Store {
  raw: string | null = null;
  read(): Dismissed {
    return parseDismissed(this.raw);
  }
  close(slug: string, at: number) {
    this.raw = JSON.stringify(dismiss(this.read(), slug, at));
  }
}

test("a roster player, a captain and a free agent follow the event; a visitor does not", () => {
  assert.equal(follows(event("ladle-184", PLAYER, null)), true);
  assert.equal(follows(event("ladle-184", CAPTAIN, null)), true);
  assert.equal(follows(event("ladle-184", AGENT, null)), true);
  assert.equal(follows(event("ladle-184", NOBODY, null)), false);
  assert.equal(follows(event("ladle-184", null, null)), false);
});

test("no announcement, a cleared one or an empty one: nothing", () => {
  assert.equal(announcementOf(event("ladle-184", PLAYER, undefined)), null);
  assert.equal(announcementOf(event("ladle-184", PLAYER, null)), null);
  assert.equal(announcementOf(event("ladle-184", PLAYER, say(T, "   "))), null);
  assert.equal(noticeOf([event("ladle-184", PLAYER, null)], {}), null);
});

test("the text is trimmed and held to 280 characters; an empty name stays empty (the page says Organisers)", () => {
  const a = announcementOf(event("ladle-184", PLAYER, say(T, " " + "x".repeat(400) + " ", "  ")));
  assert.equal(a?.text.length, MAX_LENGTH);
  assert.equal(a?.by, "");
});

test("a follower gets the notice; a visitor does not; a cancelled event says nothing", () => {
  assert.equal(noticeOf([event("ladle-184", PLAYER, say(T))], {})?.slug, "ladle-184");
  assert.equal(noticeOf([event("ladle-184", AGENT, say(T))], {})?.announcement.at, T);
  assert.equal(noticeOf([event("ladle-184", NOBODY, say(T))], {}), null);
  assert.equal(noticeOf([event("ladle-184", PLAYER, say(T), "cancelled")], {}), null);
});

test("show once per announcement: closed, it stays closed after a reload; a newer one shows", () => {
  const store = new Store();
  let events = [event("ladle-184", PLAYER, say(T))];
  const first = noticeOf(events, store.read());
  assert.ok(first);
  store.close(first.slug, first.announcement.at);
  // the next load: the same announcement
  assert.equal(noticeOf(events, store.read()), null);
  // the stream says `changed`: the organiser wrote again
  events = [event("ladle-184", PLAYER, say(T + 300, "Round 2 now starts at 19:50."))];
  assert.equal(noticeOf(events, store.read())?.announcement.text, "Round 2 now starts at 19:50.");
  store.close("ladle-184", T + 300);
  // cleared: nothing; the old one back (a stale read): still nothing
  events = [event("ladle-184", PLAYER, null)];
  assert.equal(noticeOf(events, store.read()), null);
  events = [event("ladle-184", PLAYER, say(T))];
  assert.equal(noticeOf(events, store.read()), null);
});

test("the memory is per event: closing one leaves the other's", () => {
  const store = new Store();
  const events = [event("ladle-184", PLAYER, say(T + 60)), event("sumo-012", AGENT, say(T))];
  // the newest first
  assert.equal(noticeOf(events, store.read())?.slug, "ladle-184");
  store.close("ladle-184", T + 60);
  assert.equal(noticeOf(events, store.read())?.slug, "sumo-012");
  store.close("sumo-012", T);
  assert.equal(noticeOf(events, store.read()), null);
  assert.deepEqual(JSON.parse(store.raw ?? ""), { "ladle-184": T + 60, "sumo-012": T });
});

test("closing never moves the memory back; bad or foreign storage reads as nothing closed", () => {
  assert.deepEqual(dismiss({ a: T + 10 }, "a", T), { a: T + 10 });
  assert.deepEqual(parseDismissed(null), {});
  assert.deepEqual(parseDismissed("not json"), {});
  assert.deepEqual(parseDismissed("[1,2]"), {});
  assert.deepEqual(parseDismissed('{"a": 5, "b": "x", "c": null}'), { a: 5 });
  assert.equal(DISMISSED_KEY, "rc.announceSeen");
});

test("the memory keeps the 20 newest events", () => {
  let d: Dismissed = {};
  for (let i = 0; i < 25; i++) d = dismiss(d, "e" + i, T + i);
  assert.equal(Object.keys(d).length, 20);
  assert.equal(d.e0, undefined);
  assert.equal(d.e24, T + 24);
  assert.equal(Object.keys(parseDismissed(JSON.stringify({ ...d, old: 1 }))).length, 20);
});

test("https addresses stand apart; a full stop after one stays text; http and markdown stay text", () => {
  assert.deepEqual(textParts("Rules: https://retrocycles.io/tournaments/ladle-184."), [
    { text: "Rules: ", url: false },
    { text: "https://retrocycles.io/tournaments/ladle-184", url: true },
    { text: ".", url: false }
  ]);
  assert.deepEqual(textParts("See [the rules](http://x.example) **now**"), [{ text: "See [the rules](http://x.example) **now**", url: false }]);
  assert.deepEqual(textParts("(https://a.example/x) and https://b.example"), [
    { text: "(", url: false },
    { text: "https://a.example/x", url: true },
    { text: ") and ", url: false },
    { text: "https://b.example", url: true }
  ]);
  assert.deepEqual(textParts("https:// alone"), [{ text: "https:// alone", url: false }]);
});
