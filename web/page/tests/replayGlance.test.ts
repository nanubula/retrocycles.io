// The replay viewer's glance (src/components/tournaments/history/replay/glance.ts): the player's own glance keys
// look to the side or back; the viewer's own keys come first; each key up ends its glance once.
import { test } from "node:test";
import assert from "node:assert/strict";
import { HeldGlances, glanceKeys, keyOfCode, replayTakes } from "../src/components/tournaments/history/replay/glance.ts";
import type { AaBinding, GlanceWay } from "../src/aa/types.ts";

const bind = (code: string, action: string, player = 1): AaBinding => ({ keysym: 0, keyName: code, code, action, player });

test("the viewer's keys are taken; F only where the viewer has its full screen button", () => {
  for (const k of [" ", "ArrowLeft", "ArrowRight", "[", "]", ",", ".", "-", "=", "+", "Home", "End", "1", "6", "7", "o", "Z", "x", "v", "h", "c", "b", "?", "/", "Escape"])
    assert.equal(replayTakes(k, false), true, k);
  for (const k of ["a", "d", "s", "w", "q", "e", "j", "8", "0", "ArrowDown", "ArrowUp", "Shift"]) assert.equal(replayTakes(k, false), false, k);
  assert.equal(replayTakes("f", false), true);
  assert.equal(replayTakes("f", true), false);
});

test("codes to the keys the viewer reads", () => {
  assert.equal(keyOfCode("KeyA"), "a");
  assert.equal(keyOfCode("Digit3"), "3");
  assert.equal(keyOfCode("Numpad0"), "0");
  assert.equal(keyOfCode("BracketLeft"), "[");
  assert.equal(keyOfCode("ArrowLeft"), "ArrowLeft");
  assert.equal(keyOfCode("ArrowDown"), null);
  assert.equal(keyOfCode("ShiftLeft"), null);
});

test("player 1's glance keys, less the viewer's own, in the order left, right, back", () => {
  const bindings = [
    bind("KeyD", "GLANCE_RIGHT"),
    bind("KeyS", "GLANCE_BACK"),
    bind("KeyA", "GLANCE_LEFT"),
    bind("Numpad0", "GLANCE_LEFT"),
    bind("ArrowLeft", "GLANCE_LEFT"), // seek wins
    bind("KeyZ", "GLANCE_RIGHT"), // next cycle wins
    bind("KeyJ", "GLANCE_LEFT", 2), // another player's
    bind("KeyF", "GLANCE_BACK"), // full screen in the browser
    bind("KeyX", "CYCLE_TURN_LEFT")
  ];
  assert.deepEqual(glanceKeys(bindings, false).map((k) => k.code + ":" + k.way), ["KeyA:left", "Numpad0:left", "KeyD:right", "KeyS:back"]);
  assert.deepEqual(glanceKeys(bindings, true).map((k) => k.code + ":" + k.way), ["KeyA:left", "Numpad0:left", "KeyD:right", "KeyS:back", "KeyF:back"]);
  assert.deepEqual(glanceKeys([bind("KeyA", "GLANCE_LEFT"), { ...bind("KeyA", "GLANCE_RIGHT"), code: null }], false).length, 1);
});

test("a held glance: one press, repeats taken quietly, one release; focus loss ends them all", () => {
  const sent: string[] = [];
  const held = new HeldGlances((way: GlanceWay, down: boolean) => sent.push(way + (down ? " down" : " up")));
  const keys = glanceKeys([bind("KeyA", "GLANCE_LEFT"), bind("KeyS", "GLANCE_BACK")], false);
  let reads = 0;
  const read = () => (reads++, keys);
  assert.equal(held.down("KeyA", read), true);
  assert.equal(held.down("KeyA", read), true); // the key's repeat
  assert.equal(reads, 1);
  assert.equal(held.down("KeyQ", read), false);
  assert.equal(held.up("KeyQ"), false);
  assert.equal(held.up("KeyA"), true);
  assert.equal(held.up("KeyA"), false);
  held.down("KeyA", read);
  held.down("KeyS", read);
  assert.equal(held.size, 2);
  held.clear();
  assert.equal(held.size, 0);
  assert.deepEqual(sent, ["left down", "left up", "left down", "back down", "left up", "back up"]);
});
