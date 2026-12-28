// The room's ready check from its lines (src/platform/readyCheck.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { READY_OFF, readyPressed, readyStep, type ReadyState } from "../src/platform/readyCheck.ts";

const run = (lines: string[], me: string | null = null, s: ReadyState = READY_OFF) => lines.reduce((x, l) => readyStep(x, l, me), s);

test("the room's start line opens the check; everybody ready, a forced start or no check close it", () => {
  const on = run(["Ready check: type /ready when you are ready to play."]);
  assert.deepEqual(on, { phase: "check", mine: false, ready: null, total: null, waiting: null, more: 0 });
  assert.equal(readyStep(on, "Everybody is ready.").phase, "off");
  assert.equal(readyStep(on, "The organiser started play.").phase, "off");
  assert.equal(readyStep(on, "The organizer started play.").phase, "off");
  assert.equal(readyStep(on, "No ready check is running.").phase, "off");
});

test("a warm-up is a ready check too, with the rooms' newer words; its end closes it", () => {
  const warm = run(["Warm-up: play, nothing counts. Type /ready or /admin ready when you are ready for the match."]);
  assert.equal(warm.phase, "check");
  assert.equal(run(["Ready check: type /ready or /admin ready when you are ready to play."]).phase, "check");
  assert.equal(readyStep(warm, "Everybody is ready. The match starts.").phase, "off");
  assert.equal(readyStep(warm, "The organizer started the match.").phase, "off");
  assert.equal(readyStep(warm, "Warm-up: play, nothing counts. No match is set for this room yet.").phase, "off");
  const s = readyStep(warm, "Type /ready or /admin ready  Ready 0/2  Waiting for ben, ann", "ann");
  assert.deepEqual(s, { phase: "check", mine: false, ready: 0, total: 2, waiting: ["ben", "ann"], more: 0 });
  assert.equal(run(["Kestrel: Warm-up: play, nothing counts. Type /ready when you are ready for the match."]).phase, "off");
});

test("a pause holds with its reason; a ready check after it opens the check", () => {
  const p = run(["The organiser paused the match: a player lost the connection."]);
  assert.deepEqual(p, { phase: "paused", reason: "a player lost the connection" });
  assert.deepEqual(run(["The organiser paused the match."]), { phase: "paused", reason: null });
  assert.equal(run(["Ready check: type /ready when you are ready to play."], null, p).phase, "check");
});

test("a chat line that says the same words does not start a check", () => {
  assert.equal(run(["Kestrel: Ready check: type /ready when you are ready to play."]).phase, "off");
  assert.equal(run(["Vex: Everybody is ready."], null, { phase: "check", mine: false, ready: 1, total: 2, waiting: null, more: 0 }).phase, "check");
});

test("the centre line gives the count and who the room waits for; mine follows my name", () => {
  const s = run(["Ready check: type /ready when you are ready to play.", "Type /ready  Ready 7/10  Waiting for Lumen, Orbit, Cask  Players: Team X has 4 of 5"], "Lumen");
  assert.deepEqual(s, { phase: "check", mine: false, ready: 7, total: 10, waiting: ["Lumen", "Orbit", "Cask"], more: 0 });
  const later = readyStep(s, "Ready 9/10  Waiting for Cask", "Lumen");
  assert.equal(later.phase === "check" && later.mine, true);
  const many = readyStep(s, "Ready 2/12  Waiting for a, b, c, d, e, f and 4 more", "zed");
  assert.deepEqual(many.phase === "check" ? [many.waiting, many.more] : null, [["a", "b", "c", "d", "e", "f"], 4]);
});

test("READY pressed: mine at once; nothing outside a check", () => {
  const s = run(["Ready check: type /ready when you are ready to play."]);
  assert.equal(readyPressed(s).phase === "check" && (readyPressed(s) as { mine: boolean }).mine, true);
  assert.equal(readyPressed(READY_OFF), READY_OFF);
});
