// The friends' names stay current (src/platform/messages.ts newFromOthers, friends.ts refreshFriendsSoon): a message
// from someone that the conversations did not have before reads the friends list again; the page's first read does not
import { test } from "node:test";
import assert from "node:assert/strict";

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

const { newFromOthers } = await import("../src/platform/messages.ts");
const { FRIENDS_SOON_MS, friendsSoonDue, refreshFriendsSoon } = await import("../src/platform/friends.ts");
type Conversation = Parameters<typeof newFromOthers>[0][number];

const conv = (userId: string, lastId: number, from: string) =>
  ({ user: { userId, handle: userId, name: userId, isGuest: false }, unread: 0, last: { id: lastId, from, to: from === userId ? "me" : userId, text: "hi", createdAt: 0, read: false } }) as unknown as Conversation;

test("a new message from them: the list is read again", () => {
  assert.ok(newFromOthers([conv("tove", 4, "tove")], [conv("tove", 7, "tove")]));
  // a conversation that was not there before
  assert.ok(newFromOthers([conv("tove", 4, "tove")], [conv("sleet", 2, "sleet"), conv("tove", 4, "tove")]));
});

test("no new message from them: no read", () => {
  assert.ok(!newFromOthers([conv("tove", 4, "tove")], [conv("tove", 4, "tove")]));
  // the player's own line
  assert.ok(!newFromOthers([conv("tove", 4, "tove")], [conv("tove", 9, "me")]));
  assert.ok(!newFromOthers([conv("tove", 4, "tove")], []));
});

test("without a signed-in account nothing is read", () => {
  assert.equal(refreshFriendsSoon(), false);
});

test("at most one read in FRIENDS_SOON_MS: the window's focus and a message at once read the list once", () => {
  assert.ok(friendsSoonDue(10_000, -Infinity));
  assert.ok(!friendsSoonDue(10_000, 10_000 - FRIENDS_SOON_MS + 1));
  assert.ok(friendsSoonDue(10_000, 10_000 - FRIENDS_SOON_MS));
});

// a bearer session (the desktop client) has no stream: a read of the conversations hands on their new last messages
test("new last messages: newer than the one seen, oldest first", async () => {
  const { newLastMessages } = await import("../src/platform/messages.ts");
  const list = [conv("tove", 9, "tove"), conv("sleet", 6, "sleet"), conv("vexa", 3, "vexa")];
  assert.deepEqual(newLastMessages(list, 4).map((m) => m.id), [6, 9]);
  assert.deepEqual(newLastMessages(list, 9), []);
});
