// Clips in a game: when the page's Esc menu offers CLIPS, and Esc on its release only.
import { test } from "node:test";
import assert from "node:assert/strict";
import { EscapeKey, clipsOffered } from "../src/clipViewer.ts";
import type { AaPlayer } from "../src/aa/types.ts";

function player(over: Partial<AaPlayer>): AaPlayer {
  return { id: 1, name: "me", color: [15, 15, 15], score: 0, team: null, teamId: null, local: false, spectating: false, alive: true, ...over } as AaPlayer;
}

test("CLIPS: dead, watching or not in the list yes; riding no", () => {
  assert.equal(clipsOffered([]), true);
  assert.equal(clipsOffered([player({ local: false })]), true);
  assert.equal(clipsOffered([player({ local: true, alive: true })]), false);
  assert.equal(clipsOffered([player({ local: true, alive: false })]), true);
  assert.equal(clipsOffered([player({ local: true, alive: true, spectating: true })]), true);
  // an older client that does not say: no lane
  assert.equal(clipsOffered([player({ local: true, alive: undefined })]), false);
});

test("Esc acts on its release after a press here, once", () => {
  const esc = new EscapeKey();
  assert.equal(esc.release("Escape"), false); // a release with no press here: the press was the game's
  assert.equal(esc.press("Escape", false), true);
  assert.equal(esc.press("Escape", true), true);
  assert.equal(esc.release("Escape"), true);
  assert.equal(esc.release("Escape"), false);
  assert.equal(esc.press("a", false), false);
  esc.press("Escape", false);
  esc.reset();
  assert.equal(esc.release("Escape"), false);
});
