// The event's change stream kept open (src/platform/tourStream.ts): a closed EventSource is opened
// again after a wait that doubles, set back once it is open; a dropped one is left to the browser.
import { test } from "node:test";
import assert from "node:assert/strict";
import { STREAM_CLOSED, backoffMs, keepOpen, type StreamLike } from "../src/platform/tourStream.ts";

class FakeStream implements StreamLike {
  readyState = 0;
  closed = false;
  private fns = new Map<string, ((e: { data?: unknown }) => void)[]>();
  addEventListener(type: string, fn: (e: { data?: unknown }) => void) {
    this.fns.set(type, [...(this.fns.get(type) ?? []), fn]);
  }
  fire(type: string, data?: unknown) {
    for (const fn of this.fns.get(type) ?? []) fn({ data });
  }
  close() {
    this.closed = true;
    this.readyState = STREAM_CLOSED;
  }
}

function rig() {
  const opened: FakeStream[] = [];
  const timers = new Map<number, { fn: () => void; ms: number }>();
  let next = 1;
  const calls = { changed: 0, match: [] as string[] };
  const stop = keepOpen(
    () => {
      const s = new FakeStream();
      opened.push(s);
      return s;
    },
    { changed: () => calls.changed++, match: (d) => calls.match.push(d) },
    {
      setTimer: (fn, ms) => {
        timers.set(next, { fn, ms });
        return next++;
      },
      clearTimer: (id) => void timers.delete(id)
    },
    () => 0.5
  );
  const fireTimer = () => {
    const [id, t] = [...timers.entries()][0];
    timers.delete(id);
    t.fn();
    return t.ms;
  };
  return { opened, timers, calls, stop, fireTimer };
}

test("backoffMs doubles from 1 s to 30 s, with jitter of 20 %", () => {
  const mid = () => 0.5;
  assert.deepEqual([0, 1, 2, 3, 4, 5, 6, 12].map((a) => backoffMs(a, mid)), [1000, 2000, 4000, 8000, 16000, 30000, 30000, 30000]);
  assert.equal(backoffMs(0, () => 0), 800);
  assert.equal(backoffMs(0, () => 1), 1200);
});

test("events reach the handlers; each open says changed", () => {
  const r = rig();
  const s = r.opened[0];
  s.fire("open");
  s.fire("changed");
  s.fire("match", '{"id":"m1"}');
  assert.equal(r.calls.changed, 2);
  assert.deepEqual(r.calls.match, ['{"id":"m1"}']);
});

test("an error while the browser reconnects (CONNECTING) opens nothing new", () => {
  const r = rig();
  r.opened[0].readyState = 0;
  r.opened[0].fire("error");
  assert.equal(r.timers.size, 0);
  assert.equal(r.opened.length, 1);
});

test("a closed stream opens again after 1 s, 2 s, 4 s; an open sets the wait back", () => {
  const r = rig();
  const closeNow = (s: FakeStream) => {
    s.readyState = STREAM_CLOSED;
    s.fire("error");
  };
  closeNow(r.opened[0]);
  assert.equal(r.fireTimer(), 1000);
  assert.equal(r.opened.length, 2);
  closeNow(r.opened[1]);
  assert.equal(r.fireTimer(), 2000);
  closeNow(r.opened[2]);
  assert.equal(r.fireTimer(), 4000);
  r.opened[3].fire("open");
  closeNow(r.opened[3]);
  assert.equal(r.fireTimer(), 1000, "back to 1 s after an open");
  assert.equal(r.opened[0].closed, true);
});

test("stop closes the stream and the wait; nothing opens after", () => {
  const r = rig();
  r.opened[0].readyState = STREAM_CLOSED;
  r.opened[0].fire("error");
  r.stop();
  assert.equal(r.timers.size, 0);
  assert.equal(r.opened.length, 1);
});

test("an open that throws is tried again", () => {
  let n = 0;
  const timers: (() => void)[] = [];
  const stop = keepOpen(
    () => {
      n++;
      if (n === 1) throw new Error("no EventSource");
      return new FakeStream();
    },
    { changed: () => {}, match: () => {} },
    { setTimer: (fn) => timers.push(fn), clearTimer: () => {} }
  );
  assert.equal(timers.length, 1);
  timers[0]();
  assert.equal(n, 2);
  stop();
});
