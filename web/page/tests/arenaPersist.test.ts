// The arena's choices and the player's own values across restarts (arenaTest.ts, settings/classicLook.ts): the stadium
// look a session puts on is not saved as the player's when the page goes away in the session (a quit in a game), the
// desktop client's COMPETITIVE tier keeps its classic arena as the choice, and CLASSIC does not put back at every start
// a value the game saves (the high rim).
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
const store = {
  getItem: (k: string) => saved.get(k) ?? null,
  setItem: (k: string, v: string) => void saved.set(k, v),
  removeItem: (k: string) => void saved.delete(k)
};
let pagehide: (() => void)[] = [];
(globalThis as { localStorage?: unknown }).localStorage = store;
(globalThis as { window?: unknown }).window = {
  localStorage: store,
  addEventListener: (name: string, fn: () => void) => void (name === "pagehide" && pagehide.push(fn)),
  removeEventListener: (name: string, fn: () => void) => void (pagehide = pagehide.filter((f) => f !== fn))
};

const { installArenaTest, installCompetitiveArena, noteArena } = await import("../src/arenaTest.ts");
const { applyClassicLook } = await import("../src/settings/classicLook.ts");
import type { Aa } from "../src/aa/types.ts";

// the game: its values (the savable ones as the game says), the calls in order, its state
function fakeGame(values: Record<string, string>, state = "scene", unsaved: string[] = []) {
  const live = new Map(Object.entries(values));
  const calls: string[] = [];
  const handlers: Record<string, ((e: unknown) => void)[]> = {};
  let now = state;
  const aa = {
    getConfig: (name: string) =>
      live.has(name) ? { name, value: live.get(name)!, savable: !unsaved.includes(name), writable: true } : null,
    setConfig: (name: string, value: string) => {
      if (!live.has(name)) return false;
      live.set(name, value);
      calls.push(name + "=" + value);
      return true;
    },
    saveConfig: () => void calls.push("save"),
    getState: () => ({ state: now, sceneState: now === "scene" ? 2 : 0 }),
    sceneStop: () => void calls.push("sceneStop"),
    scene: (k: number) => {
      calls.push("scene " + k);
      return true;
    },
    on: (name: string, fn: (e: unknown) => void) => {
      (handlers[name] ??= []).push(fn);
      return () => {
        handlers[name] = handlers[name].filter((f) => f !== fn);
      };
    },
    startLocal() {
      calls.push("startLocal");
      return true;
    }
  } as unknown as Aa;
  const emit = (s: string) => {
    now = s;
    for (const fn of handlers.state ?? []) fn({ state: s });
  };
  return { aa, live, calls, emit };
}

const PLAYER = { STADIUM: "0", STADIUM_INTENSITY: "1", STADIUM_REFLECT: "0.5", HIGH_RIM: "1", UPPER_SKY: "1", LOWER_SKY: "0", EXPLOSION_RAY_LENGTH: "1", SCENE_EXPLOSION_RAYS: "0.3" };

function fresh() {
  saved.clear();
  pagehide = [];
}

test("the COMPETITIVE tier keeps its classic arena: the next start in another tier has no stadium", () => {
  fresh();
  const first = fakeGame({ ...PLAYER, STADIUM: "0" });
  installCompetitiveArena(first.aa);
  assert.equal(first.live.get("STADIUM"), "0");
  assert.equal(saved.get("rc.arena"), "classic");
  // the player left the tier; the restart installs the stadium game, whose default arena is the stadium
  const next = fakeGame({ ...PLAYER, STADIUM: "0" });
  const off = installArenaTest(next.aa);
  assert.equal(next.live.get("STADIUM"), "0");
  off();
});

test("an arena chosen in the COMPETITIVE tier is kept", () => {
  fresh();
  const g = fakeGame(PLAYER);
  installCompetitiveArena(g.aa);
  noteArena("STADIUM", "1");
  noteArena("STADIUM_INTENSITY", "0");
  assert.equal(saved.get("rc.arena"), "stadium");
  assert.equal(saved.get("rc.arenaLights"), "off");
  const next = fakeGame(PLAYER);
  installCompetitiveArena(next.aa);
  assert.equal(next.live.get("STADIUM"), "1");
  assert.equal(next.live.get("STADIUM_INTENSITY"), "0");
});

test("a quit in a stadium game: the next load puts the player's values back and saves them", () => {
  fresh();
  saved.set("rc.arena", "stadium");
  const g = fakeGame({ ...PLAYER, STADIUM: "1" });
  installArenaTest(g.aa);
  g.aa.startLocal();
  g.emit("local");
  assert.equal(g.live.get("HIGH_RIM"), "0");
  assert.equal(g.live.get("UPPER_SKY"), "0");
  // the page goes away in the game: its pagehide puts the values back too late (the game saved before), and keeps them
  for (const fn of pagehide) fn();
  assert.ok(saved.get("rc.arenaOwn"));
  // the next start: the game loaded the look as the player's values
  pagehide = [];
  const next = fakeGame({ ...PLAYER, STADIUM: "1", HIGH_RIM: "0", UPPER_SKY: "0", EXPLOSION_RAY_LENGTH: "0.3" });
  installArenaTest(next.aa);
  assert.equal(next.live.get("HIGH_RIM"), "1");
  assert.equal(next.live.get("UPPER_SKY"), "1");
  assert.equal(next.live.get("EXPLOSION_RAY_LENGTH"), "1");
  // the home scene keeps its own sky: the sky is set with the scene stopped, then saved
  const stop = next.calls.indexOf("sceneStop");
  assert.ok(stop >= 0 && next.calls.indexOf("UPPER_SKY=1") > stop && next.calls.indexOf("scene 2") > next.calls.indexOf("UPPER_SKY=1"));
  assert.ok(next.calls.includes("save"));
  assert.equal(saved.get("rc.arenaOwn"), undefined);
});

