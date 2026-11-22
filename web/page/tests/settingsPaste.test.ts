// What a pasted settings text may never set (settings/pasteNever.ts, used by settings/cfg.ts readPaste).
import { test } from "node:test";
import assert from "node:assert/strict";
import { meansNothingNow, neverPasted } from "../src/settings/pasteNever.ts";

// the desktop rows of Settings (settings/schema.ts)
const ROWS = new Set(["DESKTOP_CLOSE_PAGE_IN_GAME", "DESKTOP_UPDATE_CHANNEL", "CAMERA_FOLLOW"]);
const isRow = (name: string) => ROWS.has(name);

test("a paste never sets the desktop client's own items", () => {
  for (const name of ["DESKTOP_TEST_BROWSER", "DESKTOP_PAGE_FOLDER", "DESKTOP_SESSION_STORE", "DESKTOP_ANYTHING_NEW"]) assert.equal(neverPasted(name, isRow), true, name);
});

test("the desktop rows of Settings still paste", () => {
  for (const name of ["DESKTOP_CLOSE_PAGE_IN_GAME", "DESKTOP_UPDATE_CHANNEL"]) assert.equal(neverPasted(name, isRow), false, name);
});

test("an old DESKTOP_UPDATE line is skipped with no word, and nothing else is", () => {
  assert.equal(meansNothingNow("DESKTOP_UPDATE"), true);
  for (const name of ["DESKTOP_UPDATE_CHANNEL", "DESKTOP_UPDATE_NOW", "DESKTOP_CLOSE_PAGE_IN_GAME", "CAMERA_FOLLOW", "PASSWORD"]) assert.equal(meansNothingNow(name), false, name);
});

test("logins, stored passwords and server settings stay refused, rows or not", () => {
  for (const name of ["PASSWORD", "USER_NAME", "ADMIN_PASS", "GLOBAL_ID", "AUTO_LOGIN", "PLAYER_2", "SERVER_NAME", "TEXT_OUT_MODE"]) assert.equal(neverPasted(name, () => true), true, name);
  assert.equal(neverPasted("CAMERA_FOLLOW", isRow), false);
  assert.equal(neverPasted("PLAYER_1", isRow), false);
});
