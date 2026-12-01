// The replay engine's hold on the client (src/platform/replay.ts): began() only once a round was taken, and close()
// ends a taken round even while the client has not said yet that the replay runs (the desktop client's state comes a
// little after the call).
import { test } from "node:test";
import assert from "node:assert/strict";
import { aaReplayEngine } from "../src/platform/replay.ts";
import type { Aa } from "../src/aa/types.ts";

function fakeClient(o: { takes: boolean; stateAtOnce: boolean }) {
  let replay: object | null = null;
  const calls: string[] = [];
  const aa = {
    getConfig: () => null,
    setConfig: () => true,
    replayLoad: () => {
      calls.push("load");
      if (o.takes && o.stateAtOnce) replay = { loading: false };
      return o.takes;
    },
    replayState: () => replay,
    replayClose: () => {
      calls.push("close");
      replay = null;
    },
    on: () => () => {}
  } as unknown as Aa;
  return { aa, calls };
}

test("a refused round: no began, and close has nothing to end", () => {
  const c = fakeClient({ takes: false, stateAtOnce: true });
  let began = 0;
  let idle = 0;
  const engine = aaReplayEngine(c.aa, { began: () => void began++, idle: () => void idle++ })!;
  assert.equal(engine.load(new ArrayBuffer(4)), false);
  assert.equal(began, 0);
  engine.close();
  assert.deepEqual(c.calls, ["load"]);
  assert.equal(idle, 1);
});

test("a taken round: began once it was taken", () => {
  const c = fakeClient({ takes: true, stateAtOnce: true });
  let began = 0;
  const engine = aaReplayEngine(c.aa, { began: () => void began++ })!;
  assert.equal(engine.load(new ArrayBuffer(4)), true);
  assert.equal(began, 1);
  engine.close();
  assert.deepEqual(c.calls, ["load", "close"]);
});

test("closed before the client's first replay state: the close is still sent, once", () => {
  const c = fakeClient({ takes: true, stateAtOnce: false });
  let idle = 0;
  const engine = aaReplayEngine(c.aa, { began() {}, idle: () => void idle++ })!;
  engine.load(new ArrayBuffer(4));
  engine.close();
  assert.deepEqual(c.calls, ["load", "close"]);
  assert.equal(idle, 0);
  engine.close();
  assert.deepEqual(c.calls, ["load", "close"], "nothing taken since: no second close");
  assert.equal(idle, 1);
});
