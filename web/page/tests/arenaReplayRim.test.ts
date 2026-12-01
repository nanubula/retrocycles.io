// The stadium's low rim from the first round (arenaTest.ts installArenaTest): HIGH_RIM 0 goes to the game before the
// call that starts a session (aa.startLocal for Training, aa.connect for a room, aa.replayLoad for a replay), so the
// first round's rim walls are built low; the rest of the look comes with the state, and the player's values come back
// after it.
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
const store = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};
(globalThis as { localStorage?: unknown }).localStorage = store;
(globalThis as { window?: unknown }).window = { localStorage: store, addEventListener() {}, removeEventListener() {} };

const { installArenaTest } = await import("../src/arenaTest.ts");
const { aaReplayEngine } = await import("../src/platform/replay.ts");
import type { Aa } from "../src/aa/types.ts";

// the game: its values, the calls in order, its state and the state handler the page set. `refuse`: the starts answer
// false. Like the desktop client, a start's state comes later (emit)
function fakeGame(values: Record<string, string>, refuse = false) {
  const live = new Map(Object.entries(values));
  const calls: string[] = [];
  let state = "scene";
  let replay: object | null = null;
  const handlers: Record<string, ((e: unknown) => void)[]> = {};
  const aa = {
    getConfig: (name: string) => (live.has(name) ? { name, value: live.get(name)!, savable: true, writable: true } : null),
    setConfig: (name: string, value: string) => {
      if (!live.has(name)) return false;
      live.set(name, value);
      calls.push(name + "=" + value);
      return true;
    },
    saveConfig: () => void calls.push("save"),
    getState: () => ({ state }),
    on: (name: string, fn: (e: unknown) => void) => {
      (handlers[name] ??= []).push(fn);
      return () => {};
    },
    connect(url: string) {
      calls.push("connect " + url);
      return !refuse;
    },
    startLocal() {
      calls.push("startLocal");
      return !refuse;
    },
    replayLoad: () => {
      calls.push("load");
      if (refuse) return false;
      replay = { loading: true };
      return true;
    },
    replayState: () => replay,
    replayClose: () => {
      replay = null;
    }
  } as unknown as Aa;
  const emit = (s: string) => {
    state = s;
    for (const fn of handlers.state ?? []) fn({ state: s });
  };
  const round = () => {
    for (const fn of handlers.round ?? []) fn({ state: "started" });
  };
  return { aa, live, calls, emit, round };
}

const PLAYER = { STADIUM: "1", STADIUM_INTENSITY: "1", STADIUM_REFLECT: "0.5", HIGH_RIM: "1", UPPER_SKY: "1", LOWER_SKY: "0", EXPLOSION_RAY_LENGTH: "1", SCENE_EXPLOSION_RAYS: "0.3" };

test("Training's first round gets the low rim: HIGH_RIM 0 goes before startLocal", () => {
  saved.clear();
  const g = fakeGame(PLAYER);
  const off = installArenaTest(g.aa);
  g.calls.length = 0;
  assert.equal(g.aa.startLocal(), true);
  assert.deepEqual(g.calls, ["HIGH_RIM=0", "startLocal"]);
  // the skies wait for the state (the home background holds them)
  assert.equal(g.live.get("UPPER_SKY"), "1");
  g.emit("local");
  assert.equal(g.live.get("UPPER_SKY"), "0");
  assert.equal(g.live.get("EXPLOSION_RAY_LENGTH"), "0.3");
  // the later rounds keep it, as before
  g.round();
  assert.equal(g.live.get("HIGH_RIM"), "0");
  // Training ends: the player's values, the rim as the player had it
  g.emit("idle");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  assert.equal(g.live.get("UPPER_SKY"), "1");
  assert.equal(g.live.get("EXPLOSION_RAY_LENGTH"), "1");
  // and again the next time
  g.calls.length = 0;
  g.aa.startLocal();
  assert.deepEqual(g.calls, ["HIGH_RIM=0", "startLocal"]);
  off();
});

test("a room (Quick Play, the server browser, Direct Connect): HIGH_RIM 0 goes before connect", () => {
  saved.clear();
  const g = fakeGame(PLAYER);
  const off = installArenaTest(g.aa);
  g.calls.length = 0;
  assert.equal(g.aa.connect("udp://198.51.100.7:4534"), true);
  assert.deepEqual(g.calls, ["HIGH_RIM=0", "connect udp://198.51.100.7:4534"]);
  g.emit("connecting");
  g.emit("playing");
  assert.equal(g.live.get("UPPER_SKY"), "0");
  g.emit("disconnected");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  off();
});

test("a replay's first round gets the low rim: HIGH_RIM 0 goes before the file, once", () => {
  saved.clear();
  const g = fakeGame(PLAYER);
  const off = installArenaTest(g.aa);
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  g.calls.length = 0;
  engine.load(new ArrayBuffer(4));
  assert.deepEqual(g.calls, ["HIGH_RIM=0", "load"]);
  g.emit("replay");
  assert.equal(g.live.get("UPPER_SKY"), "0");
  // the next round of the replay: the session runs, nothing more before it
  g.calls.length = 0;
  engine.load(new ArrayBuffer(4));
  assert.deepEqual(g.calls, ["load"]);
  g.emit("scene");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  assert.equal(g.live.get("UPPER_SKY"), "1");
  off();
});

test("a refused start puts the rim back at once", () => {
  for (const start of [(aa: Aa) => aa.startLocal(), (aa: Aa) => aa.connect("udp://198.51.100.7:4534"), (aa: Aa) => aa.replayLoad!(new ArrayBuffer(4))]) {
    saved.clear();
    const g = fakeGame(PLAYER, true);
    const off = installArenaTest(g.aa);
    assert.equal(start(g.aa), false);
    assert.equal(g.live.get("HIGH_RIM"), "1");
    off();
  }
});

test("the classic arena keeps the player's rim", () => {
  saved.clear();
  saved.set("rc.arena", "classic");
  const g = fakeGame(PLAYER);
  const off = installArenaTest(g.aa);
  g.calls.length = 0;
  g.aa.startLocal();
  assert.deepEqual(g.calls, ["startLocal"]);
  off();
  saved.clear();
});

test("in a game nothing changes", () => {
  saved.clear();
  const g = fakeGame(PLAYER);
  const off = installArenaTest(g.aa);
  g.emit("playing");
  assert.equal(g.live.get("HIGH_RIM"), "0");
  g.calls.length = 0;
  g.aa.connect("udp://198.51.100.7:4534");
  assert.deepEqual(g.calls, ["connect udp://198.51.100.7:4534"]);
  g.emit("idle");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  off();
});

test("uninstalled: the client's own calls again", () => {
  saved.clear();
  const g = fakeGame(PLAYER);
  const startLocal = g.aa.startLocal;
  const off = installArenaTest(g.aa);
  assert.notEqual(g.aa.startLocal, startLocal);
  off();
  assert.equal(g.aa.startLocal, startLocal);
});
