// MODERN's alive count (src/settings/hudStyle.ts): off for a new visitor, `rc.aliveCount` "1" only while it is on.
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
(globalThis as { localStorage?: unknown }).localStorage = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};

const { aliveCount, setAliveCount } = await import("../src/settings/hudStyle.ts");

test("a new visitor has no alive count, and nothing is stored for it", () => {
  assert.equal(aliveCount(), false);
  assert.equal(saved.has("rc.aliveCount"), false);
});

test("turning it on stores \"1\"; turning it off removes the key", () => {
  setAliveCount(true);
  assert.equal(aliveCount(), true);
  assert.equal(saved.get("rc.aliveCount"), "1");
  setAliveCount(false);
  assert.equal(aliveCount(), false);
  assert.equal(saved.has("rc.aliveCount"), false);
});
