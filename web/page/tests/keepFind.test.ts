// Ctrl+F, Ctrl+G and F3 outside a game are the browser's find (keyboard.ts findKeyKept), except where the page takes keys.
import { test } from "node:test";
import assert from "node:assert/strict";
import { findKeyKept } from "../src/keyboard.ts";

const key = (code: string, mods: { ctrl?: boolean; meta?: boolean; alt?: boolean } = {}) => ({ code, ctrlKey: !!mods.ctrl, metaKey: !!mods.meta, altKey: !!mods.alt });
const home = { inGame: false, pageKeys: false, capturing: false };

test("on the home screen the find keys are kept from the client", () => {
  assert.equal(findKeyKept(key("KeyF", { ctrl: true }), home), true);
  assert.equal(findKeyKept(key("KeyG", { meta: true }), home), true);
  assert.equal(findKeyKept(key("F3"), home), true);
  assert.equal(findKeyKept(key("KeyF"), home), false);
  assert.equal(findKeyKept(key("F3", { alt: true }), home), false);
});

test("in a game, inside the page's keys and during a key capture they go on", () => {
  assert.equal(findKeyKept(key("F3"), { ...home, inGame: true }), false);
  assert.equal(findKeyKept(key("KeyF", { ctrl: true }), { ...home, pageKeys: true }), false);
  assert.equal(findKeyKept(key("F3"), { ...home, capturing: true }), false);
});
