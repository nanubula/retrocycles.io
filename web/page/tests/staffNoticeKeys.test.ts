// The staff notice takes the focus when it comes; its confirm keys wait a moment (components/StaffNotice.tsx).
import { test } from "node:test";
import assert from "node:assert/strict";
import { NOTICE_KEYS_AFTER_MS, noticeKeysOpen } from "../src/components/StaffNotice.tsx";

test("a key right after the notice shows does not confirm it", () => {
  assert.equal(NOTICE_KEYS_AFTER_MS, 500);
  assert.equal(noticeKeysOpen(1000, 1000), false);
  assert.equal(noticeKeysOpen(1000, 1499), false);
  assert.equal(noticeKeysOpen(1000, 1500), true);
});
