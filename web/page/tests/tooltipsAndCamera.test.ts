// The page's own tooltips (components/Tips.tsx): no element the page draws carries a title, which the browser can
// show in its own box (an SVG's <title> too); and the camera's sliders reach as far as CAMERA_LIMITS says.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readdirSync, readFileSync, statSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { ALL_ROWS, CAMERA_LIMITS, type SliderRow } from "../src/settings/schema.ts";

function tsxFiles(dir: string): string[] {
  return readdirSync(dir).flatMap((n) => {
    const p = join(dir, n);
    return statSync(p).isDirectory() ? tsxFiles(p) : p.endsWith(".tsx") ? [p] : [];
  });
}

test("no title on an element the page draws: data-tip, the page's tooltip", () => {
  const found: string[] = [];
  for (const f of tsxFiles(fileURLToPath(new URL("../src", import.meta.url)))) {
    const lines = readFileSync(f, "utf-8").split("\n");
    lines.forEach((line, i) => {
      if (/^\s*(\/\/|\*|\/\*)/.test(line)) return; // a comment
      if (/<title[\s>]/.test(line)) found.push(f + ":" + (i + 1) + " <title>");
      const at = line.search(/(?<![\w-])title=/);
      if (at < 0) return;
      // the tag the attribute is on: the last "<Tag" before it (a component's own title prop is not an attribute)
      const before = lines.slice(Math.max(0, i - 40), i).join("\n") + "\n" + line.slice(0, at);
      const tags = [...before.matchAll(/<([A-Za-z][\w.]*)/g)];
      const tag = tags.length ? tags[tags.length - 1][1] : "";
      if (/^[a-z]/.test(tag)) found.push(f + ":" + (i + 1) + " <" + tag + ">");
    });
  }
  assert.deepEqual(found, []);
});

test("the camera's sliders: the limits the rig drags in", () => {
  const slider = (name: string) => ALL_ROWS.map((p) => p.row).find((r): r is SliderRow => r.kind === "slider" && r.name === name);
  for (const pre of ["CAMERA_CUSTOM", "CAMERA_GLANCE"]) {
    assert.deepEqual([slider(pre + "_BACK")?.min, slider(pre + "_BACK")?.max], [CAMERA_LIMITS.back.min, CAMERA_LIMITS.back.max]);
    assert.deepEqual([slider(pre + "_RISE")?.min, slider(pre + "_RISE")?.max], [CAMERA_LIMITS.rise.min, CAMERA_LIMITS.rise.max]);
    assert.deepEqual([slider(pre + "_PITCH")?.min, slider(pre + "_PITCH")?.max], [CAMERA_LIMITS.tilt.min, CAMERA_LIMITS.tilt.max]);
    for (const s of ["_BACK_FROMSPEED", "_RISE_FROMSPEED"]) assert.equal(slider(pre + s)?.max, CAMERA_LIMITS.fromSpeed.max);
  }
  // wider than the old 40 m back, 30 m up, -10 to 80 degrees
  assert.ok(CAMERA_LIMITS.back.max >= 100 && CAMERA_LIMITS.rise.max >= 100);
  assert.ok(CAMERA_LIMITS.tilt.min <= -80 && CAMERA_LIMITS.tilt.max >= 85);
});
