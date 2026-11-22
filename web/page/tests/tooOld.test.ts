import { test } from "node:test";
import assert from "node:assert/strict";
import { isTooOldReason } from "../src/aa/host/interface.ts";

// the same cases as src/test/gDesktopUpdate_test.cpp ("a room's text that asks for a newer release")
test("a room's text that asks for a newer release", () => {
  assert.equal(isTooOldReason("This room needs the newest Retrocycles release. Update and restart."), true);
  assert.equal(isTooOldReason("0xff8888This room NEEDS the newest 0xffffffRetrocycles release (desktop.7)."), true);
  assert.equal(isTooOldReason("login denied (This room needs the newest Retrocycles release.)"), true);
  assert.equal(isTooOldReason("This room admits official Retrocycles builds only (retired release). Update the game, or play in another room."), false);
  assert.equal(isTooOldReason("This room admits official Retrocycles builds only (release older than this room admits: desktop.5, the room admits desktop.7 or newer). Update the game to desktop.7 or newer, then join again."), true);
  assert.equal(isTooOldReason(""), false);
  assert.equal(isTooOldReason(null), false);
  assert.equal(isTooOldReason("needs the newest"), false);
});
