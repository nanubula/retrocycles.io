// The Server Browser's list kept for the tab's session (servers.ts): what a reload may show at once, and how often the
// page load asks the platform again after a failure.
import { test } from "node:test";
import assert from "node:assert/strict";
const g = globalThis as unknown as { location?: unknown };
// servers.ts reads the page address when it loads (links.ts)
g.location ??= { search: "", hash: "", pathname: "/", href: "http://localhost/", origin: "http://localhost", hostname: "localhost" };
const { KEPT_BOARD_MAX_MS, PING_AGAIN_MS, boardRetryDelay, loadKeptBoard, pingDue, readKeptBoard, storeKeptBoard } = await import("../src/servers.ts");

const list = [{ name: "Fortress", url: "wss://nj.example/signal/fort1", description: "" }];

test("a kept list comes back with its time", () => {
  const raw = JSON.stringify({ list, at: 1000 });
  assert.deepEqual(readKeptBoard(raw, 2000), { list, at: 1000 });
});

test("no list, an empty one, a broken one or one too old is none", () => {
  assert.equal(readKeptBoard(null, 2000), null);
  assert.equal(readKeptBoard("", 2000), null);
  assert.equal(readKeptBoard("{not json", 2000), null);
  assert.equal(readKeptBoard(JSON.stringify({ list: [], at: 1000 }), 2000), null);
  assert.equal(readKeptBoard(JSON.stringify({ list: "x", at: 1000 }), 2000), null);
  assert.equal(readKeptBoard(JSON.stringify({ list }), 2000), null);
  assert.equal(readKeptBoard(JSON.stringify({ list, at: 1000 }), 1000 + KEPT_BOARD_MAX_MS), null);
  // a time from the future (a clock set back) is none
  assert.equal(readKeptBoard(JSON.stringify({ list, at: 5000 }), 2000), null);
});

test("a stored list is the one loaded, also without sessionStorage", () => {
  storeKeptBoard(list, 1234);
  assert.deepEqual(loadKeptBoard(), { list, at: 1234 });
});

test("after a failure the page load asks again, later each time, then stops", () => {
  assert.equal(boardRetryDelay(0), null);
  const waits: number[] = [];
  for (let n = 1; boardRetryDelay(n) !== null; n++) waits.push(boardRetryDelay(n)!);
  assert.deepEqual(waits.slice(0, 4), [2000, 5000, 10000, 20000]);
  assert.ok(waits.length >= 5 && waits.every((w, i) => i === 0 || w >= waits[i - 1]));
  assert.ok(waits.reduce((a, b) => a + b, 0) >= 2 * 60000);
});

test("a ping host is timed once, again after a while, and at once after a failure (no try kept)", () => {
  assert.equal(pingDue(undefined, 5000), true);
  // timed (or timing) a moment ago
  assert.equal(pingDue(5000, 6000), false);
  assert.equal(pingDue(5000, 5000 + PING_AGAIN_MS - 1), false);
  assert.equal(pingDue(5000, 5000 + PING_AGAIN_MS), true);
  // a clock set back
  assert.equal(pingDue(5000, 4000), true);
});
