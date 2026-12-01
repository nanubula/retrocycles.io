// The clip key's note as one line (src/platform/clipNote.ts): the desktop client shows it in the game's console, as its
// page is hidden in a game.
import { test } from "node:test";
import assert from "node:assert/strict";
import { clipNoteText, noteWords } from "../src/platform/clipNote.ts";

test("clipNoteText: the head, the seconds and the sentence", () => {
  assert.equal(clipNoteText({ kind: "kept", seconds: 20, short: null }, "F8", 20), "Clip saved (20 s). Find it in Replays, Clips.");
  assert.equal(clipNoteText({ kind: "kept", seconds: 12, short: "round" }, "F8", 20), "Clip saved (12 s). The round is 12 s old. Find it in Replays, Clips.");
});

test("clipNoteText: why there is no clip, with the key's name", () => {
  assert.equal(clipNoteText({ kind: "off" }, "Alt+F10", 20), "Clip not saved. Games are not recorded. Press Alt+F10 again to record them on this device. When you are signed in, each round also goes to Retrocycles, but not the chat.");
  assert.equal(clipNoteText({ kind: "wait" }, "F8", 20), "Clip not saved. No round is being recorded now.");
  assert.equal(clipNoteText({ kind: "wait", why: "between" }, "F8", 20), "Clip not saved. The next round is not in play yet. It is recorded from its start.");
  assert.equal(
    clipNoteText({ kind: "wait", why: "dropped" }, "F8", 20),
    "Clip not saved. The recording of this round stopped because of an error. The next round is recorded."
  );
  assert.equal(clipNoteText({ kind: "wait", why: "off" }, "F8", 20), "Clip not saved. Recording was off in the game. It is on now. Press F8 again in a few seconds.");
  assert.equal(clipNoteText({ kind: "local" }, "F8", 20), "Clip not saved. Clips are kept in online games only.");
  assert.equal(clipNoteText({ kind: "on" }, "F8", 15), "Recording on. Press F8 to save the last 15 s as a clip.");
});

test("noteWords: the key's place in the sentence for the panel", () => {
  assert.ok(noteWords({ kind: "off" }, 20).say.includes("\u0001"));
  assert.ok(!noteWords({ kind: "wait" }, 20).say.includes("\u0001"));
});
