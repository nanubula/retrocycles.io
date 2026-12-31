// The replay's own values (the HUD off, TEXT_OUT off, the look, a clip video's render settings) are the replay's for a
// while: the game saves the player's values meanwhile (holdConfig), so a save or a quit during a replay or the home
// background never writes SHOW_HUD 0 into user.cfg (src/platform/replay.ts, src/tools/tConfiguration.cpp Hold).
import { test } from "node:test";
import assert from "node:assert/strict";
import { aaReplayEngine } from "../src/platform/replay.ts";
import type { Aa } from "../src/aa/types.ts";

// the game's values and its holds, as tConfItemBase::Hold keeps them: `saved()` is what user.cfg would get now
function fakeGame(values: Record<string, string>, holds = true) {
  const live = new Map(Object.entries(values));
  const held = new Map<string, string>();
  let replay: object | null = null;
  const aa = {
    getConfig: (name: string) => (live.has(name) ? { name, value: live.get(name)!, savable: true, writable: true } : null),
    setConfig: (name: string, value: string) => {
      if (!live.has(name)) return false;
      live.set(name, value);
      return true;
    },
    replayLoad: () => {
      replay = { loading: false };
      return true;
    },
    replayState: () => replay,
    replayClose: () => {
      replay = null;
    },
    on: () => () => {}
  } as unknown as Aa & Record<string, unknown>;
  if (holds) {
    aa.holdConfig = (name: string) => {
      if (!live.has(name)) return false;
      if (!held.has(name)) held.set(name, live.get(name)!);
      return true;
    };
    aa.releaseConfig = (name: string) => {
      held.delete(name);
    };
  }
  const saved = () => Object.fromEntries([...live].map(([n, v]) => [n, held.get(n) ?? v]));
  return { aa, live, held, saved };
}

const PLAYER = { SHOW_HUD: "1", TEXT_OUT: "1", SPARKS: "1", EXPLOSION_STYLE: "0", SOUND_SOURCES: "8", REPLAY_NAME_PX: "0", BROWSER_QUALITY: "2", BROWSER_RENDER_SCALE: "0.5", UNCAPPED_FPS: "1" };

test("during a replay the game shows its look, user.cfg keeps the player's values", () => {
  const g = fakeGame(PLAYER);
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  engine.load(new ArrayBuffer(4));
  engine.look({ namePx: 22 });
  engine.hud(false);
  engine.render?.(true);
  assert.equal(g.live.get("SHOW_HUD"), "0");
  assert.equal(g.live.get("TEXT_OUT"), "0");
  assert.equal(g.live.get("SPARKS"), "0");
  assert.equal(g.live.get("BROWSER_QUALITY"), "3");
  // a quit now (the window's close button, QUIT GAME): user.cfg as the player had it
  assert.deepEqual(g.saved(), PLAYER);
});

test("close puts every value back and ends the holds", () => {
  const g = fakeGame(PLAYER);
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  engine.load(new ArrayBuffer(4));
  engine.look({ namePx: 22 });
  engine.hud(false);
  engine.hud(true);
  engine.hud(false);
  engine.render?.(true);
  engine.render?.(false);
  engine.render?.(true);
  engine.close();
  assert.deepEqual(Object.fromEntries(g.live), PLAYER);
  assert.equal(g.held.size, 0);
});

test("a hud() after close() (a late state) still leaves user.cfg the player's", () => {
  const g = fakeGame(PLAYER);
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  engine.load(new ArrayBuffer(4));
  engine.hud(false);
  engine.close();
  engine.load(new ArrayBuffer(4)); // the next replay, or the state the client sent before it closed
  engine.hud(false);
  assert.equal(g.live.get("SHOW_HUD"), "0");
  assert.equal(g.saved().SHOW_HUD, "1");
});

test("an older bundle without holdConfig: the replay still runs and puts values back", () => {
  const g = fakeGame(PLAYER, false);
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  engine.load(new ArrayBuffer(4));
  engine.look({ namePx: -1 });
  engine.hud(false);
  assert.equal(g.live.get("SHOW_HUD"), "0");
  engine.close();
  assert.deepEqual(Object.fromEntries(g.live), PLAYER);
});