test("a page that comes back during the game puts the player's values back at its end", () => {
  fresh();
  saved.set("rc.arena", "stadium");
  saved.set("rc.arenaOwn", JSON.stringify({ HIGH_RIM: "1", UPPER_SKY: "1", LOWER_SKY: "0", EXPLOSION_RAY_LENGTH: "1" }));
  const g = fakeGame({ ...PLAYER, STADIUM: "1", HIGH_RIM: "0", UPPER_SKY: "0", EXPLOSION_RAY_LENGTH: "0.3" }, "local");
  installArenaTest(g.aa);
  assert.equal(g.live.get("HIGH_RIM"), "0"); // the game goes on in the stadium's look
  g.emit("local");
  assert.equal(g.live.get("HIGH_RIM"), "0");
  g.emit("disconnected");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  assert.equal(g.live.get("UPPER_SKY"), "1");
  assert.equal(saved.get("rc.arenaOwn"), undefined);
});

test("a session that ends as usual leaves nothing kept", () => {
  fresh();
  saved.set("rc.arena", "stadium");
  const g = fakeGame({ ...PLAYER, STADIUM: "1" });
  installArenaTest(g.aa);
  g.aa.startLocal();
  g.emit("local");
  g.emit("disconnected");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  assert.equal(saved.get("rc.arenaOwn"), undefined);
});

test("the player's own change of the rim during a stadium game stays after it", () => {
  fresh();
  saved.set("rc.arena", "stadium");
  const g = fakeGame({ ...PLAYER, STADIUM: "1" });
  installArenaTest(g.aa);
  g.aa.startLocal();
  g.emit("local");
  g.aa.setConfig("HIGH_RIM", "1"); // the Settings store: the value, then the note
  noteArena("HIGH_RIM", "1");
  g.aa.setConfig("UPPER_SKY", "0");
  noteArena("UPPER_SKY", "0");
  g.emit("disconnected");
  assert.equal(g.live.get("HIGH_RIM"), "1");
  assert.equal(g.live.get("UPPER_SKY"), "0");
});

const CLASSIC = {
  BROWSER_QUALITY: "-1", BROWSER_BLOOM: "0", BROWSER_WALL_GLOW: "0", CYCLE_LIGHTING: "0", WALL_STYLE: "0", WALL_EMIT: "0",
  WALL_CONTACT_GLOW: "0", TRAIL_GLASS: "0", HIGH_RIM: "1", STADIUM: "0"
};

test("CLASSIC at a start: the values the game saves stay the player's (the high rim they turned off)", () => {
  fresh();
  saved.set("rc.look", "classic");
  saved.set("rc.arena", "classic");
  const g = fakeGame({ ...CLASSIC, HIGH_RIM: "0", CYCLE_LIGHTING: "1", STADIUM: "0" }, "scene", ["CYCLE_LIGHTING", "STADIUM"]);
  applyClassicLook(g.aa);
  assert.equal(g.live.get("HIGH_RIM"), "0");
  // an older game that does not save CYCLE_LIGHTING: CLASSIC's again
  assert.equal(g.live.get("CYCLE_LIGHTING"), "0");
});

test("CLASSIC at a start: the arena is the player's choice; with none, CLASSIC's classic arena is kept as one", () => {
  fresh();
  saved.set("rc.look", "classic");
  saved.set("rc.arena", "stadium");
  const chosen = fakeGame({ ...CLASSIC, STADIUM: "1" }, "scene", ["STADIUM"]);
  applyClassicLook(chosen.aa);
  assert.equal(chosen.live.get("STADIUM"), "1");

  saved.delete("rc.arena");
  const none = fakeGame({ ...CLASSIC, STADIUM: "1" }, "scene", ["STADIUM"]);
  applyClassicLook(none.aa);
  assert.equal(none.live.get("STADIUM"), "0");
  assert.equal(saved.get("rc.arena"), "classic");
});

test("the arena lights' level is kept, with the floor's reflection of them; the older on and off still read", () => {
  fresh();
  const g = fakeGame(PLAYER);
  installCompetitiveArena(g.aa);
  noteArena("STADIUM_INTENSITY", "0.6");
  assert.equal(saved.get("rc.arenaLights"), "0.6");
  const next = fakeGame(PLAYER);
  installCompetitiveArena(next.aa);
  assert.equal(next.live.get("STADIUM_INTENSITY"), "0.6");
  assert.equal(next.live.get("STADIUM_REFLECT"), "0.3");

  noteArena("STADIUM_INTENSITY", "1");
  assert.equal(saved.get("rc.arenaLights"), "on");
  saved.set("rc.arenaLights", "off");
  const off = fakeGame(PLAYER);
  installCompetitiveArena(off.aa);
  assert.equal(off.live.get("STADIUM_INTENSITY"), "0");
  assert.equal(off.live.get("STADIUM_REFLECT"), "0");
  saved.delete("rc.arenaLights");
  const none = fakeGame(PLAYER);
  installCompetitiveArena(none.aa);
  assert.equal(none.live.get("STADIUM_INTENSITY"), "1");
  assert.equal(none.live.get("STADIUM_REFLECT"), "0.5");
});
