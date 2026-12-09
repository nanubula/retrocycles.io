// The settings a bug report sends (src/bugs/settings.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { DIAGNOSTIC_SETTINGS, reportSettingNames } from "../src/bugs/settings.ts";
import { SETTINGS_MAX } from "../src/bugs/report.ts";

test("the graphics and HUD rows and the diagnostic settings, each once", () => {
  const names = reportSettingNames();
  assert.equal(new Set(names).size, names.length);
  for (const name of ["BROWSER_QUALITY", "SHOW_HUD", "SHOW_SPEED", "CHAT_LAYER", ...DIAGNOSTIC_SETTINGS]) assert.ok(names.includes(name), name);
});

test("the interface parts, the window and the gauges' size and place are in it", () => {
  const names = reportSettingNames();
  for (const name of ["INTERFACE_CHAT", "INTERFACE_HUD", "TEXT_OUT", "FULLSCREEN", "HUD_MAX_WIDTH", "SPEED_GAUGE_SIZE", "RUBBER_GAUGE_LOCY", "BRAKE_GAUGE_LOCX"])
    assert.ok(names.includes(name), name);
});

test("never the player's instant chat lines, the name or a password", () => {
  for (const name of reportSettingNames()) assert.ok(!/^INSTANT_CHAT_STRING|^PLAYER_\d|PASSWORD/.test(name), name);
});

test("within the platform's limit with the page's own setting", () => {
  assert.ok(reportSettingNames(1).length <= SETTINGS_MAX - 1);
  assert.ok(reportSettingNames(SETTINGS_MAX).length === 0);
  for (const name of reportSettingNames()) assert.ok(name.length <= 64, name);
});