test("Use my own camera: the player's Camera settings go to the game as REPLAY_CAMERA_VIEW, and back to none at close", () => {
  // a player's own camera (not the stock one: the replay's stock camera has the stock custom values)
  const own = { START_CAM_1: "1", START_FOV_1: "100", CAMERA_CUSTOM_BACK: "10", CAMERA_CUSTOM_RISE: "23", CAMERA_CUSTOM_BACK_FROMSPEED: "0.5", CAMERA_CUSTOM_RISE_FROMSPEED: "0.4", CAMERA_CUSTOM_PITCH: "-1", CAMERA_CUSTOM_TURN_SPEED: "13", CAMERA_CUSTOM_TURN_SPEED_180: "4", CAMERA_CUSTOM_ZOOM: "0", CAMERA_GLANCE_BACK: "27.5", CAMERA_GLANCE_RISE: "60", CAMERA_GLANCE_BACK_FROMSPEED: "0.5", CAMERA_GLANCE_RISE_FROMSPEED: "0.4", CAMERA_GLANCE_PITCH: "-1.2", CAMERA_IN_TURN_SPEED: "40" };
  const g = fakeGame({ ...PLAYER, ...own, REPLAY_CAMERA_VIEW: "" });
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  const view = engine.ownView!();
  assert.equal(view.mode, "custom");
  engine.cameraView!(view);
  engine.load(new ArrayBuffer(4));
  assert.equal(
    g.live.get("REPLAY_CAMERA_VIEW"),
    "fov=100;back=10;rise=23;back_speed=0.5;rise_speed=0.4;pitch=-1;turn=13;turn_180=4;zoom=0;glance_back=27.5;glance_rise=60;glance_back_speed=0.5;glance_rise_speed=0.4;glance_pitch=-1.2;in_turn=40"
  );
  // the view is the replay's: user.cfg never keeps it
  assert.equal(g.saved().REPLAY_CAMERA_VIEW, "");
  // off again: the stock camera
  engine.cameraView!(null);
  assert.equal(g.live.get("REPLAY_CAMERA_VIEW"), "");
  engine.cameraView!(view);
  engine.close();
  assert.equal(g.live.get("REPLAY_CAMERA_VIEW"), "");
  assert.equal(g.held.size, 0);
});

test("the HUD switch shows the HUD also for a player whose games show none, and their own value comes back", () => {
  const g = fakeGame({ ...PLAYER, SHOW_HUD: "0" });
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  engine.load(new ArrayBuffer(4));
  engine.hud(true);
  assert.equal(g.live.get("SHOW_HUD"), "1");
  assert.equal(g.saved().SHOW_HUD, "0");
  engine.close();
  assert.equal(g.live.get("SHOW_HUD"), "0");
});

test("the followed player's name: hidden when asked, there by default, back at close", () => {
  const g = fakeGame({ ...PLAYER, REPLAY_NAME_FOLLOWED: "1" });
  const engine = aaReplayEngine(g.aa, { began() {} })!;
  engine.load(new ArrayBuffer(4));
  engine.look({ namePx: 22, followed: false });
  assert.equal(g.live.get("REPLAY_NAME_FOLLOWED"), "0");
  engine.look({ namePx: 22 });
  assert.equal(g.live.get("REPLAY_NAME_FOLLOWED"), "1");
  engine.look({ namePx: 22, followed: false });
  engine.close();
  assert.equal(g.live.get("REPLAY_NAME_FOLLOWED"), "1");
});

test("the page draws the meters only where the client gives them (a bundle with getCycle)", () => {
  const g = fakeGame(PLAYER);
  assert.equal(aaReplayEngine(g.aa, { began() {} })!.meters, undefined);
  (g.aa as unknown as Record<string, unknown>).getCycle = () => null;
  assert.equal(aaReplayEngine(g.aa, { began() {} })!.meters, g.aa);
});
