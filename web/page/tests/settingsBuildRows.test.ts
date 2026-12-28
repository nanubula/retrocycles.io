// Rows a build does not have (settings/schema.ts browserOnly, deskShowWhen) and the desktop client's update rows
import test from "node:test";
import assert from "node:assert/strict";
import { ALL_ROWS } from "../src/settings/schema.ts";
import { t } from "../src/i18n/index.ts";

const at = (id: string) => {
  const found = ALL_ROWS.filter((p) => p.row.id === id);
  assert.equal(found.length, 1, id);
  return found[0].row;
};

test("the frame rate row is the browser's only; the frame cap shows on the desktop client unless VSYNC is on", () => {
  const rate = at("frame-rate");
  assert.equal(rate.browserOnly, true);
  const cap = at("max-fps");
  assert.deepEqual(cap.showWhen, { name: "UNCAPPED_FPS", value: "1" });
  assert.deepEqual(cap.deskShowWhen, { name: "ARMAGETRON_VSYNC", value: "0", not: true });
  // no row is for one build and the other at once
  for (const { row } of ALL_ROWS) assert.ok(!(row.browserOnly && row.desktopOnly), row.id);
});

test("test releases is a switch on DESKTOP_UPDATE_CHANNEL; the version row; no highest frame rate row", () => {
  const channel = at("update-channel");
  assert.equal(channel.kind, "toggle");
  if (channel.kind !== "toggle") return;
  assert.equal(channel.name, "DESKTOP_UPDATE_CHANNEL");
  assert.equal(channel.def, "0");
  assert.equal(t("settings.row.update-channel"), "test releases");
  assert.equal(t("settings.row.update-status"), "version");
  assert.equal(ALL_ROWS.filter((p) => p.row.id === "interface-fastest").length, 0);
  assert.ok(ALL_ROWS.some((p) => p.row.id === "interface-close-page"));
});

test("the chat and the scores say what page and modern are", () => {
  assert.equal(at("interface-chat").hint, "settings.row.interface-chat.hint");
  assert.equal(at("interface-scores").hint, "settings.row.interface-play.hint");
});

test("vsync is the desktop client's row beside the frame cap: on, off, driver's choice, off by default", () => {
  const vsync = at("vsync");
  assert.equal(vsync.kind, "segment");
  if (vsync.kind !== "segment") return;
  assert.equal(vsync.name, "ARMAGETRON_VSYNC");
  assert.equal(vsync.desktopOnly, true);
  assert.equal(vsync.def, "2");
  assert.equal(vsync.deskDef, "2");
  assert.deepEqual(
    vsync.options.map((o) => ["value" in o ? o.value : "", "label" in o ? t(o.label) : ""]),
    [
      ["0", "on"],
      ["2", "off"],
      ["1", "driver's choice"]
    ]
  );
  for (const word of ["vsync", "vertical sync"]) assert.ok(vsync.keywords?.includes(word), word);
  // in the frame rate's group, before the cap; the cap hides only for "on"
  const group = ALL_ROWS.find((p) => p.row.id === "vsync")!.group;
  const ids = group.rows.map((r) => r.id);
  assert.ok(ids.indexOf("vsync") >= 0 && ids.indexOf("vsync") < ids.indexOf("max-fps"));
  const when = at("max-fps").deskShowWhen!;
  const capShown = (v: string) => (v === when.value) !== !!when.not;
  assert.deepEqual(vsync.options.map((o) => capShown(o.value)), [false, true, true]);
});
