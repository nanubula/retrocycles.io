// The flight recorder of a bug report and the report's body (src/bugs/recorder.ts, src/bugs/report.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { ChatMask, KEEP_EVENTS, KEEP_MS, KeyCounter, LINE_MAX, NO_REASON, Ring, ScreenTrail, gameKeyKind, isSecretName, keyNamed, routeShape, scrubSecrets, stateDiff } from "../src/bugs/recorder.ts";
import { EVENTS_MAX, SCREENSHOT_MAX, buildReport, dataUrlBytes, fitBody, mergeEvents, reportText, screenshotFits } from "../src/bugs/report.ts";
import type { AaPlayer, AaState } from "../src/aa/types.ts";

function clock(start = 1_765_000_000_000) {
  let now = start;
  return { now: () => now, step: (ms: number) => (now += ms) };
}

test("Ring: at most 3000 events, oldest first", () => {
  const c = clock();
  const ring = new Ring(c.now);
  for (let i = 0; i < KEEP_EVENTS + 25; i++) {
    ring.add("log", "line " + i);
    c.step(1);
  }
  const events = ring.events();
  assert.equal(events.length, KEEP_EVENTS);
  assert.equal(events[0].m, "line 25");
  assert.equal(events[events.length - 1].m, "line " + (KEEP_EVENTS + 24));
});

test("Ring: nothing older than 5 minutes", () => {
  const c = clock();
  const ring = new Ring(c.now);
  ring.add("note", "old");
  c.step(KEEP_MS - 1000);
  ring.add("note", "recent");
  c.step(2000);
  assert.deepEqual(ring.events().map((e) => e.m), ["recent"]);
});

test("Ring: one line of at most 500 characters, a copy out", () => {
  const ring = new Ring();
  ring.add("log", "a\nb\tc " + "x".repeat(600), { code: "Escape" });
  const [e] = ring.events();
  assert.equal(e.m.length, LINE_MAX);
  assert.ok(e.m.startsWith("a b c x"));
  assert.ok(e.m.endsWith("…"));
  e.d!.code = "changed";
  assert.equal(ring.events()[0].d!.code, "Escape");
});

test("ChatMask: a chat event's console copy, a room's direct message and an own whisper are chat lines", () => {
  const c = clock();
  const mask = new ChatMask(c.now);
  mask.noteChat("0xffff00Pelu0xffff7f: meet me at the gate");
  assert.equal(mask.isChat("0xffff00Pelu0xffff7f: meet me at the gate"), true);
  // never used up: a debug build's second copy is masked too
  assert.equal(mask.isChat("Pelu: meet me at the gate"), true);
  assert.equal(mask.isChat("0xff8cff[from Gdb] see you"), true);
  assert.equal(mask.isChat("0xff8cff[to Gdb @ qp1] ok"), true);
  const me: AaPlayer = { id: 1, name: "Me", local: true, bot: false } as AaPlayer;
  assert.equal(mask.isChat("Me --> Gdb: secret", [me]), true);
  // only the player's own name makes the copy: a name that looks like one hides no other line
  assert.equal(mask.isChat("x --> y: z joined the game", [me]), false);
  assert.equal(mask.isChat("Gdb core dumped Pelu for 1 point."), false);
});

test("ChatMask: the last 50 different chat lines, a repeat moved to the end, none aged out", () => {
  const mask = new ChatMask();
  mask.noteChat("Bob: buy gold");
  for (let i = 0; i < 48; i++) mask.noteChat("P" + i + ": hi");
  // a repeat keeps it last in line
  mask.noteChat("Bob: buy gold");
  for (let i = 48; i < 97; i++) mask.noteChat("P" + i + ": hi");
  assert.equal(mask.isChat("Bob: buy gold (5 times)"), true);
  assert.equal(mask.isChat("P0: hi"), false);
});

test("ChatMask: a line the console held back as repeats is a chat line, also after a quiet 10 minutes", () => {
  const mask = new ChatMask();
  for (let i = 0; i < 10; i++) mask.noteChat("Spammer: buy gold");
  mask.noteChat("Friend: hello");
  assert.equal(mask.isChat("Friend: hello"), true);
  assert.equal(mask.isChat("Round starts in 3 seconds."), false);
  // the room is quiet for 10 minutes; the held copies come out with the next line
  assert.equal(mask.isChat("Spammer: buy gold 0xffffff(10 times)"), true);
  // in another language too: the count follows a blank
  assert.equal(mask.isChat("Spammer: buy gold (10 mal)"), true);
  assert.equal(mask.isChat("Spammer: buy goldfish"), false);
});

