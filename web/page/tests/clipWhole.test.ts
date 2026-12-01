// A clip's whole round (src/platform/recentViewer.ts clipViewer): fetched only when asked, kept once it came, and asked
// again after a fetch that failed (WATCH THE REST OF THE ROUND after a network error).
import { test } from "node:test";
import assert from "node:assert/strict";
import { clipViewer } from "../src/platform/recentViewer.ts";
import type { ReplayPack } from "../src/platform/replayPack.ts";

const pack = (name: string, size: number): ReplayPack => ({ rounds: new Map([[name, new ArrayBuffer(size)]]), chat: null, sides: [], names: null, events: null });

test("clip: the whole round is asked again after a failed fetch, then kept", async () => {
  let asks = 0;
  const whole = () => {
    asks++;
    return asks === 1 ? Promise.reject(new Error("network")) : Promise.resolve(pack("whole.rcgr", 16));
  };
  const v = clipViewer(pack("clip.rcgr", 8), "c1", false, false, false, whole);
  const url = "pack/c1-whole/round";
  await assert.rejects(v.source.file(url));
  const bytes = await v.source.file(url);
  assert.equal(bytes.byteLength, 16);
  await v.source.file(url);
  assert.equal(asks, 2);
});
