// CLASSIC's kill feed (src/settings/hudStyle.ts): off for a new visitor, `rc.killFeedClassic` "1" only while it is on;
// the desktop client hears it as HUD_KILL_FEED_CLASSIC (followInterfaceHud), and the chat at rest leaves the events out
// while the game draws the feed (gameFeedFor, compact.ts gameDrawsFeed).
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
(globalThis as { localStorage?: unknown }).localStorage = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};
// the desktop client's page: the host's marker and bridge, a window that keeps no timers
(globalThis as { window?: unknown }).window = {
  __rcDesktop: {},
  chrome: { webview: { postMessage: () => {}, addEventListener: () => {} } },
  setInterval: () => 0
};

const { classicKillFeed, setClassicKillFeed, killFeed, followInterfaceHud, gameFeedFor } = await import("../src/settings/hudStyle.ts");

function fakeAa(config: Record<string, string>) {
  const set: [string, string][] = [];
  const aa = {
    getConfig: (name: string) => (name in config ? { value: config[name], writable: true } : undefined),
    setConfig: (name: string, value: string) => {
      config[name] = value;
      set.push([name, value]);
    }
  };
  return { aa: aa as never, set };
}

test("a new visitor has no feed with CLASSIC, and nothing is stored for it; MODERN keeps its own", () => {
  assert.equal(classicKillFeed(), false);
  assert.equal(saved.has("rc.killFeedClassic"), false);
  assert.equal(killFeed(), true);
});

test("turning it on stores \"1\"; turning it off removes the key", () => {
  setClassicKillFeed(true);
  assert.equal(classicKillFeed(), true);
  assert.equal(saved.get("rc.killFeedClassic"), "1");
  setClassicKillFeed(false);
  assert.equal(saved.has("rc.killFeedClassic"), false);
});

test("the desktop client hears the switch as HUD_KILL_FEED_CLASSIC", () => {
  const { aa, set } = fakeAa({ INTERFACE_HUD: "0" });
  followInterfaceHud(aa);
  const told = () => set.filter(([n]) => n === "HUD_KILL_FEED_CLASSIC").at(-1);
  assert.deepEqual(told(), ["HUD_KILL_FEED_CLASSIC", "0"]);
  setClassicKillFeed(true);
  assert.deepEqual(told(), ["HUD_KILL_FEED_CLASSIC", "1"]);
  setClassicKillFeed(false);
  assert.deepEqual(told(), ["HUD_KILL_FEED_CLASSIC", "0"]);
  // MODERN's switch is its own
  assert.deepEqual(set.filter(([n]) => n === "HUD_KILL_FEED").at(-1), ["HUD_KILL_FEED", "1"]);
});

test("the game draws the feed: MODERN's switch with INTERFACE_HUD 2, CLASSIC's with 0", () => {
  assert.equal(gameFeedFor("2", true, false), true);
  assert.equal(gameFeedFor("2", false, true), false);
  assert.equal(gameFeedFor("0", true, false), false);
  assert.equal(gameFeedFor("0", false, true), true);
  // the page's meters (1): the page draws it, not the game
  assert.equal(gameFeedFor("1", true, true), false);
  assert.equal(gameFeedFor(undefined, true, true), false);
});