test("scrubSecrets: a URL's ticket, token or code never reaches the recorder", () => {
  assert.equal(scrubSecrets("BROWSER: connecting to wss://nj.example/gs/qp1?ticket=AbC123&v=2 now"), "BROWSER: connecting to wss://nj.example/gs/qp1?ticket=[removed]&v=2 now");
  assert.equal(scrubSecrets("url?a=1&loginToken=xyz#top"), "url?a=1&loginToken=[removed]#top");
  assert.equal(scrubSecrets("?code=1&key=2&password=3&session=4&access_token=5"), "?code=[removed]&key=[removed]&password=[removed]&session=[removed]&access_token=[removed]");
  // the fragment, URL-encoded, name=value at a line's start or after a blank, JSON
  assert.equal(scrubSecrets("https://x/#token=abc&v=1"), "https://x/#token=[removed]&v=1");
  assert.equal(scrubSecrets("next=%2Fplay%3Fticket%3DSECRET%26x%3D1"), "next=%2Fplay%3Fticket%3D[removed]%26x%3D1");
  assert.equal(scrubSecrets("ticket=SECRET joined"), "ticket=[removed] joined");
  assert.equal(scrubSecrets("login with password=hunter2 failed"), "login with password=[removed] failed");
  assert.equal(scrubSecrets('{"ticket":"SECRET","room":"qp1","loginToken": "T"}'), '{"ticket":"[removed]","room":"qp1","loginToken": "[removed]"}');
  // whole names only; key= and code= after a blank are the engine's own words
  assert.equal(scrubSecrets("?keyboard=1&codec=vp9&author=me&passive=1&signal=2"), "?keyboard=1&codec=vp9&author=me&passive=1&signal=2");
  assert.equal(scrubSecrets("MENU: leave \"Login\" key=text"), "MENU: leave \"Login\" key=text");
  assert.equal(scrubSecrets("BROWSER: exit code=3"), "BROWSER: exit code=3");
  const ring = new Ring();
  ring.add("log", "BROWSER: signalling wss://h/gs/p1?ticket=SECRET");
  ring.add("state", "url: wss://h/gs/p1?ticket=SECRET2");
  // a secret at a line's end, before the lines are joined
  ring.add("log", "a ticket=SECRET3\nnext line");
  // the event's data too
  ring.add("screen", "game -> home", { reason: "home: disconnected: kicked, see https://x/?token=SECRET4", list: ["?ticket=SECRET5"] });
  const text = JSON.stringify(ring.events());
  assert.doesNotMatch(text, /SECRET/);
  assert.match(text, /\?ticket=\[removed\]/);
});

test("KeyCounter: game keys only as counts a second", () => {
  const keys = new KeyCounter();
  assert.equal(keys.flush(), null);
  keys.count("turn");
  keys.count("turn");
  keys.count("brake");
  assert.deepEqual(keys.flush(), { m: "game keys in 1 s: 2 turn, 1 brake", d: { turn: 2, brake: 1 } });
  assert.equal(keys.flush(), null);
  keys.count("mouse");
  assert.deepEqual(keys.flush(), { m: "game keys in 1 s: 1 mouse", d: { mouse: 1 } });
  assert.equal(gameKeyKind("CYCLE_TURN_LEFT"), "turn");
  assert.equal(gameKeyKind("CYCLE_TURN_RIGHT"), "turn");
  assert.equal(gameKeyKind("CYCLE_BRAKE"), "brake");
  assert.equal(gameKeyKind("CYCLE_BRAKE_TOGGLE"), "brake");
  assert.equal(gameKeyKind("CYCLE_ACCEL"), "move");
  assert.equal(gameKeyKind("INGAME_MENU"), null);
  assert.equal(gameKeyKind("SCORE"), null);
});

test("keyNamed: in a text field only Escape, Enter, Tab and F keys", () => {
  assert.equal(keyNamed("KeyA", false), true);
  assert.equal(keyNamed("KeyA", true), false);
  assert.equal(keyNamed("Digit1", true), false);
  assert.equal(keyNamed("Escape", true), true);
  assert.equal(keyNamed("Enter", true), true);
  assert.equal(keyNamed("F11", true), true);
});

