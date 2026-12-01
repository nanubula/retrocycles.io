// "You and X are no longer friends" in the chat dock (platform/friendGone.ts): only from a list read after the
// conversation opened or their newest message came
import test from "node:test";
import assert from "node:assert/strict";
import { friendGoneState, type GoneCheck } from "../src/platform/friendGone.ts";
import type { FriendInfo, FriendsList } from "../src/platform/types.ts";

const friend = (userId: string) => ({ user: { userId, name: userId }, since: 0, presence: null }) as unknown as FriendInfo;
const list = (...ids: string[]): FriendsList => ({ friends: ids.map(friend), incoming: [], outgoing: [] });

test("a new friend's first message with a list read before the friendship: the list is asked again, no note", () => {
  // the list the page read a minute ago, before the two were friends (a desktop page has no stream to say so)
  const stale = list("tove");
  const check: GoneCheck = { userId: "owner", reads: 3 };
  assert.equal(friendGoneState(stale, "owner", check, 3), "ask");
  // the list read again: they are friends
  assert.equal(friendGoneState(list("tove", "owner"), "owner", check, 4), "friends");
});

test("the note only when a list read after the check still does not have them", () => {
  const check: GoneCheck = { userId: "owner", reads: 3 };
  assert.equal(friendGoneState(list("tove"), "owner", check, 4), "gone");
  // a newer message from them: the check moves, the list is asked again first
  assert.equal(friendGoneState(list("tove"), "owner", { userId: "owner", reads: 4 }, 4), "ask");
});

test("no check yet, or one for another conversation: ask, never the note", () => {
  assert.equal(friendGoneState(list(), "owner", null, 9), "ask");
  assert.equal(friendGoneState(list(), "owner", { userId: "tove", reads: 1 }, 9), "ask");
});

test("no list (not read yet, a guest): nothing is said", () => {
  assert.equal(friendGoneState(null, "owner", { userId: "owner", reads: 0 }, 5), "friends");
});
