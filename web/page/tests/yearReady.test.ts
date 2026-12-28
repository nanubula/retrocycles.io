// The year review's announcement on the home screen (src/components/yearReady): who gets it, once a device, never before the site has the review
import { test } from "node:test";
import assert from "node:assert/strict";
import { keptPage, nextPhase, noteTold, ownYear, playedOnDevice, readWho, wasTold, yearAddress, yearAgain, yearName, YEAR_KEY, type YearAsk } from "../src/components/yearReady/whose";
import { between, SIGNS, SIGNS_WIDE } from "../src/components/yearReady/sign";
import { writing } from "../src/year/gridcharts";

const box = (kept = new Map<string, string>()) => ({ getItem: (k: string) => kept.get(k) ?? null, setItem: (k: string, v: string) => { kept.set(k, v); }, removeItem: (k: string) => { kept.delete(k); } });
const WHO = { v: 1, players: { nanu: "nanu", bad: "../x" }, browser: { "no aces!": "no-aces", blaqk: "blaqk", bad: 7 } };
// link, keys: the platform's answers (a number: that status; "no": no answer); who: the site's file, null: it has none
const net = (o: { link?: unknown; keys?: unknown; who?: unknown }) => {
  const asked: { url: string; headers: unknown }[] = [];
  const get = (async (url: string, init?: RequestInit) => {
    asked.push({ url: String(url), headers: init?.headers });
    const give = (v: unknown) => { if (v === "no") throw new TypeError("no answer"); return typeof v === "number" ? new Response("", { status: v }) : Response.json(v); };
    if (String(url).endsWith("/2026/data/who.json")) return give(o.who === undefined ? WHO : o.who ?? 404);
    return give(String(url).endsWith("/tronstats-clips") ? o.link ?? { linked: false } : o.keys ?? {});
  }) as typeof fetch;
  return { get, asked };
};
const ask = (n: { get: typeof fetch }, more: Partial<YearAsk> = {}): Promise<{ slug: string | null } | null> => ownYear({ base: "", api: "https://api.example", handle: "someone", store: box(), get: n.get, ...more });

test("the site has no review yet: nothing, and the platform is not asked", async () => {
  for (const who of [null, 500, "no", "<html>", { v: 1 }, { v: 1, players: {}, browser: ["blaqk"] }]) {
    const n = net({ who, link: { linked: true, nickname: "Nanu" } });
    assert.equal(await ask(n), null);
    assert.equal(n.asked.length, 1);
  }
  assert.equal((await readWho("https://site.example", net({}).get))?.browser["blaqk"], "blaqk");
});

test("?announce=1 plays it again on the test slot and the dev server alone", () => {
  assert.equal(yearAgain("/", "?announce=1", false), false);
  assert.equal(yearAgain("/2/", "?announce=1", false), true);
  assert.equal(yearAgain("/2/", "", false), false);
  assert.equal(yearAgain("/", "?announce=1", true), true);
});

test("a new visitor has the cell alone; who has played gets the announcement once, also after signing in", () => {
  const no = { known: false, told: false, look: false }, yes = { known: true, told: false, look: false }, told = { known: true, told: true, look: false };
  assert.equal(nextPhase("off", no), "cell"); assert.equal(nextPhase("off", yes), "wait"); assert.equal(nextPhase("off", told), "cell");
  // (signed in with the cell there; signed out while it waited for its turn)
  assert.equal(nextPhase("cell", yes), "wait"); assert.equal(nextPhase("cell", told), "cell"); assert.equal(nextPhase("wait", no), "cell");
  for (const p of ["wait", "show", "fold"] as const) assert.equal(nextPhase(p, yes), p);
  assert.equal(nextPhase("off", { ...no, look: true }), "wait"); assert.equal(nextPhase("show", { ...no, look: true }), "show");
});

test("once on a device; a device that keeps nothing never sees it again and again", () => {
  const store = box();
  assert.equal(wasTold(store), false); noteTold(store); assert.equal(wasTold(store), true); assert.equal(store.getItem(YEAR_KEY), "1");
  assert.equal(wasTold(null), true);
  assert.equal(wasTold({ ...box(), getItem: () => { throw new Error("none"); } }), true);
});

