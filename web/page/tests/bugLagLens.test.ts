// The lag lens in a bug report (src/bugs/lagLens.ts): the game's answer read, the snapshots kept on the
// device, the events under the platform's 2 KiB of data each, and the report's limits that never cut them.
import { test } from "node:test";
import assert from "node:assert/strict";
import {
  LAG_DATA_MAX,
  LAG_SAVED_MAX,
  LAG_STORE_MAX,
  isLagEvent,
  lagContext,
  lagEvents,
  mergeSaved,
  parseLagRing,
  readStore,
  ringEvents,
  sentUpTo,
  storeText,
  type LagSnapshot
} from "../src/bugs/lagLens.ts";
import { BODY_MAX, EVENTS_MAX, buildReport, fitBody } from "../src/bugs/report.ts";
import type { BugEvent } from "../src/bugs/recorder.ts";

const AT = 1_766_000_000_000;

function snapshot(why: string, at: number, rows = 600): LagSnapshot {
  const list: Array<Array<number | null>> = [];
  for (let i = 0; i < rows; i++) list.push([0, (rows - i) * 50, 100 + i * 0.05, 1.2345, 10.5 + i * 0.01, 31.25, 16, 72, -0.0123]);
  list.push([1, 0, 130, 129.95, 1.5, 2.75, null, null, 12.5]);
  return { v: 1, why, at, gameTime: 130.02, client: 3, player: 17, rubberMax: 5, roundStem: null, rounds: [[AT - 60_000, 70.5]], rows: list };
}

function body(events: BugEvent[], lag: BugEvent[], screenshot: string | null = null) {
  return buildReport({
    text: "less rubber",
    client: { kind: "page", build: "test", release: null, userAgent: "ua", gpu: null },
    context: { at: new Date(AT).toISOString(), screen: "game", room: null, server: null, unplanned: false },
    display: { width: 1, height: 1, dpr: 1, canvasWidth: 1, canvasHeight: 1, fullscreen: false },
    settings: {},
    events,
    screenshot,
    lag
  });
}

test("parseLagRing: the game's JSON text or object; anything else null", () => {
  const text = JSON.stringify({ now: snapshot("now", AT), saved: [snapshot("death", AT - 5000), { at: "x" }] });
  const ring = parseLagRing(text);
  assert.ok(ring);
  assert.equal(ring.now?.why, "now");
  assert.equal(ring.now?.rows.length, 601);
  assert.deepEqual(ring.saved.map((s) => s.why), ["death"]);
  assert.equal(parseLagRing("null"), null);
  assert.equal(parseLagRing("{"), null);
  assert.deepEqual(parseLagRing({ now: null, saved: [] }), { now: null, saved: [] });
  // a row with text in it is no snapshot
  assert.equal(parseLagRing({ now: { ...snapshot("now", AT), rows: [[0, "x"]] }, saved: [] })?.now, null);
});

test("lagEvents: a header, then rows in parts of at most 2 KiB of data, all rows kept in order", () => {
  const s = snapshot("death", AT);
  const events = lagEvents(s);
  const [head, ...parts] = events;
  assert.match(head.m, /^lag lens: saved at a death the client did not expect/);
  assert.equal(head.d?.client, 3);
  assert.equal(head.d?.player, 17);
  assert.equal(head.d?.parts, parts.length);
  assert.ok(parts.length > 5);
  for (const e of events) {
    assert.equal(e.k, "note");
    assert.equal(e.t, AT);
    assert.ok(isLagEvent(e));
    assert.ok(new TextEncoder().encode(JSON.stringify(e.d)).length <= LAG_DATA_MAX);
  }
  const rows = parts.flatMap((e) => e.d?.rows as unknown[]);
  assert.deepEqual(rows, s.rows);
});

test("mergeSaved: each snapshot once, oldest first, the newest two, none sent before", () => {
  const a = snapshot("death", AT - 3000, 1);
  const b = snapshot("key", AT - 2000, 1);
  const c = snapshot("death", AT - 1000, 1);
  assert.deepEqual(mergeSaved([c, a], [a, b]).map((s) => s.at), [AT - 2000, AT - 1000]);
  assert.equal(mergeSaved([a, b, c], []).length, LAG_SAVED_MAX);
  assert.deepEqual(mergeSaved([a, b, c], [], AT - 2000).map((s) => s.at), [AT - 1000]);
});

test("the device's store: read back, a week at most, under its size", () => {
  const store = { saved: [snapshot("death", AT - 1000)], sentUpTo: 5 };
  const back = readStore(storeText(store), AT);
  assert.equal(back.sentUpTo, 5);
  assert.equal(back.saved[0].rows.length, 601);
  assert.equal(readStore(storeText(store), AT + 8 * 24 * 3600 * 1000).saved.length, 0);
  assert.deepEqual(readStore(null), { saved: [], sentUpTo: 0 });
  assert.deepEqual(readStore("{broken"), { saved: [], sentUpTo: 0 });
  // too big: the oldest goes, then rows of the one left
  const big = { saved: [snapshot("death", AT - 2000, 2000), snapshot("key", AT - 1000, 2000)], sentUpTo: 0 };
  const text = storeText(big);
  assert.ok(text.length <= LAG_STORE_MAX);
  const kept = readStore(text, AT).saved;
  assert.deepEqual(kept.map((s) => s.why), ["key"]);
  assert.ok(kept[0].rows.length > 0);
});

test("ringEvents and lagContext: the ring now with rows, after the saved; the context from the ring now", () => {
  const ring = { now: snapshot("now", AT), saved: [] };
  const saved = [snapshot("death", AT - 9000, 10)];
  const events = ringEvents(ring, saved);
  const heads = events.filter((e) => typeof e.d?.why === "string");
  assert.deepEqual(heads.map((e) => e.d?.why), ["death", "now"]);
  assert.equal(ringEvents({ now: { ...snapshot("now", AT), rows: [] }, saved: [] }, []).length, 0);
  assert.deepEqual(lagContext(ring, saved), { gameTime: 130.02, client: 3, player: 17, roundStem: null, rounds: [[AT - 60_000, 70.5]] });
  assert.equal(lagContext(null, []), null);
  // the snapshot kept, not the ring now, is what a sent report marks
  assert.equal(sentUpTo(events), AT - 9000);
});

test("buildReport and fitBody: the lag lens's events stay when the others are cut", () => {
  const lag = ringEvents({ now: snapshot("now", AT), saved: [] }, [snapshot("death", AT - 9000)]);
  const many: BugEvent[] = [];
  for (let i = 0; i < EVENTS_MAX; i++) many.push({ t: AT - 100_000 + i, k: "log", m: "line " + i + " " + "x".repeat(400) });
  const b = body(many, lag);
  assert.equal(b.events.length, EVENTS_MAX);
  assert.equal(b.events.filter(isLagEvent).length, lag.length);
  // over 1 MB: the other events go first
  const fitted = fitBody(b);
  assert.ok(new TextEncoder().encode(JSON.stringify(fitted)).length <= BODY_MAX);
  assert.equal(fitted.events.filter(isLagEvent).length, lag.length);
  assert.ok(fitted.events.length < b.events.length);
});
