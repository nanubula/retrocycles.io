// Returning players: the find's hits, a pick, the last event's roster in the
// SIGN UP A TEAM form, and the rows as the platform takes them (src/platform/rosterLink.ts), `who` too.
import { test } from "node:test";
import assert from "node:assert/strict";
import { EMPTY_ROW, captainAfterRemove, captainRowOf, fillFromPrevious, findQuery, hitView, linkLabel, pickInto, playerInput, removeRow, rosterBody, type RosterRow } from "../src/platform/rosterLink.ts";
import { managesTeam } from "../src/platform/tournamentRules.ts";
import type { PlayerHit, PreviousTeam } from "../src/platform/tournamentTypes.ts";

const hit = (over: Partial<PlayerHit> = {}): PlayerHit => ({
  who: "simmer@retrocycles.io",
  handle: "simmer",
  nicknames: ["Simmer", "sim"],
  auths: ["simmer@retrocycles.io", "simmer@forums"],
  lastPlayedAt: 1795000000,
  inEvent: null,
  ...over
});

test("the find asks with 2 to 32 characters after trim", () => {
  assert.equal(findQuery(""), null);
  assert.equal(findQuery(" s "), null);
  assert.equal(findQuery(" si "), "si");
  assert.equal(findQuery("x".repeat(32)), "x".repeat(32));
  assert.equal(findQuery("x".repeat(33)), null);
});

test("a hit shows its newest nickname, the others, the handle and every auth", () => {
  assert.deepEqual(hitView(hit()), { title: "Simmer", also: ["sim"], handle: "simmer", auths: ["simmer@retrocycles.io", "simmer@forums"], taken: null });
  // the same nickname twice (another case) shows once
  assert.deepEqual(hitView(hit({ nicknames: ["Sauce", "sauce", "sc"] })).also, ["sc"]);
  // no nickname: the handle; a shadow profile: its gid
  assert.equal(hitView(hit({ nicknames: [] })).title, "simmer");
  const shadow = hitView(hit({ who: "kettle_k@forums", handle: null, nicknames: [], auths: ["kettle_k@forums"] }));
  assert.equal(shadow.title, "kettle_k@forums");
  assert.equal(shadow.handle, null);
  // with no auths sent, the `who` stands for one
  assert.deepEqual(hitView(hit({ auths: [] })).auths, ["simmer@retrocycles.io"]);
  // already in the event: on a team, or a free agent
  assert.deepEqual(hitView(hit({ inEvent: { teamName: "ragu" } })).taken, { teamName: "ragu" });
  assert.deepEqual(hitView(hit({ inEvent: { teamName: null } })).taken, { teamName: null });
});

test("a pick links the row and fills an empty name only", () => {
  const empty = pickInto({ ...EMPTY_ROW, gid: "sim" }, hit());
  assert.deepEqual(empty, { name: "Simmer", gid: "", link: { who: "simmer@retrocycles.io", handle: "simmer", auths: ["simmer@retrocycles.io", "simmer@forums"] } });
  assert.equal(pickInto({ ...EMPTY_ROW, name: "Stew" }, hit()).name, "Stew");
  assert.equal(pickInto(EMPTY_ROW, hit({ nicknames: [] })).name, "simmer");
  assert.equal(pickInto(EMPTY_ROW, hit({ nicknames: [], handle: null })).name, "");
  assert.deepEqual(linkLabel(empty.link!), { auth: "simmer@retrocycles.io", more: 1 });
});

test("a row as the platform takes it: who for a link or a handle, gid for a name@forums", () => {
  const link = { who: "simmer@retrocycles.io", handle: "simmer", auths: [] };
  assert.deepEqual(playerInput({ name: " Simmer ", gid: "", link }), { name: "Simmer", who: "simmer@retrocycles.io" });
  assert.deepEqual(playerInput({ name: "", gid: "", link }), { name: "", who: "simmer@retrocycles.io" });
  assert.deepEqual(playerInput({ name: "Steam", gid: " steam@forums ", link: null }), { name: "Steam", gid: "steam@forums" });
  assert.equal(playerInput({ name: "", gid: "steam@forums", link: null }), null);
  assert.deepEqual(playerInput({ name: "Steam", gid: "steamer", link: null }), { name: "Steam", who: "steamer" });
  assert.deepEqual(playerInput({ name: "Steam", gid: "  ", link: null }), { name: "Steam" });
  assert.equal(playerInput(EMPTY_ROW), null);
});

const PREV: PreviousTeam = {
  from: { slug: "ladle-183", title: "Ladle 183" },
  team: { name: "Kettle", tag: "KTL", colour: "#E04FD1" },
  captainName: "Ladlehand",
  players: [
    { name: "Simmer", who: "simmer@retrocycles.io", handle: "simmer", auths: ["simmer@retrocycles.io"] },
    { name: "Kettle K", who: "kettle_k@forums", handle: null, auths: ["kettle_k@forums"] },
    { name: "Steam", who: null, handle: null, auths: [] }
  ]
};
const COLOURS = ["#e8453c", "#e04fd1"];

