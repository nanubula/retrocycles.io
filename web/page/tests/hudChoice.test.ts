import test from "node:test";
import assert from "node:assert/strict";
import { CLASSIC_HUD_OPTIONS, HUD_029, HUD_FILES_04, classicHudChoice, classicHudOptions, classicHudValues, cockpitFileText, is04, ownHudLabel } from "../src/settings/hudChoice.ts";

const GAME_LIST = [
  { file: "Anonymous/standard-0.0.1.aacockpit.xml", title: "0.4 Standard", builtIn: true },
  { file: "AATeam/classic.aacockpit.xml", title: "0.4 Classic", builtIn: true },
  { file: "vov/mine-0.0.1.aacockpit.xml", title: "vov/mine-0.0.1.aacockpit.xml", builtIn: false },
  { file: "zed.aacockpit.xml", title: "zed.aacockpit.xml", builtIn: false }
];

test("the classic HUD row reads the 0.2.9 HUD or a 0.4 HUD from COCKPIT_FILE", () => {
  assert.equal(classicHudChoice(""), HUD_029);
  assert.equal(classicHudChoice("AATeam/classic.aacockpit.xml"), "AATeam/classic.aacockpit.xml");
  // a name the page does not know stays as it is
  assert.equal(classicHudChoice("AATeam/wrtlprnft-0.0.1.aacockpit.xml"), "AATeam/wrtlprnft-0.0.1.aacockpit.xml");
  assert.equal(is04(""), false);
  assert.equal(is04("AATeam/classic.aacockpit.xml"), true);
});

test("each choice sets COCKPIT_FILE and turns the HUD on", () => {
  assert.deepEqual(classicHudValues(HUD_029), [["COCKPIT_FILE", ""], ["SHOW_HUD", "1"]]);
  for (const h of HUD_FILES_04) {
    assert.deepEqual(classicHudValues(h.file), [["COCKPIT_FILE", h.file], ["SHOW_HUD", "1"]]);
    assert.equal(classicHudChoice(h.file), h.file);
  }
  assert.deepEqual(classicHudValues("vov/mine-0.0.1.aacockpit.xml"), [["COCKPIT_FILE", "vov/mine-0.0.1.aacockpit.xml"], ["SHOW_HUD", "1"]]);
});

test("the row offers 0.2.9 and the two 0.4 HUDs before the game says its list", () => {
  assert.deepEqual(
    CLASSIC_HUD_OPTIONS.map((o) => o.value),
    [HUD_029, "Anonymous/standard-0.0.1.aacockpit.xml", "AATeam/classic.aacockpit.xml"]
  );
  assert.deepEqual(classicHudOptions(null).map((o) => o.value), CLASSIC_HUD_OPTIONS.map((o) => o.value));
});

test("the player's own HUD files come after the built-in ones, by the game's list", () => {
  const options = classicHudOptions(GAME_LIST, "vov/mine-0.0.1.aacockpit.xml");
  assert.deepEqual(
    options.map((o) => o.value),
    [HUD_029, "Anonymous/standard-0.0.1.aacockpit.xml", "AATeam/classic.aacockpit.xml", "vov/mine-0.0.1.aacockpit.xml", "zed.aacockpit.xml"]
  );
  assert.deepEqual(options.slice(3).map((o) => ("raw" in o ? o.raw : "")), ["vov/mine-0.0.1", "zed"]);
  assert.equal(ownHudLabel("x/Y.AACOCKPIT.XML"), "x/Y");
});

test("a HUD file with a blank in its name goes to the game in quotes", () => {
  assert.deepEqual(classicHudValues("my hud.aacockpit.xml"), [["COCKPIT_FILE", '"my hud.aacockpit.xml"'], ["SHOW_HUD", "1"]]);
  assert.equal(cockpitFileText('a "b"\\c.aacockpit.xml'), '"a \\"b\\"\\\\c.aacockpit.xml"');
  assert.equal(cockpitFileText("vov/mine-0.0.1.aacockpit.xml"), "vov/mine-0.0.1.aacockpit.xml");
});

test("a COCKPIT_FILE the list does not have shows as itself and is never written over", () => {
  // the game has not said its list yet, and the player's file is set
  const before = classicHudOptions(null, "vov/mine-0.0.1.aacockpit.xml");
  assert.equal(before.length, CLASSIC_HUD_OPTIONS.length + 1);
  assert.equal(before[before.length - 1].value, "vov/mine-0.0.1.aacockpit.xml");
  // a name no list has
  const odd = classicHudOptions(GAME_LIST, "gone/old.aacockpit.xml");
  assert.equal(odd[odd.length - 1].value, "gone/old.aacockpit.xml");
  assert.equal(odd.filter((o) => o.value === "gone/old.aacockpit.xml").length, 1);
  // the empty value is the 0.2.9 HUD, which is always there
  assert.equal(classicHudOptions(GAME_LIST, "").length, 5);
});
