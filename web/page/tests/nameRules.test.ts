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

test("no colour code at the end of a kept name, and no piece of one that the cut made", () => {
  assert.equal(cutName("Name0x123456"), "Name");
  assert.equal(cutName("Plain"), "Plain");
  assert.equal(cutName("abcdefghijklm0xffzz"), "abcdefghijklm");
  assert.equal(cutName("abcdefghijk0xff88zz"), "abcdefghijk");
});

test("a whole name keeps what only looks like a piece of a code", () => {
  assert.equal(cutName("10x10"), "10x10");
  assert.equal(cutName("0xff0000Very0x00"), "0xff0000Very0x00");
  assert.equal(cutName("0x"), "0x");
  assert.equal(cutName("10x"), "10x");
  assert.equal(cutName("10x0x123456"), "10x");
  // only codes after the fifteenth character that shows: no cut, the piece stays
  assert.equal(cutName("abcdefghijklm0x" + "0x123456"), "abcdefghijklm0x");
});

test("a typed change past the limit is refused whole, a code being typed does not count", () => {
  const name = "Speedracer";
  // the code typed before the name, one character at a time
  let typed = name;
  for (let i = 1; i <= 8; i++) typed = typedName("0xff8800".slice(0, i) + name, typed).value;
  assert.equal(typed, "0xff8800Speedracer");
  assert.equal(typedName("Fifteen_letters" + "X", "Fifteen_letters").value, "Fifteen_letters");
  assert.equal(typedName("a".repeat(20), "Kid").value, "Kid");
  // a name too long already is cut
  assert.equal(typedName("a".repeat(20), "b".repeat(20)).value, "a".repeat(15));
  assert.equal(typedName("Name0x12").value, "Name0x12");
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
