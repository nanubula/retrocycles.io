// The room's lines as a store (src/chat/store.ts): the lines are there at once, the listeners hear once
// for the lines of one frame, and a muted player's chat is left out while their events stay.
import { test } from "node:test";
import assert from "node:assert/strict";
import { audible, createChatStore } from "../src/chat/store.ts";
import type { ChatEntry } from "../src/chat/sort.ts";

const line = (id: number, kind: ChatEntry["kind"], name?: string): ChatEntry => ({
  id, at: 0, kind, text: "x", from: name ? { name, runs: [], local: false, id } : undefined
});

test("the lines are there at once; the listeners hear once for all of them, and not for no change", async () => {
  const store = createChatStore();
  let heard = 0;
  const off = store.subscribe(() => heard++);
  store.set((l) => [...l, line(1, "event")]);
  store.set((l) => [...l, line(2, "event")]);
  assert.deepEqual(store.get().map((e) => e.id), [1, 2]);
  assert.equal(heard, 0);
  await new Promise((r) => setTimeout(r, 5));
  assert.equal(heard, 1);
  store.set((l) => l);
  off();
  store.set(() => []);
  await new Promise((r) => setTimeout(r, 5));
  assert.equal(heard, 1);
});

test("a muted player's chat is left out, their events stay", () => {
  const list = [line(1, "say", "Foe"), line(2, "event"), line(3, "say", "Pal")];
  assert.equal(audible(list, new Set()), list);
  assert.deepEqual(audible(list, new Set(["foe"])).map((e) => e.id), [2, 3]);
  assert.deepEqual(audible(list, new Set(), new Set([3])).map((e) => e.id), [1, 2]);
});
