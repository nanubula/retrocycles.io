// Fullscreen's display and refresh rate rows (settings/displayChoice.ts) and the own engine volume row (settings/schema.ts)
import test from "node:test";
import assert from "node:assert/strict";
import { DISPLAY_AUTO, RATE_AUTO, displayChoice, displayOptions, fullscreenDisplay, refreshChoice, refreshOptions } from "../src/settings/displayChoice.ts";
import { ALL_ROWS, optionText } from "../src/settings/schema.ts";
import { t } from "../src/i18n/index.ts";

const GAME_LIST = [
  { index: 0, name: "DELL U2415", main: true, window: false, rate: 60, rates: [50, 60] },
  { index: 1, name: "BenQ XL2546", main: false, window: true, rate: 144, rates: [60, 120, 144, 240] },
  { index: 2, name: "", main: false, window: false, rate: 75, rates: [60, 75] }
];

const values = (options: { value: string }[]) => options.map((o) => o.value);
const texts = (options: Parameters<typeof optionText>[0][]) => options.map(optionText);

test("the display row: automatic first, then the displays after the first, by name and number", () => {
  const options = displayOptions(GAME_LIST, "0");
  assert.deepEqual(values(options), [DISPLAY_AUTO, "1", "2"]);
  assert.equal(optionText(options[0]), t("settings.opt.automatic"));
  assert.deepEqual(texts(options).slice(1), ["BenQ XL2546 (2)", `${t("settings.opt.display-unnamed")} (3)`]);
});

test("a saved display that is not connected shows as itself; before the game's list only automatic and the saved value", () => {
  const gone = displayOptions(GAME_LIST, "4");
  assert.deepEqual(values(gone), ["0", "1", "2", "4"]);
  assert.equal(optionText(gone[3]), t("settings.opt.display-gone", { n: 5 }));
  assert.deepEqual(values(displayOptions(null, "0")), ["0"]);
  assert.deepEqual(values(displayOptions(null, "1")), ["0", "1"]);
  // below 0 and text that is no number are automatic, as in the game
  assert.equal(displayChoice("-3"), "0");
  assert.equal(displayChoice("x"), "0");
  assert.equal(displayChoice("2"), "2");
});

test("the refresh rate row lists the rates of the display fullscreen takes", () => {
  // automatic: the display the window is on
  assert.equal(fullscreenDisplay(GAME_LIST, "0")?.index, 1);
  assert.deepEqual(values(refreshOptions(GAME_LIST, "0", "0")), [RATE_AUTO, "60", "120", "144", "240"]);
  // a chosen display
  assert.deepEqual(values(refreshOptions(GAME_LIST, "2", "0")), ["0", "60", "75"]);
  // a chosen display that is gone: the window's display, as the game does
  assert.equal(fullscreenDisplay(GAME_LIST, "7")?.index, 1);
  // no window flag: the main display
  assert.equal(fullscreenDisplay(GAME_LIST.map((d) => ({ ...d, window: false })), "0")?.index, 0);
  assert.equal(fullscreenDisplay(null, "1"), null);
  assert.equal(optionText(refreshOptions(GAME_LIST, "0", "0")[3]), "144 Hz");
});

test("a saved rate the display does not have shows as itself", () => {
  const options = refreshOptions(GAME_LIST, "2", "144");
  assert.deepEqual(values(options), ["0", "60", "75", "144"]);
  assert.equal(optionText(options[3]), "144 Hz");
  assert.deepEqual(values(refreshOptions(null, "0", "59")), ["0", "59"]);
  assert.equal(refreshChoice("-1"), "0");
  assert.equal(refreshChoice("59.94"), "60");
});

test("the rows are on the desktop client only, with hints, in GRAPHICS display and SOUND", () => {
  const at = (id: string) => {
    const found = ALL_ROWS.filter((p) => p.row.id === id);
    assert.equal(found.length, 1, id);
    return found[0];
  };
  for (const id of ["fullscreen-display", "refresh-rate"]) {
    const { tab, group, row } = at(id);
    assert.equal(tab, "graphics", id);
    assert.equal(group.id, "display", id);
    assert.equal(row.desktopOnly, true, id);
    assert.ok(row.hint, id);
  }
  const { tab, row } = at("own-engine");
  assert.equal(tab, "sound");
  assert.equal(row.desktopOnly, true);
  assert.ok(row.hint);
  assert.equal(row.kind, "slider");
  if (row.kind !== "slider") return;
  assert.equal(row.name, "SOUND_SELF_FACTOR");
  // as loud as before at 100 %; 0.4's 0.25 is 25 %
  assert.equal(row.def, 100);
  assert.equal(row.fromGame?.("0.25"), 25);
  assert.equal(row.toGame?.(50), "0.5");
});
