// The Server Browser's list takes the focus when it comes (keyboard.ts focusFree), and the desktop client's keys that the
// game window got go to the page at once out of a game (keyboard.ts hostKeyNow): the arrows work with no click first.
import { test } from "node:test";
import assert from "node:assert/strict";
import { focusFree, hostKeyNow } from "../src/keyboard.ts";

test("the list takes the focus only while no element has it", () => {
  assert.equal(focusFree(null), true);
  assert.equal(focusFree(undefined), true);
  assert.equal(focusFree({ tagName: "BODY", isConnected: true }), true);
  assert.equal(focusFree({ tagName: "HTML", isConnected: true }), true);
  // a row the list drew again: its element left the page
  assert.equal(focusFree({ tagName: "LI", isConnected: false }), true);
  // the find field, a button, the list itself: kept
  assert.equal(focusFree({ tagName: "INPUT", isConnected: true }), false);
  assert.equal(focusFree({ tagName: "BUTTON", isConnected: true }), false);
  assert.equal(focusFree({ tagName: "UL", isConnected: true }), false);
});

test("out of a game the window's keys go to the page at once", () => {
  assert.equal(hostKeyNow({ pageKeys: false, inGame: false, holding: false }), true);
  assert.equal(hostKeyNow({ pageKeys: true, inGame: false, holding: false }), true);
});

test("in a game only a page element that takes keys gets them; until then they wait", () => {
  assert.equal(hostKeyNow({ pageKeys: false, inGame: true, holding: false }), false);
  assert.equal(hostKeyNow({ pageKeys: true, inGame: true, holding: false }), true);
  // keys that wait go in order: a new one waits behind them
  assert.equal(hostKeyNow({ pageKeys: true, inGame: true, holding: true }), false);
  assert.equal(hostKeyNow({ pageKeys: false, inGame: false, holding: true }), false);
});
