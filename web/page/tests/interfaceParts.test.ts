import test from "node:test";
import assert from "node:assert/strict";
import { partIsPage } from "../src/aa/host/interface.ts";
import type { Aa } from "../src/aa/types.ts";

// a desktop client's settings, as aa.getConfig gives them
function client(values: Record<string, string>): Aa {
  return { getConfig: (name: string) => (name in values ? { value: values[name] } : null) } as unknown as Aa;
}

test("the browser: every part is the page's", () => {
  assert.equal(partIsPage(client({ INTERFACE_CHAT: "0" }), "chat"), true);
});

test("the desktop client: the chat is the page's only with 1; 2 is drawn by the game", () => {
  const g = globalThis as unknown as { window?: unknown };
  g.window = { __rcDesktop: {} };
  try {
    assert.equal(partIsPage(client({ INTERFACE_CHAT: "1" }), "chat"), true);
    assert.equal(partIsPage(client({ INTERFACE_CHAT: "0" }), "chat"), false);
    assert.equal(partIsPage(client({ INTERFACE_CHAT: "2" }), "chat"), false);
  } finally {
    delete g.window;
  }
});

test("the desktop client: the scores are the page's only with 1; 2 is drawn by the game", () => {
  const g = globalThis as unknown as { window?: unknown };
  g.window = { __rcDesktop: {} };
  try {
    assert.equal(partIsPage(client({ INTERFACE_SCORES: "1" }), "scores"), true);
    assert.equal(partIsPage(client({ INTERFACE_SCORES: "0" }), "scores"), false);
    assert.equal(partIsPage(client({ INTERFACE_SCORES: "2" }), "scores"), false);
    // the other parts as before: anything but 0 is the page's
    assert.equal(partIsPage(client({ INTERFACE_HUD: "2" }), "hud"), true);
    assert.equal(partIsPage(client({ INTERFACE_MENU: "0" }), "menu"), false);
  } finally {
    delete g.window;
  }
});
