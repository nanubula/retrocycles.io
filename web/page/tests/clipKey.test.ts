// The clip key: combinations read, shown, matched, refused (src/platform/clipKey.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { CLIP_KEY_DEFAULT, checkCombo, comboLabel, comboOf, isCombo, parseCombo } from "../src/platform/clipKey.ts";

const ev = (code: string, mods: { ctrl?: boolean; alt?: boolean; shift?: boolean; meta?: boolean } = {}) => ({ code, ctrlKey: !!mods.ctrl, altKey: !!mods.alt, shiftKey: !!mods.shift, metaKey: !!mods.meta });

test("comboOf names a press with its modifiers in one order", () => {
  assert.equal(comboOf(ev("F8")), "F8");
  assert.equal(comboOf(ev("F10", { alt: true })), "Alt+F10");
  assert.equal(comboOf(ev("KeyC", { shift: true, ctrl: true })), "Ctrl+Shift+KeyC");
  // a modifier alone, or with Meta: no key
  assert.equal(comboOf(ev("AltLeft", { alt: true })), null);
  assert.equal(comboOf(ev("KeyC", { meta: true })), null);
});

test("parseCombo reads a stored key and refuses what is not one", () => {
  assert.deepEqual(parseCombo("Shift+Ctrl+KeyC"), { mods: ["Ctrl", "Shift"], code: "KeyC" });
  assert.deepEqual(parseCombo("F8"), { mods: [], code: "F8" });
  assert.equal(parseCombo(""), null);
  assert.equal(parseCombo("Alt+"), null);
  assert.equal(parseCombo("Alt+Alt+F1"), null);
  assert.equal(parseCombo("Hyper+F1"), null);
  assert.equal(parseCombo("Ctrl+ShiftLeft"), null);
});

test("comboLabel shows the key as a keyboard prints it", () => {
  assert.equal(comboLabel(CLIP_KEY_DEFAULT), "F8");
  assert.equal(comboLabel("Alt+F10"), "Alt+F10");
  assert.equal(comboLabel("Ctrl+Shift+KeyV"), "Ctrl+Shift+V");
  assert.equal(comboLabel("Digit5"), "5");
  assert.equal(comboLabel("BracketLeft"), "[");
  assert.equal(comboLabel("nonsense+"), "");
});

test("isCombo matches the modifiers exactly", () => {
  assert.equal(isCombo(ev("F8"), "F8"), true);
  assert.equal(isCombo(ev("F8", { ctrl: true }), "F8"), false);
  assert.equal(isCombo(ev("F10", { alt: true }), "Alt+F10"), true);
  assert.equal(isCombo(ev("F10"), "Alt+F10"), false);
  assert.equal(isCombo(ev("KeyV", { shift: true, ctrl: true }), "Ctrl+Shift+KeyV"), true);
  assert.equal(isCombo(ev("F8"), null), false);
});

test("checkCombo refuses the browser's keys and keys a game control has", () => {
  const bindings = [
    { code: "KeyD", action: "CYCLE_TURN_LEFT" },
    { code: "ShiftLeft", action: "CYCLE_BRAKE" },
    { code: null, action: "MESS_UP" },
    { code: "F10", action: "INSTANT_CHAT_10" },
    { code: "F13", action: "SCREENSHOT" }
  ];
  assert.deepEqual(checkCombo(ev("F8"), bindings), { ok: true, key: "F8" });
  assert.deepEqual(checkCombo(ev("F9", { alt: true }), bindings), { ok: true, key: "Alt+F9" });
  // an instant chat is a control too
  assert.deepEqual(checkCombo(ev("F10", { alt: true }), bindings), { ok: false, why: "bound", action: "INSTANT_CHAT_10" });
  assert.deepEqual(checkCombo(ev("F13"), bindings), { ok: false, why: "bound", action: "SCREENSHOT" });
  assert.deepEqual(checkCombo(ev("KeyD", { ctrl: true }), bindings), { ok: false, why: "bound", action: "CYCLE_TURN_LEFT" });
  // a modifier of the combination is a game control's key too
  assert.deepEqual(checkCombo(ev("KeyV", { shift: true, ctrl: true }), bindings), { ok: false, why: "bound", action: "CYCLE_BRAKE" });
  assert.deepEqual(checkCombo(ev("KeyC", { shift: true, ctrl: true }), []), { ok: false, why: "reserved" });
  assert.deepEqual(checkCombo(ev("F5"), []), { ok: false, why: "reserved" });
  assert.deepEqual(checkCombo(ev("Escape"), []), { ok: false, why: "reserved" });
  assert.deepEqual(checkCombo(ev("KeyW", { ctrl: true }), []), { ok: false, why: "reserved" });
  assert.deepEqual(checkCombo(ev("KeyS", { meta: true }), []), { ok: false, why: "reserved" });
  assert.deepEqual(checkCombo(ev("ControlLeft", { ctrl: true }), []), { ok: false, why: "modifier" });
});
