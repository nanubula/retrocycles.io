// The game's HUD over a replay (Settings, REPLAYS "show the HUD"; history/replay/prefs.ts): off for a new visitor,
// kept in the viewer's own settings (rc.replayView, its HUD layer) so it lasts after a restart, the viewer told of a change.
import { test } from "node:test";
import assert from "node:assert/strict";

const saved = new Map<string, string>();
(globalThis as { window?: unknown }).window = {
  localStorage: {
    getItem: (k: string) => saved.get(k) ?? null,
    setItem: (k: string, v: string) => void saved.set(k, v),
    removeItem: (k: string) => void saved.delete(k)
  }
};

const { loadPrefs, onPrefs, replayHud, savePrefs, setReplayHud } = await import("../src/components/tournaments/history/replay/prefs.ts");

test("a new visitor has no HUD in replays", () => {
  assert.equal(replayHud(), false);
  assert.equal(loadPrefs().layers.hud, false);
});

test("the setting is stored with the viewer's settings and read back", () => {
  setReplayHud(true);
  assert.equal(JSON.parse(saved.get("rc.replayView")!).layers.hud, true);
  assert.equal(replayHud(), true);
  assert.equal(loadPrefs().layers.hud, true);
  setReplayHud(false);
  assert.equal(replayHud(), false);
});

test("the setting keeps the viewer's other choices", () => {
  const p = loadPrefs();
  savePrefs({ ...p, cam: "orbit", camSet: true, layers: { ...p.layers, chat: false } });
  setReplayHud(true);
  const now = loadPrefs();
  assert.equal(now.cam, "orbit");
  assert.equal(now.layers.chat, false);
  assert.equal(now.layers.hud, true);
  setReplayHud(false);
});

test("a change tells the listeners; the same value again tells nobody", () => {
  let told = 0;
  const off = onPrefs(() => told++);
  setReplayHud(true);
  setReplayHud(true);
  assert.equal(told, 1);
  off();
  setReplayHud(false);
  assert.equal(told, 1);
});

test("hiding the followed player's name: off for a new visitor and for settings kept before it, stored when chosen", () => {
  assert.equal(loadPrefs().hideFollowed, false);
  savePrefs({ ...loadPrefs(), hideFollowed: true });
  assert.equal(loadPrefs().hideFollowed, true);
  saved.set("rc.replayView", JSON.stringify({ names: "merged" }));
  assert.equal(loadPrefs().hideFollowed, false);
});
