// keys.ts keyLabel: a key whose number is a character shows that character (the desktop client's numbers follow the
// player's layout), any other key its name. A US layout keeps the labels it had.
import { test } from "node:test";
import assert from "node:assert/strict";

// the page modules read the location and the storage as they load
const g = globalThis as unknown as Record<string, unknown>;
g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
g.localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };
g.window = { location: g.location, localStorage: g.localStorage, addEventListener: () => {}, removeEventListener: () => {} };
const { keyLabel } = await import("../src/keys.ts");

const label = (keysym: number, code: string | null, keyName = "") => keyLabel({ keysym, code, keyName, action: "", player: 1 });

test("a US layout: the same labels as by the key's name", () => {
  const us: Array<[string, number, string]> = [
    ["KeyA", 97, "A"],
    ["KeyZ", 122, "Z"],
    ["Digit3", 51, "3"],
    ["Digit0", 48, "0"],
    ["Quote", 39, "'"],
    ["Backquote", 96, "`"],
    ["Semicolon", 59, ";"],
    ["Comma", 44, ","],
    ["Period", 46, "."],
    ["Slash", 47, "/"],
    ["Minus", 45, "-"],
    ["Equal", 61, "="],
    ["BracketLeft", 91, "["],
    ["BracketRight", 93, "]"],
    ["Backslash", 92, "\\"]
  ];
  for (const [code, sym, want] of us) assert.equal(label(sym, code), want, code);
});

test("the keys that type no character keep their names", () => {
  assert.equal(label(32, "Space"), "space");
  assert.equal(label(13, "Enter"), "enter");
  assert.equal(label(276, "ArrowLeft"), "left");
  assert.equal(label(289, "F8", "F8"), "f8");
  assert.equal(label(260, "Numpad4"), "num 4");
  assert.equal(label(266, "NumpadDecimal"), "num .");
  assert.equal(label(304, "ShiftLeft"), "shift");
  assert.equal(label(127, "Delete"), "del");
});

test("a layout's own characters: what the key prints", () => {
  // German QWERTZ: the key the page calls KeyY is z
  assert.equal(label(122, "KeyY"), "Z");
  assert.equal(label(246, "Semicolon"), "Ö");
  assert.equal(label(223, "Minus"), "ß");
  // French AZERTY
  assert.equal(label(97, "KeyQ"), "A");
  assert.equal(label(233, "Digit2"), "É");
  assert.equal(label(39, "Digit4"), "'");
  assert.equal(label(249, "Quote"), "Ù");
  assert.equal(label(178, "Backquote"), "²");
  assert.equal(label(60, "IntlBackslash"), "<");
  // a character whose capital is outside Latin-1 stays as it is
  assert.equal(label(181, null), "µ");
  assert.equal(label(255, null), "ÿ");
});

test("a number with no name: Settings' paste review (keyName) still names it", () => {
  assert.equal(label(233, null, "233"), "É");
  assert.equal(label(400, null, "400"), "400");
});
