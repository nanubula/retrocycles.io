// Global IDs as the game writes them and as people read them (src/platform/gameNames.ts): ePlayer.cpp se_EscapeName and
// se_UnEscapeName, the platform's GameNames.cs.
import { test } from "node:test";
import assert from "node:assert/strict";
import { escapeName, plainGid, unescapeName } from "../src/platform/gameNames.ts";

test("a blank is \\_ in the game's form; people read the blank", () => {
  assert.equal(plainGid("Blue\\_Comet@forums"), "Blue Comet@forums");
  assert.equal(escapeName("Blue Comet"), "Blue\\_Comet");
  assert.equal(plainGid("a\\_b\\_c@forums"), "a b c@forums");
});

test("an underscore stays an underscore", () => {
  assert.equal(escapeName("under_score"), "under_score");
  assert.equal(plainGid("under_score@forums"), "under_score@forums");
  // a blank and an underscore side by side
  assert.equal(escapeName("a _b"), "a\\__b");
  assert.equal(plainGid("a\\__b@forums"), "a _b@forums");
});

test("the other escapes: backslash, percent, colon, the x of 0x, bytes outside ASCII", () => {
  assert.equal(escapeName("a\\b"), "a\\\\b");
  assert.equal(escapeName("50%"), "50\\%");
  assert.equal(escapeName("a:b"), "a\\:b");
  assert.equal(escapeName("0xff"), "0\\xff");
  assert.equal(escapeName("Zoë"), "Zo%C3%AB");
  for (const name of ["a\\b", "50%", "a:b", "0xff", "Zoë", "Blue Comet", "under_score", "a _b", "x0x0x"]) assert.equal(unescapeName(escapeName(name)), name);
  assert.equal(plainGid("Zo%C3%AB@forums"), "Zoë@forums");
});

test("the authority keeps its own form; the last @ splits", () => {
  assert.equal(plainGid("Blue\\_Comet@forums/sub"), "Blue Comet@forums/sub");
  assert.equal(plainGid("a@b\\_c@forums"), "a@b c@forums");
  assert.equal(plainGid("lidtest@retrocycles.io"), "lidtest@retrocycles.io");
});

test("a form that does not decode is shown as it is", () => {
  assert.equal(plainGid("bad%zz@forums"), "bad%zz@forums");
  assert.equal(plainGid("cut%4@forums"), "cut%4@forums");
  assert.equal(plainGid("%FF@forums"), "%FF@forums");
});
