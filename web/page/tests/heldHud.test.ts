// The account's settings applied while a game runs under the page's HUD (compact.ts): the HUD switches the page holds
// stay the page's in the game, and the account's values come back at the game's end.
import { test } from "node:test";
import assert from "node:assert/strict";
const g = globalThis as unknown as Record<string, unknown>;
if (!g.window) g.window = { setTimeout, clearTimeout };
if (!g.location) g.location = { search: "", pathname: "/", hostname: "retrocycles.invalid", href: "https://retrocycles.invalid/", origin: "https://retrocycles.invalid" };
const { holdHudValuesForTest, withHeldHudValues } = await import("../src/compact.ts");

test("no game under the page's HUD: the lines go to the game as they are", () => {
  holdHudValuesForTest(null);
  assert.equal(withHeldHudValues("SHOW_SPEED 1\nCOLOR_R_1 3"), "SHOW_SPEED 1\nCOLOR_R_1 3");
});

test("in a game under the page's HUD: the held switches become the player's own, the rest goes to the game", () => {
  const own: Record<string, string> = { SHOW_SPEED: "0", SHOW_RUBBER: "1" };
  holdHudValuesForTest(own);
  assert.equal(withHeldHudValues("SHOW_SPEED 1\nCOLOR_R_1 3\nshow_rubber 0\n"), "COLOR_R_1 3\n");
  assert.deepEqual(own, { SHOW_SPEED: "1", SHOW_RUBBER: "0" });
  holdHudValuesForTest(null);
});
