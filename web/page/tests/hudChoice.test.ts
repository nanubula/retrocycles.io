import test from "node:test";
import assert from "node:assert/strict";
import { CLASSIC_HUD_OPTIONS, HUD_029, HUD_FILES_04, classicHudChoice, classicHudValues, is04 } from "../src/settings/hudChoice.ts";

test("the classic HUD row reads the 0.2.9 HUD or a 0.4 HUD from COCKPIT_FILE", () => {
  assert.equal(classicHudChoice(""), HUD_029);
  assert.equal(classicHudChoice("AATeam/classic.aacockpit.xml"), "AATeam/classic.aacockpit.xml");
  // a name the game does not have draws its default, the first
  assert.equal(classicHudChoice("AATeam/wrtlprnft-0.0.1.aacockpit.xml"), HUD_FILES_04[0].file);
  assert.equal(is04(""), false);
  assert.equal(is04("AATeam/classic.aacockpit.xml"), true);
});

test("each choice sets COCKPIT_FILE and turns the HUD on", () => {
  assert.deepEqual(classicHudValues(HUD_029), [["COCKPIT_FILE", ""], ["SHOW_HUD", "1"]]);
  for (const h of HUD_FILES_04) {
    assert.deepEqual(classicHudValues(h.file), [["COCKPIT_FILE", h.file], ["SHOW_HUD", "1"]]);
    assert.equal(classicHudChoice(h.file), h.file);
  }
});

test("the row offers 0.2.9 and the two 0.4 HUDs", () => {
  assert.deepEqual(
    CLASSIC_HUD_OPTIONS.map((o) => o.value),
    [HUD_029, "Anonymous/standard-0.0.1.aacockpit.xml", "AATeam/classic.aacockpit.xml"]
  );
});