test("the last event's roster fills the form: name, mark, colour, captain, linked rows", () => {
  const fill = fillFromPrevious(PREV, { rows: 5, maxRows: 7, colours: COLOURS, taken: new Set() });
  assert.equal(fill.name, "Kettle");
  assert.equal(fill.tag, "KTL");
  assert.equal(fill.colour, "#e04fd1");
  assert.equal(fill.captainName, "Ladlehand");
  assert.equal(fill.players.length, 5);
  assert.deepEqual(fill.players[0], { name: "Simmer", gid: "", link: { who: "simmer@retrocycles.io", handle: "simmer", auths: ["simmer@retrocycles.io"] } });
  assert.deepEqual(fill.players[1].link, { who: "kettle_k@forums", handle: null, auths: ["kettle_k@forums"] });
  assert.deepEqual(fill.players[2], { name: "Steam", gid: "", link: null });
  assert.deepEqual(fill.players[4], EMPTY_ROW);
  assert.equal(fill.captain, -1); // I was the captain: row 1
  // the body it makes
  assert.deepEqual(fill.players.map(playerInput).filter((p) => p !== null), [
    { name: "Simmer", who: "simmer@retrocycles.io" },
    { name: "Kettle K", who: "kettle_k@forums" },
    { name: "Steam" }
  ]);
});

test("a taken or unknown colour is left to choose; a long roster stops at the form's rows; a long mark is cut", () => {
  assert.equal(fillFromPrevious(PREV, { rows: 5, maxRows: 7, colours: COLOURS, taken: new Set(["#e04fd1"]) }).colour, "");
  assert.equal(fillFromPrevious({ ...PREV, team: { ...PREV.team, colour: "#123456" } }, { rows: 5, maxRows: 7, colours: COLOURS, taken: new Set() }).colour, "");
  assert.equal(fillFromPrevious(PREV, { rows: 1, maxRows: 2, colours: COLOURS, taken: new Set() }).players.length, 2);
  assert.equal(fillFromPrevious({ ...PREV, team: { ...PREV.team, tag: "KETTLE" } }, { rows: 1, maxRows: 2, colours: COLOURS, taken: new Set() }).tag, "KETT");
});

test("a removed row moves the rest up and keeps the form's least rows", () => {
  const rows: RosterRow[] = [
    { name: "A", gid: "", link: null },
    { name: "B", gid: "", link: null }
  ];
  assert.deepEqual(removeRow(rows, 0, 1), [{ name: "B", gid: "", link: null }]);
  assert.deepEqual(removeRow(rows, 0, 2), [{ name: "B", gid: "", link: null }, EMPTY_ROW]);
});

test("the sign-up body's players: rows with something in them, in order, linked ones with who", () => {
  const link = { who: "pho@retrocycles.io", handle: "pho", auths: ["pho@retrocycles.io"] };
  const rows: RosterRow[] = [EMPTY_ROW, { name: "Pho", gid: "", link }, { name: "Miso", gid: "miso@forums", link: null }, { name: "", gid: "dashi", link: null }, { name: "Gumbo", gid: "", link: null }];
  assert.deepEqual(rosterBody(rows), [{ name: "Pho", who: "pho@retrocycles.io" }, { name: "Miso", gid: "miso@forums" }, { name: "", who: "dashi" }, { name: "Gumbo" }]);
});

// team managers: row 1 is the one who signs up; the captain can be another row
test("a manager's last team fills the form with the captain's row marked", () => {
  const prev: PreviousTeam = { ...PREV, captainName: "lava", players: [{ name: "Nate", who: null, handle: null, auths: [], captain: true }, ...PREV.players] };
  const fill = fillFromPrevious(prev, { rows: 5, maxRows: 7, colours: COLOURS, taken: new Set() });
  assert.equal(fill.captainName, "lava");
  assert.equal(fill.captain, 0);
  assert.equal(fill.players[0].name, "Nate");
});

test("the captain's row in the body counts only rows with something in them", () => {
  const rows: RosterRow[] = [EMPTY_ROW, { name: "Nate", gid: "", link: null }, EMPTY_ROW, { name: "Bee", gid: "", link: null }];
  assert.equal(captainRowOf(rows, -1), null);
  assert.equal(captainRowOf(rows, 1), 0);
  assert.equal(captainRowOf(rows, 3), 1);
  assert.equal(captainRowOf(rows, 2), null); // an empty row: row 1 is the captain
  assert.equal(captainRowOf(rows, 9), null);
});

test("a removed row moves the captain's choice with it", () => {
  assert.equal(captainAfterRemove(2, 2), -1);
  assert.equal(captainAfterRemove(3, 1), 2);
  assert.equal(captainAfterRemove(1, 3), 1);
  assert.equal(captainAfterRemove(-1, 0), -1);
});

test("the captain and a manager have the team's rights, a player does not", () => {
  assert.equal(managesTeam({ role: "captain" }), true);
  assert.equal(managesTeam({ role: "manager" }), true);
  assert.equal(managesTeam({ role: "player" }), false);
  assert.equal(managesTeam(null), false);
});
