// The player's name as the rooms keep it (src/nameRules.ts): cut by the characters it shows, never inside a colour code,
// the same as the import of old settings (src/tools/tSettingsImport.cpp CutName)
import { test } from "node:test";
import assert from "node:assert/strict";
import { NAME_SHOWN_MAX, cutName, keepableName, lettersOutside, limitName, shownLength, typedName } from "../src/nameRules.ts";

test("colour codes do not count", () => {
  assert.equal(shownLength("0xff0000Very0x00ff00LongName"), 12);
  assert.equal(shownLength("0xRESETTName"), 4);
  assert.equal(shownLength("0xzzzzzzAB"), 10);
});

test("a long name is cut by what it shows, its codes whole", () => {
  assert.equal(NAME_SHOWN_MAX, 15);
  assert.equal(cutName("SixteenLettersAB"), "SixteenLettersA");
  assert.equal(cutName("0xff0000Very0x00ff00LongName0x0000ffWithColours"), "0xff0000Very0x00ff00LongName0x0000ffWit");
  assert.equal(cutName("FifteenLettersA0x123456B"), "FifteenLettersA");
});

test("no colour code or piece of one at the end of a kept name", () => {
  assert.equal(cutName("Name0x123456"), "Name");
  assert.equal(cutName("0xff0000Very0x00"), "0xff0000Very");
  assert.equal(cutName("0x"), "");
  assert.equal(cutName("Plain"), "Plain");
});

test("while typing, a code being typed stays and nothing goes past the limit", () => {
  assert.equal(limitName("Name0x12"), "Name0x12");
  assert.equal(limitName("0xff0000" + "a".repeat(20)), "0xff0000" + "a".repeat(15));
  assert.equal(limitName("a".repeat(15) + "0x123456"), "a".repeat(15));
});

test("letters the game cannot keep are named and taken out", () => {
  const typed = typedName("漢字テスト😀Ωé");
  assert.equal(typed.value, "é");
  assert.deepEqual(typed.refused, ["漢", "字", "テ", "ス", "ト", "😀", "Ω"]);
  assert.deepEqual(lettersOutside("Ŝŝ Ŝ"), ["Ŝ", "ŝ"]);
  assert.equal(keepableName("Zoë Łukasz"), "Zoë ukasz");
  assert.deepEqual(typedName("Plain").refused, []);
});
