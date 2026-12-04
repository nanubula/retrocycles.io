// The tronstats nicknames (src/platform/nicknames.ts): the in-game setting, the names as they show, the
// game's SHOWN_NAMES; and in replays the packs' `nick` (src/platform/replayPack.ts), shown when the recorded names are off.
import { test } from "node:test";
import assert from "node:assert/strict";
import { deflateSync } from "node:zlib";

const saved = new Map<string, string>();
(globalThis as { localStorage?: unknown }).localStorage = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};
// the page modules read the location as they load
const g = globalThis as unknown as Record<string, unknown>;
if (!g.location) g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
if (!g.window) g.window = { location: g.location, localStorage: g.localStorage, addEventListener: () => {}, removeEventListener: () => {}, setTimeout, clearTimeout, innerWidth: 1536 };

const { askWait, nicknameWhere, nicksOfRound, recordAuthsConfig, setTronstatsNames, shownNamesConfig, shownRuns, shownText, tronstatsNamesOn } = await import("../src/platform/nicknames.ts");
const { readPack } = await import("../src/platform/replayPack.ts");
const { shownName } = await import("../src/components/tournaments/history/replay/pure.ts");

test("the setting is off for a new visitor; on stores \"1\", off removes the key", () => {
  assert.equal(tronstatsNamesOn(), false);
  setTronstatsNames(true);
  assert.equal(tronstatsNamesOn(), true);
  assert.equal(saved.get("rc.tronstatsNames"), "1");
  setTronstatsNames(false);
  assert.equal(saved.has("rc.tronstatsNames"), false);
});

test("a name with a nickname shows the nickname, in the name's first colour; any other name stays", () => {
  const names = new Map([["ct|kestrel", "Kestrel"]]);
  assert.equal(shownText("ct|kestrel", names), "Kestrel");
  assert.equal(shownText("Wren", names), "Wren");
  assert.deepEqual(shownRuns([{ text: "ct|", color: null }, { text: "kestrel", color: "#ff0000" }], names), [{ text: "Kestrel", color: "#ff0000" }]);
  const wren = [{ text: "Wren", color: "#00ff00" }];
  assert.equal(shownRuns(wren, names), wren);
  assert.equal(shownRuns(wren, new Map()), wren);
});

test("SHOWN_NAMES: netId=name entries, the separators out of the names", () => {
  assert.equal(shownNamesConfig(new Map([[477, "Kestrel"], [480, "a;b=c"], [0, "nobody"], [481, " "]])), "477=Kestrel;480=a b c");
  assert.equal(shownNamesConfig(new Map()), "");
});

test("the platform asks a Direct Connect server at its address and game port, any other by its signalling URL", () => {
  const direct = { key: "203.0.113.7:4540", host: "203.0.113.7", gateway: true, signalPort: 4541, browser: null };
  assert.deepEqual(nicknameWhere({ name: "x", url: "wss://api.test/v1/direct/signal?to=203.0.113.7%3A4541", description: "", direct }), { host: "203.0.113.7", port: 4540 });
  assert.deepEqual(nicknameWhere({ name: "x", url: "wss://fort.test/", description: "", direct: { ...direct, key: "wss://fort.test/" } }), { signal: "wss://fort.test/" });
  assert.deepEqual(nicknameWhere({ name: "x", url: "wss://nj.test/qp1", description: "" }), { signal: "wss://nj.test/qp1" });
  assert.equal(nicknameWhere({ name: "x", url: "", description: "" }), null);
});

// a pack as the platform writes it (ReplayPacks.Write): the info member only
function pack(info: unknown): ArrayBuffer {
  const name = Buffer.from("info.json");
  const body = deflateSync(Buffer.from(JSON.stringify(info)));
  const head = Buffer.alloc(8 + 3 + name.length + 8);
  head.write("RCGP", 0, "latin1");
  head.writeUInt16LE(1, 4);
  head.writeUInt16LE(1, 6);
  head.writeUInt8(3, 8);
  head.writeUInt16LE(name.length, 9);
  name.copy(head, 11);
  head.writeUInt32LE(head.length, 11 + name.length);
  head.writeUInt32LE(body.length, 15 + name.length);
  const all = Buffer.concat([head, body]);
  return all.buffer.slice(all.byteOffset, all.byteOffset + all.length);
}

test("a player replay's pack gives each recorded name its tronstats nickname", async () => {
  const p = await readPack(
    pack({
      kind: "player-replay",
      rounds: [
        { file: "round-1.rcgr", players: [{ recordId: 1, name: "0xff0000ct|kestrel", nick: "Kestrel" }, { recordId: 2, name: "Wren", nick: null }] },
        { file: "round-2.rcgr", players: [{ recordId: 1, name: "Rider", nick: " Ridey " }] }
      ]
    })
  );
  assert.deepEqual(p.nicks, { "ct|kestrel": "Kestrel", Rider: "Ridey" });
  assert.equal(p.played?.[0].players[1].nick, null);
  // `you`: the signed-in player's record id in each round (absent or not a record id: null)
  const you = await readPack(pack({ kind: "player-replay", rounds: [{ file: "a", you: 2, players: [] }, { file: "b", you: -1, players: [] }, { file: "c", players: [] }] }));
  assert.deepEqual(you.played?.map((r) => r.you), [2, null, null]);
  assert.equal((await readPack(pack({ kind: "player-replay", rounds: [{ file: "r", players: [{ recordId: 1, name: "Wren" }] }] }))).nicks, null);
});

