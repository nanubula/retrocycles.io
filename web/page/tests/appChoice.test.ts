// The invite links row (src/settings/appChoice.ts, Settings > Player): the undo of the invite panel's ALWAYS PLAY IN THE
// BROWSER. It reads and writes rc.appChoice, ask is the default, and it shows only where the panel can show.
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
(globalThis as { localStorage?: unknown }).localStorage = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};
saved.set("rc.appChoice", "browser");

const { APP_CHOICE_KEY, appChoice, appChoiceRowShown, setAppChoice } = await import("../src/settings/appChoice.ts");
const { ALL_ROWS, TOUCH_ROWS } = await import("../src/settings/schema.ts");

test("the panel's ALWAYS shows in the row, and ask (the reset) clears it", () => {
  assert.equal(APP_CHOICE_KEY, "rc.appChoice");
  assert.equal(appChoice(), "browser");
  setAppChoice("ask");
  assert.equal(appChoice(), "ask");
  assert.equal(saved.has("rc.appChoice"), false);
  setAppChoice("browser");
  assert.equal(saved.get("rc.appChoice"), "browser");
  setAppChoice("ask");
});

test("only a browser on a computer: not the desktop client, the embed, a phone or a tablet", () => {
  assert.ok(appChoiceRowShown({ desktop: false, embed: false, device: "desktop" }));
  assert.ok(!appChoiceRowShown({ desktop: true, embed: false, device: "desktop" }));
  assert.ok(!appChoiceRowShown({ desktop: false, embed: true, device: "desktop" }));
  assert.ok(!appChoiceRowShown({ desktop: false, embed: false, device: "phone" }));
  assert.ok(!appChoiceRowShown({ desktop: false, embed: false, device: "tablet" }));
  assert.ok(!TOUCH_ROWS.has("app-choice"));
});

test("FIND has it by its words", () => {
  const row = ALL_ROWS.find((p) => p.row.id === "app-choice");
  assert.ok(row);
  assert.equal(row.tab, "player");
  assert.ok(row.row.keywords?.includes("invite"));
});
