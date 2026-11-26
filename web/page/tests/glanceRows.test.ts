// The glance group of CAMERA (settings/schema.ts): this game's glance or a 0.4 mode (CAMERA_GLANCE_MODE), the rows each has
import test from "node:test";
import assert from "node:assert/strict";
import { ALL_ROWS, type Row } from "../src/settings/schema.ts";
import { GLANCE_029, GLANCE_HELD } from "../src/settings/presets.ts";

const row = (id: string): Row => {
  const found = ALL_ROWS.find((p) => p.row.id === id);
  assert.ok(found, id);
  return found.row;
};

test("the glance type row: this game's glance by default, then the three 0.4 modes", () => {
  const mode = row("glance-mode");
  assert.equal(mode.kind, "choice");
  if (mode.kind !== "choice") return;
  assert.equal(mode.name, "CAMERA_GLANCE_MODE");
  assert.equal(mode.def, "-1");
  assert.deepEqual(mode.options.map((o) => o.value), ["-1", "0", "1", "2"]);
});

test("the rows of this game's glance do not apply while a 0.4 mode is on", () => {
  for (const id of ["glance-held", "glance-snap", "glance-hold", "glance-takeover"]) {
    assert.deepEqual(row(id).needs, { name: "CAMERA_GLANCE_MODE", value: "-1", note: "settings.note.glanceOurs" }, id);
    assert.equal(row(id).showWhen, undefined, id);
  }
});

test("the 0.4 modes' own rows show only while one is on", () => {
  for (const [id, name, def] of [["glance-return", "CAMERA_GLANCE_RETURN", "1"], ["glance-stacking", "CAMERA_GLANCE_STACKING", "0"]]) {
    const r = row(id);
    assert.equal(r.kind, "toggle");
    if (r.kind !== "toggle") continue;
    assert.equal(r.name, name);
    assert.equal(r.def, def);
    assert.deepEqual(r.showWhen, { name: "CAMERA_GLANCE_MODE", value: "-1", not: true });
  }
});

test("the held glance keeps its values", () => {
  assert.deepEqual(GLANCE_HELD, { CAMERA_GLANCE_SNAP: "1", CAMERA_GLANCE_HOLD: "1", CAMERA_GLANCE_TAKEOVER: "0" });
  assert.deepEqual(GLANCE_029, { CAMERA_GLANCE_SNAP: "0", CAMERA_GLANCE_HOLD: "0", CAMERA_GLANCE_TAKEOVER: "1" });
  assert.equal(row("glance-held").label, "settings.row.glance-held");
});
