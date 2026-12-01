// ADD FRIEND on a player's card in a game (platform/cardFriend.ts): who the player is to the platform, and why one cannot
// be added
import test from "node:test";
import assert from "node:assert/strict";
import { friendStateOf, handleOfLogin, loginOfName, oldIdOfLogin, reachOfRoom } from "../src/platform/cardFriend.ts";
import type { FriendsList, RoomPlayerInfo } from "../src/platform/types.ts";

const AUTHORITIES = ["retrocycles.io", "retrocycles"];

test("an account's own login names its handle; other logins name none", () => {
  assert.equal(handleOfLogin("Dorian@retrocycles.io", AUTHORITIES), "dorian");
  assert.equal(handleOfLogin("tove@retrocycles", AUTHORITIES), "tove");
  // an old ID, a guest's or an account's id, no login at all
  assert.equal(handleOfLogin("Vet@forums", AUTHORITIES), null);
  assert.equal(handleOfLogin("g-7f3a9c01@retrocycles", AUTHORITIES), null);
  assert.equal(handleOfLogin(null, AUTHORITIES), null);
  assert.equal(handleOfLogin("@retrocycles.io", AUTHORITIES), null);
  // no authority in the config
  assert.equal(handleOfLogin("dorian@retrocycles.io", [undefined, ""]), null);
});

test("a login of another authority is an old ID the platform may know by a link", () => {
  // as the server lists it: the platform matches it without case
  assert.equal(oldIdOfLogin(" Vet@forums ", AUTHORITIES), "Vet@forums");
  assert.equal(oldIdOfLogin("tove@example.org", AUTHORITIES), "tove@example.org");
  // the platform's own logins (by handle), a guest's id, a local login, none
  assert.equal(oldIdOfLogin("dorian@Retrocycles.io", AUTHORITIES), null);
  assert.equal(oldIdOfLogin("g-7f3a9c01@retrocycles", AUTHORITIES), null);
  assert.equal(oldIdOfLogin("local@", AUTHORITIES), null);
  assert.equal(oldIdOfLogin("@forums", AUTHORITIES), null);
  assert.equal(oldIdOfLogin(null, AUTHORITIES), null);
});

const roomPlayer = (isGuest: boolean): RoomPlayerInfo => ({
  netId: 7,
  user: { userId: "u1", handle: isGuest ? "g-1" : "tove", name: "Tove", isGuest, level: null },
  friend: "none",
  muted: false,
  blocked: false
});

test("an official room: an account can be added, a guest and an unknown player cannot", () => {
  assert.equal(reachOfRoom(roomPlayer(false)).kind, "room");
  assert.equal(reachOfRoom(roomPlayer(true)).kind, "guest");
  assert.equal(reachOfRoom(undefined).kind, "none");
});

test("the login of a name, never for a name two players have", () => {
  const logins = [{ name: "Tove", auth: "tove@retrocycles.io" }, { name: "Ben", auth: null }];
  assert.equal(loginOfName("Tove", logins, ["Tove", "Ben"]), "tove@retrocycles.io");
  assert.equal(loginOfName("Tove", logins, ["Tove", "Tove"]), null);
  assert.equal(loginOfName("Ben", logins, ["Tove", "Ben"]), null);
  assert.equal(loginOfName("Cyd", logins, ["Cyd"]), null);
});

test("a handle's state from the friends list", () => {
  const person = (handle: string) => ({ userId: handle, handle, name: handle, isGuest: false, level: null });
  const list = {
    friends: [{ user: person("Tove"), since: 0, presence: null }],
    incoming: [{ id: 1, user: person("ben"), createdAt: 0 }],
    outgoing: [{ id: 2, user: person("cyd"), createdAt: 0 }]
  } as unknown as FriendsList;
  assert.equal(friendStateOf(list, "tove"), "friends");
  assert.equal(friendStateOf(list, "ben"), "incoming");
  assert.equal(friendStateOf(list, "cyd"), "outgoing");
  assert.equal(friendStateOf(list, "dan"), "none");
  assert.equal(friendStateOf(null, "tove"), "none");
});
