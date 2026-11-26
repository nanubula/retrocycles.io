// The 0.4 client's settings the desktop client has (settings/schema.ts): a row each, on the desktop client only, at this
// game's stock value
import test from "node:test";
import assert from "node:assert/strict";
import { ALL_ROWS, type Row } from "../src/settings/schema.ts";
import { buildBlob } from "../src/settings/sync.ts";

const byName = (name: string): { tab: string; group: string; row: Row } => {
  const found = ALL_ROWS.filter((p) => "name" in p.row && p.row.name === name);
  assert.equal(found.length, 1, name);
  return { tab: found[0].tab, group: found[0].group.id, row: found[0].row };
};

// name, tab, group, the stock value in the row's own unit
const ROWS: Array<[string, string, string, string | number]> = [
  ["DISPLAY_COLORED_NAMES_OVER_CYCLES", "hud", "grid", "0"],
  ["FADEOUT_NAME_OPACITY", "hud", "grid", 100],
  ["CHAT_LAYER", "hud", "console", 50],
  ["ENABLE_NAME_HILIGHTING", "hud", "console", "0"],
  ["FONT_TYPE", "hud", "hud", "0"],
  ["LINE_HEIGHT", "hud", "hud", 1],
  ["LOWER_SKY_HEIGHT", "graphics", "effects", 50],
  ["UPPER_SKY_HEIGHT", "graphics", "effects", 100],
  ["UPPER_SKY_SCALE", "graphics", "effects", 1],
  ["UPPER_SKY_RED", "graphics", "effects", 50],
  ["UPPER_SKY_GREEN", "graphics", "effects", 50],
  ["UPPER_SKY_BLUE", "graphics", "effects", 100]
];

test("each 0.4 setting has a row with a hint, on the desktop client, at this game's stock value", () => {
  for (const [name, tab, group, def] of ROWS) {
    const { tab: t, group: g, row } = byName(name);
    assert.equal(t, tab, name);
    assert.equal(g, group, name);
    assert.equal(row.desktopOnly, true, name);
    assert.ok(row.hint, name);
    assert.ok("def" in row && row.def === def, name);
  }
});

test("shares show as percents and go back to the game as 0 to 1", () => {
  for (const name of ["FADEOUT_NAME_OPACITY", "CHAT_LAYER", "UPPER_SKY_RED", "UPPER_SKY_GREEN", "UPPER_SKY_BLUE"]) {
    const { row } = byName(name);
    assert.equal(row.kind, "slider", name);
    if (row.kind !== "slider") continue;
    assert.equal(row.fromGame?.("0.75"), 75, name);
    assert.equal(row.toGame?.(75), "0.75", name);
  }
});

test("the sky rows show only with their sky on", () => {
  assert.deepEqual(byName("LOWER_SKY_HEIGHT").row.showWhen, { name: "LOWER_SKY", value: "1" });
  for (const name of ["UPPER_SKY_HEIGHT", "UPPER_SKY_SCALE", "UPPER_SKY_RED", "UPPER_SKY_GREEN", "UPPER_SKY_BLUE"])
    assert.deepEqual(byName(name).row.showWhen, { name: "UPPER_SKY", value: "1" }, name);
});

test("the text row: this game's bitmap font or 0.4's TrueType font, with 0.4's numbers", () => {
  const { row } = byName("FONT_TYPE");
  assert.equal(row.kind, "segment");
  if (row.kind !== "segment") return;
  assert.deepEqual(row.options.map((o) => o.value), ["0", "3"]);
  assert.deepEqual(row.options.map((o) => o.label), ["settings.opt.classic", "settings.opt.font-04"]);
});

test("line height shows with the TrueType font, sharp text with the bitmap font", () => {
  assert.deepEqual(byName("LINE_HEIGHT").row.showWhen, { name: "FONT_TYPE", value: "0", not: true });
  assert.deepEqual(byName("FONT_SHARP").row.showWhen, { name: "FONT_TYPE", value: "0" });
  const { row } = byName("LINE_HEIGHT");
  assert.equal(row.kind, "slider");
  if (row.kind !== "slider") return;
  assert.ok(row.min > 0);
});

test("the text rows follow the account with the other HUD rows", () => {
  const blob = buildBlob("FONT_TYPE 3\nLINE_HEIGHT 1.25\nFONT_SHARP 1\n", {});
  assert.match(blob, /^FONT_TYPE 3$/m);
  assert.match(blob, /^LINE_HEIGHT 1\.25$/m);
});

test("the names-over-cycles rows follow the account with the other grid rows", () => {
  const blob = buildBlob("DISPLAY_COLORED_NAMES_OVER_CYCLES 1\nFADEOUT_NAME_OPACITY 0.75\n", {});
  assert.match(blob, /^DISPLAY_COLORED_NAMES_OVER_CYCLES 1$/m);
  assert.match(blob, /^FADEOUT_NAME_OPACITY 0\.75$/m);
});