test("the player's own film: the account's, else the page of their handle, never a guess", async () => {
  // a pickup player without key timing: by the TronStats player behind the account, whatever the handle is
  const linked = { linked: true, nickname: "Nanu" }, store = box();
  assert.deepEqual(await ask(net({ link: linked }), { store }), { slug: "nanu" });
  assert.deepEqual(await ask(net({ keys: { hands: { slug: "nanu-2" } }, link: linked })), { slug: "nanu-2" });
  // the next visit does not ask again; another account on the device does
  const none = net({});
  assert.deepEqual(await ask(none, { store }), { slug: "nanu" }); assert.equal(none.asked.length, 1);
  assert.deepEqual(await ask(none, { store, handle: "other" }), { slug: null }); assert.equal(none.asked.length, 4);
  assert.equal(keptPage(store, "other"), null); assert.equal(keptPage(store, "other", "another day"), undefined);
  // a browser player: their handle's page; a TronStats name without a page or with a wrong one is none
  assert.deepEqual(await ask(net({}), { handle: "No Aces!" }), { slug: "no-aces" });
  // (another player, whose handle would give the same address: not theirs)
  for (const handle of ["no-aces", "no_aces", "No.Aces", "bad", "toString"]) assert.deepEqual(await ask(net({}), { handle }), { slug: null });
  assert.deepEqual(await ask(net({ link: { linked: true, nickname: "Ghost" } })), { slug: null });
  assert.deepEqual(await ask(net({ link: { linked: true, nickname: "bad" } })), { slug: null });
  assert.deepEqual(await ask(net({ link: { linked: true, nickname: "constructor" } })), { slug: null });
  // a guest: everyone's, and the platform is not asked
  const guest = net({ link: linked });
  assert.deepEqual(await ask(guest, { handle: null }), { slug: null }); assert.equal(guest.asked.length, 1);
  // the page they marked as theirs
  const marked = box(); marked.setItem("rc.year2026.me", "zed");
  assert.deepEqual(await ask(net({ link: linked }), { store: marked }), { slug: "zed" });
});

test("it calls the player by their name, and by their handle when the name is the game's own", () => {
  assert.equal(yearName("Nanu", "dorian"), "Nanu"); assert.equal(yearName("Player 1", "dorian"), "dorian"); assert.equal(yearName(" ", "dorian"), "dorian");
  assert.equal(yearName("Player 1", null), "Player 1"); assert.equal(yearName("Playerone", "x"), "Playerone");
  // (signed out in the desktop client, which has no guests: only where games were played)
  const store = box(); assert.equal(playedOnDevice(store), false); store.setItem("rc.hasRecentGames", "1"); assert.equal(playedOnDevice(store), true); assert.equal(playedOnDevice(null), false);
});

test("the platform does not answer: no announcement at this visit, and nothing is kept for the next", async () => {
  for (const link of ["no", 500, 502]) {
    const store = box();
    assert.equal(await ask(net({ link }), { store }), null);
    assert.equal(keptPage(store, "someone"), undefined);
  }
  // (logged out on the platform's side is an answer)
  assert.deepEqual(await ask(net({ link: 401, keys: 401 })), { slug: null });
});

test("the desktop client: the site's file and links, and the session's own header for the platform alone", async () => {
  const n = net({ link: { linked: true, nickname: "Nanu" } });
  assert.deepEqual(await ask(n, { base: "https://retrocycles.io", headers: { Authorization: "Bearer t" } }), { slug: "nanu" });
  assert.equal(n.asked[0]!.url, "https://retrocycles.io/2026/data/who.json"); assert.equal(n.asked[0]!.headers, undefined);
  for (const a of n.asked.slice(1)) { assert.ok(a.url.startsWith("https://api.example/v1/me/")); assert.deepEqual(a.headers, { Authorization: "Bearer t" }); }
  assert.equal(yearAddress("https://retrocycles.io", "nanu"), "https://retrocycles.io/2026/nanu"); assert.equal(yearAddress("/2", null), "/2/2026");
});

test("the page's lines are the number that the cycles write, and end on the cell's", () => {
  const w = writing("2026", [0, 0], 100, 0, 1, "cyan", 1);
  assert.ok(Math.abs((w.box.x1 - w.box.x0) / 100 - SIGNS_WIDE) < 1e-9);
  // (each stroke of the film's writing goes through the corners of ours)
  w.strokes.forEach((s, i) => assert.deepEqual(s.way.map(([x, y]) => [+((x - w.box.x0) / 100).toFixed(4), +(y / 100).toFixed(4)]), SIGNS[i]!.map(([x, y]) => [+x.toFixed(4), +y.toFixed(4)])));
  for (let sign = 0; sign < 4; sign++) { assert.deepEqual(between([3, 8], [40, 2], sign, 0), [3, 8]); assert.deepEqual(between([3, 8], [40, 2], sign, 1), [40, 2]); }
});
