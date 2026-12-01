// The platform's clock from the Date header of its answers (src/platform/serverClock.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { dateOffset, nextOffset, noteServerDate, serverNow } from "../src/platform/serverClock.ts";

const at = (iso: string) => Date.parse(iso);

test("server clock: a device 40 s slow gets +40 s", () => {
  const sent = at("2026-12-06T18:00:00.000Z") - 40_000;
  const off = dateOffset("Sun, 06 Dec 2026 18:00:00 GMT", sent, sent + 200);
  assert.ok(off !== null && Math.abs(off - 40_400) < 1);
});

test("server clock: no header, a bad one, or a slow answer give nothing", () => {
  const sent = at("2026-12-06T18:00:00.000Z");
  assert.equal(dateOffset(null, sent, sent + 100), null);
  assert.equal(dateOffset("not a date", sent, sent + 100), null);
  assert.equal(dateOffset("Sun, 06 Dec 2026 18:00:00 GMT", sent, sent + 5000), null);
  assert.equal(dateOffset("Sun, 06 Dec 2026 18:00:00 GMT", sent, sent - 1), null);
});

test("server clock: the kept offset moves only by more than a second", () => {
  assert.equal(nextOffset(0, null), 0);
  assert.equal(nextOffset(0, 600), 0);
  assert.equal(nextOffset(0, -40_400), -40_400);
  assert.equal(nextOffset(-40_400, -40_100), -40_400);
  assert.equal(nextOffset(-40_400, 0), 0);
});

test("server clock: an unreadable header keeps the device's clock", () => {
  const before = Date.now();
  noteServerDate(null, before, before + 50);
  assert.ok(Math.abs(serverNow() - Date.now()) < 5);
  const sent = Date.now();
  noteServerDate(new Date(sent + 60_000).toUTCString(), sent, sent + 10);
  assert.ok(serverNow() - Date.now() > 59_000);
});
