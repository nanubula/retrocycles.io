// A sign-in popup's result is taken only by the tab that opened the popup, for a while (platform/external.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { POPUP_RESULT_MS, resultExpected } from "../src/platform/external.ts";

test("no popup opened here: the result is not this tab's", () => {
  assert.equal(resultExpected(null, 1000), false);
});

test("a popup opened here: its result is taken until it is too old", () => {
  assert.equal(resultExpected(1000, 1000), true);
  assert.equal(resultExpected(1000, 1000 + POPUP_RESULT_MS), true);
  assert.equal(resultExpected(1000, 1001 + POPUP_RESULT_MS), false);
  assert.equal(resultExpected(5000, 1000), false);
});