test("names off the recording: the nickname first, else the merged name, else as recorded; on: as recorded", () => {
  const nicks = { "ct|kestrel": "Kestrel the Great" };
  assert.equal(shownName("0xff0000ct|kestrel", "merged", { "ct|kestrel": "Kestrel" }, [], nicks), "Kestrel the Great");
  assert.equal(shownName("ct|kestrel", "recording", null, [], nicks), "ct|kestrel");
  assert.equal(shownName("plant", "merged", { plant: "over" }, [], nicks), "over");
  assert.equal(shownName("Wren", "merged", null, [], nicks), "Wren");
});

test("a kill line's names show as nicknames, the room's words between them stay", async () => {
  const { sortConsole } = await import("../src/chat/sort.ts");
  const e = sortConsole("0xff0000ct|kestrel0xffffff core dumped 0x00ff00Wren0xffffff for 1 point.", 0)!;
  const names = new Map([["ct|kestrel", "Kestrel"]]);
  const shown = (e.parts ?? []).map((p) => (p.name ? shownRuns(p.name, names).map((r) => r.text).join("") : p.text)).join("");
  assert.match(shown, /^Kestrel .*Wren/);
  assert.equal(e.victim, "Wren"); // what the feed matches on keeps the room's name
});

test("RECORD_AUTHS: netId=auth for the humans the answer pairs with a login; a name two players have now gives none", () => {
  const p = (id: number, name: string, more: object = {}) => ({ id, name, coloredName: name, color: [0, 0, 0], score: 0, team: null, teamId: null, nextTeamId: null, ...more }) as never;
  const auths = new Map([["ct|kestrel", "kestrel@forums"], ["Wren", "wren@retrocycles.io"], ["twin", "twin@forums"], ["bot", "bot@forums"], ["odd", "a b@forums"]]);
  const players = [p(477, "ct|kestrel"), p(478, "Wren", { local: true }), p(479, "twin"), p(480, "twin"), p(481, "bot", { bot: true }), p(482, "odd"), p(483, "Guest")];
  assert.equal(recordAuthsConfig(players, auths), "477=kestrel@forums;478=wren@retrocycles.io");
  assert.equal(recordAuthsConfig(players, new Map()), "");
});

test("a recording's logins give its players' nicknames; a name two players of the round have gives none", () => {
  const nickByAuth = new Map([["kestrel@forums", "Kestrel"], ["twin@forums", "Twin"]]);
  const round = [
    { name: "0xff0000ct|kestrel", auth: "kestrel@forums" },
    { name: "twin", auth: "twin@forums" },
    { name: "0x00ff00twin", auth: null },
    { name: "Wren", auth: "wren@forums" }
  ];
  assert.deepEqual(nicksOfRound(round, nickByAuth), { "ct|kestrel": "Kestrel" });
});

test("the next ask: a new name soon, a young name without its login at the shortest gap, else once a minute", () => {
  assert.equal(askWait({ fresh: true, missing: true, young: true, since: 0 }), 15000);
  assert.equal(askWait({ fresh: true, missing: false, young: false, since: 60000 }), 6000);
  assert.equal(askWait({ fresh: false, missing: true, young: true, since: 0 }), 15000);
  assert.equal(askWait({ fresh: false, missing: true, young: false, since: 0 }), 60000);
  assert.equal(askWait({ fresh: false, missing: true, young: false, since: 59500 }), 1000);
  assert.equal(askWait({ fresh: false, missing: false, young: false, since: 0 }), 0);
});

test("a pack's nicknames: each round's for its own players; for the whole pack only a name with one nickname everywhere", async () => {
  const p = await readPack(
    pack({
      kind: "player-replay",
      rounds: [
        { file: "round-1.rcgr", players: [{ recordId: 1, name: "Rider", nick: "Ridey" }, { recordId: 2, name: "plant", nick: "Plant" }] },
        // another server: another player with the name, no nickname; and a name two players have
        { file: "round-2.rcgr", players: [{ recordId: 1, name: "Rider", nick: null }, { recordId: 2, name: "plant", nick: "Plant" }, { recordId: 3, name: "x", nick: "A" }, { recordId: 4, name: "x", nick: "B" }] }
      ]
    })
  );
  assert.deepEqual(p.roundNicks, { "round-1.rcgr": { Rider: "Ridey", plant: "Plant" }, "round-2.rcgr": { plant: "Plant" } });
  assert.deepEqual(p.nicks, { plant: "Plant" });
});