const STATE: AaState = {
  state: "playing",
  reason: "",
  resource: null,
  url: "wss://nj.example/gs/qp1?ticket=SECRET",
  ice: null,
  netstate: 1,
  ping: 40,
  gametime: 12,
  fps: 60,
  synced: true,
  authPending: false,
  sceneState: 0,
  sceneTransitioning: false,
  players: []
};

test("stateDiff: the session's fields only, no ticket", () => {
  const first = stateDiff(null, STATE);
  assert.match(first, /state: playing/);
  assert.match(first, /url: wss:\/\/nj\.example\/gs\/qp1(,|$)/);
  assert.doesNotMatch(first, /SECRET/);
  assert.equal(stateDiff(STATE, { ...STATE, ping: 90, gametime: 13, fps: 30 }), "");
  assert.equal(stateDiff(STATE, { ...STATE, state: "disconnected", reason: "0xff0000Connection timed out", synced: false }), "state: playing -> disconnected, reason: - -> Connection timed out, synced: true -> false");
});

test("ScreenTrail: each change with the reason that fits it", () => {
  const c = clock();
  const ring = new Ring(c.now);
  const trail = new ScreenTrail(ring, c.now);
  trail.change("home");
  trail.change("connecting_quick");
  trail.change("game");
  trail.why("menu: the game's menu key (menuOpen)");
  trail.change("game_menu");
  trail.why("home: game menu Leave");
  // the menu closes first: that change is not the way home
  trail.change("game");
  trail.why("home: left the game (requested)", true);
  trail.change("home");
  const said = ring.events().map((e) => e.m);
  assert.deepEqual(said, [
    "- -> home: " + NO_REASON,
    "home -> connecting_quick: " + NO_REASON,
    "connecting_quick -> game: " + NO_REASON,
    "game -> game_menu: menu: the game's menu key (menuOpen)",
    "game_menu -> game: " + NO_REASON,
    "game -> home: home: game menu Leave"
  ]);
  assert.equal(trail.unplanned(), false);
  // the fallback went with it: the next way home has none
  trail.change("game");
  trail.why("home: disconnected: Connection timed out", true, true);
  trail.change("home");
  assert.equal(ring.events().at(-1)!.m, "game -> home: home: disconnected: Connection timed out");
  assert.equal(trail.unplanned(), true);
  assert.equal(trail.current(), "home");
});

test("ScreenTrail: a reason goes after 20 s", () => {
  const c = clock();
  const ring = new Ring(c.now);
  const trail = new ScreenTrail(ring, c.now);
  trail.change("game");
  trail.why("home: game menu Leave");
  c.step(21000);
  trail.change("home");
  assert.equal(ring.events().at(-1)!.m, "game -> home: " + NO_REASON);
  assert.equal(trail.unplanned(), true);
});

const JPEG = "data:image/jpeg;base64," + "A".repeat(400);

function parts() {
  const ring = new Ring();
  ring.add("log", "BROWSER: runtime initialized");
  ring.add("key", "Escape to engine", { code: "Escape", key: "Escape", by: "engine" });
  return {
    text: "  The game sent me home.  ",
    client: { kind: "page" as const, build: "v1 assets/index-abc.js", release: null, userAgent: "UA", gpu: "ANGLE" },
    context: { at: "2026-12-07T10:00:00.000Z", screen: "home", room: "qp1", server: "wss://nj.example/gs/qp1", unplanned: true },
    display: { width: 1920, height: 1080, dpr: 1, canvasWidth: 1920, canvasHeight: 1080, fullscreen: false },
    settings: { BROWSER_QUALITY: "3", "page.hudStyle": "modern" },
    events: ring.events(),
    screenshot: JPEG
  };
}

