// Esc in the replay viewer (history/replay/pure.ts escapeStep): what is open closes first, then the leave question opens;
// Esc never leaves the replay at once.
import { test } from "node:test";
import assert from "node:assert/strict";
import { escapeStep } from "../src/components/tournaments/history/replay/pure.ts";

const NOTHING = { clipOpen: false, videoOpen: false, menu: false, chatOpen: false, clean: false, repeat: false };

test("with nothing open, Esc asks", () => {
  assert.equal(escapeStep(NOTHING), "ask");
});

test("a held Esc does not ask", () => {
  assert.equal(escapeStep({ ...NOTHING, repeat: true }), "none");
});

test("what is open closes first, in its order", () => {
  assert.equal(escapeStep({ ...NOTHING, clipOpen: true, videoOpen: true, menu: true, chatOpen: true, clean: true }), "clip");
  assert.equal(escapeStep({ ...NOTHING, videoOpen: true, menu: true }), "video");
  assert.equal(escapeStep({ ...NOTHING, menu: true, chatOpen: true }), "menu");
  assert.equal(escapeStep({ ...NOTHING, chatOpen: true, clean: true }), "chat");
  assert.equal(escapeStep({ ...NOTHING, clean: true }), "clean");
  // a held Esc still closes a panel
  assert.equal(escapeStep({ ...NOTHING, menu: true, repeat: true }), "menu");
});
