// MODERN's kill feed (src/settings/hudStyle.ts): on for a new visitor, `rc.killFeed` "off" only while it is off.
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
(globalThis as { localStorage?: unknown }).localStorage = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};

const { killFeed, setKillFeed } = await import("../src/settings/hudStyle.ts");

test("a new visitor has the feed, and nothing is stored for it", () => {
  assert.equal(killFeed(), true);
  assert.equal(saved.has("rc.killFeed"), false);
});

test("turning it off stores \"off\"; turning it on removes the key", () => {
  setKillFeed(false);
  assert.equal(killFeed(), false);
  assert.equal(saved.get("rc.killFeed"), "off");
  setKillFeed(true);
  assert.equal(saved.has("rc.killFeed"), false);
});