test("buildReport: the contract's shape", () => {
  const body = buildReport(parts());
  assert.deepEqual(Object.keys(body).sort(), ["client", "context", "display", "events", "screenshot", "settings", "text"]);
  assert.equal(body.text, "The game sent me home.");
  assert.deepEqual(Object.keys(body.client).sort(), ["build", "gpu", "kind", "release", "userAgent"]);
  assert.deepEqual(Object.keys(body.context).sort(), ["at", "room", "screen", "server", "unplanned"]);
  assert.deepEqual(Object.keys(body.display).sort(), ["canvasHeight", "canvasWidth", "dpr", "fullscreen", "height", "width"]);
  for (const e of body.events) {
    assert.equal(typeof e.t, "number");
    assert.match(e.k, /^(log|state|screen|key|display|perf|note)$/);
    assert.ok(e.m.length <= 500);
  }
  assert.equal(body.screenshot, JPEG);
  // JSON round trip: nothing a JSON body cannot hold
  assert.deepEqual(JSON.parse(JSON.stringify(body)), body);
});

test("buildReport: the limits", () => {
  const p = parts();
  const many = Array.from({ length: EVENTS_MAX + 10 }, (_, i) => ({ t: i, k: "perf" as const, m: "fps 60" }));
  const settings = Object.fromEntries(Array.from({ length: 250 }, (_, i) => ["S" + i, "1"]));
  const body = buildReport({ ...p, text: "x".repeat(3000), events: many, settings, screenshot: "data:image/png;base64,AAAA" });
  assert.equal(body.text.length, 2000);
  assert.equal(body.events.length, EVENTS_MAX);
  assert.equal(body.events[0].t, 10);
  assert.equal(Object.keys(body.settings).length, 200);
  assert.equal(body.screenshot, null);
});

test("screenshot: JPEG only, at most 400 KB decoded", () => {
  assert.equal(dataUrlBytes("data:image/jpeg;base64,AAAA"), 3);
  assert.equal(dataUrlBytes("data:image/jpeg;base64,AA=="), 1);
  assert.equal(screenshotFits(JPEG), true);
  assert.equal(screenshotFits(null), false);
  const big = "data:image/jpeg;base64," + "A".repeat(Math.ceil(((SCREENSHOT_MAX + 3) * 4) / 3));
  assert.equal(screenshotFits(big), false);
});

test("mergeEvents and fitBody: the desktop game's lines in time order, the body under 1 MB", () => {
  const merged = mergeEvents([{ t: 2, k: "note", m: "b" }], [{ t: 1, k: "log", m: "a" }, { t: 3, k: "log", m: "c" }]);
  assert.deepEqual(merged.map((e) => e.m), ["a", "b", "c"]);
  const p = parts();
  const big = Array.from({ length: EVENTS_MAX }, (_, i) => ({ t: i, k: "log" as const, m: "y".repeat(400) }));
  const body = fitBody(buildReport({ ...p, events: big }));
  assert.ok(new TextEncoder().encode(JSON.stringify(body)).length <= 1024 * 1024);
  assert.ok(body.events.length > 0 && body.events.length < EVENTS_MAX);
  assert.equal(body.events[body.events.length - 1].t, EVENTS_MAX - 1);
});

test("reportText: everything that is sent, readable", () => {
  const text = reportText(buildReport(parts()));
  assert.match(text, /^text: The game sent me home\./);
  assert.match(text, /screenshot: 0 KB JPEG/);
  assert.match(text, /key Escape to engine/);
  assert.match(text, /"room":"qp1"/);
});

test("ScreenTrail: the way out of a game keeps its reason through the connecting screen", () => {
  const c = clock();
  const ring = new Ring(c.now);
  const trail = new ScreenTrail(ring, c.now);
  trail.change("local_game");
  trail.why("home: game menu Leave");
  trail.why("home: left the game (requested)", true);
  trail.change("connecting_local");
  trail.change("home");
  assert.deepEqual(ring.events().slice(-2).map((e) => e.m), [
    "local_game -> connecting_local: home: game menu Leave",
    "connecting_local -> home: the same way out: home: game menu Leave"
  ]);
  assert.equal(trail.unplanned(), false);
});

test("ScreenTrail: the game's own Leave (requested) is planned; a lost connection is not", () => {
  const c = clock();
  const ring = new Ring(c.now);
  const trail = new ScreenTrail(ring, c.now);
  trail.change("game");
  trail.why("home: left the game (requested)", true);
  trail.change("home");
  assert.equal(trail.unplanned(), false);
  trail.change("game");
  trail.why("home: disconnected: Connection timed out", true, true);
  trail.change("home");
  assert.equal(trail.unplanned(), true);
});

test("ScreenTrail: a stall's reason does not outlive its room", () => {
  const c = clock();
  const ring = new Ring(c.now);
  const trail = new ScreenTrail(ring, c.now);
  trail.change("connecting_quick");
  // the room did not answer; Quick Play tries another (App.tsx forgets the reason)
  trail.why("home: the room did not answer in 8 s", false, true);
  trail.forget();
  trail.change("game");
  c.step(5000);
  trail.why("home: disconnected: Connection timed out", true, true);
  trail.change("home");
  assert.equal(ring.events().at(-1)!.m, "game -> home: home: disconnected: Connection timed out");
  assert.equal(trail.unplanned(), true);
  // also without the page's word: a way home named before a game began is not that game's
  trail.change("connecting_quick");
  trail.why("home: Esc on the quick screen");
  trail.change("game");
  trail.change("home");
  assert.equal(ring.events().at(-1)!.m, "game -> home: " + NO_REASON);
  assert.equal(trail.unplanned(), true);
});

test("scrubSecrets: compound secret names go, readable names stay", () => {
  assert.equal(
    scrubSecrets("?api_key=1&client_secret=2&session_id=3&X-Amz-Signature=4&access_key=5&refresh_token=6"),
    "?api_key=[removed]&client_secret=[removed]&session_id=[removed]&X-Amz-Signature=[removed]&access_key=[removed]&refresh_token=[removed]"
  );
  assert.equal(scrubSecrets("?keyboard=1&codec=2&author=3&passive=4&signal=5"), "?keyboard=1&codec=2&author=3&passive=4&signal=5");
  // camelCase parts
  assert.equal(
    scrubSecrets("?apiKey=1&sessionId=2&clientSecret=3&authCode=4&otpCode=5"),
    "?apiKey=[removed]&sessionId=[removed]&clientSecret=[removed]&authCode=[removed]&otpCode=[removed]"
  );
  assert.equal(scrubSecrets("?Keyboard=1&videoCodec=2&bookAuthor=3&isPassive=4&signalLevel=5"), "?Keyboard=1&videoCodec=2&bookAuthor=3&isPassive=4&signalLevel=5");
  assert.equal(scrubSecrets('MENU: leave "x" key=Escape code=3 api_key=SECRET'), 'MENU: leave "x" key=Escape code=3 api_key=[removed]');
  assert.equal(scrubSecrets('{"client_secret":"S","keyboard":"us"}'), '{"client_secret":"[removed]","keyboard":"us"}');
  assert.equal(isSecretName("loginToken", true), true);
  assert.equal(isSecretName("key", true), false);
  assert.equal(isSecretName("key"), true);
});

test("scrubSecrets: a 100 KB value in one pass; the ring cuts a line before it scrubs it", () => {
  const value = "A".repeat(100 * 1024);
  assert.equal(scrubSecrets("token=" + value), "token=[removed]");
  assert.equal(scrubSecrets("wss://h/?ticket=" + value + "&v=1"), "wss://h/?ticket=[removed]&v=1");
  assert.equal(scrubSecrets('{"ticket":"' + value + '"}'), '{"ticket":"[removed]"}');
  assert.equal(scrubSecrets("%3Fticket%3D" + value), "%3Fticket%3D[removed]");
  const plain = "b".repeat(100 * 1024);
  assert.equal(scrubSecrets(plain), plain);
  const ring = new Ring();
  ring.add("log", "Server says: token=" + value, { reason: "kicked: token=" + value });
  const [e] = ring.events();
  assert.equal(e.m, "Server says: token=[removed]");
  assert.equal(e.d!.reason, "kicked: token=[removed]");
});

test("routeShape: a path's first part only, the rest as [id]", () => {
  assert.equal(routeShape("/replay/AbC123xYz"), "/replay/[id]");
  assert.equal(routeShape("/clip/tok/extra"), "/clip/[id]/[id]");
  assert.equal(routeShape("/"), "/");
  assert.equal(routeShape("/2/"), "/2");
});

test("ScreenTrail: forget() voids the ways home only", () => {
  const c = clock();
  const ring = new Ring(c.now);
  const trail = new ScreenTrail(ring, c.now);
  trail.change("game");
  trail.why("menu: the game's menu key (menuOpen)");
  trail.why("home: the room did not answer in 8 s", false, true);
  trail.forget();
  trail.change("game_menu");
  assert.equal(ring.events().at(-1)!.m, "game -> game_menu: menu: the game's menu key (menuOpen)");
});
