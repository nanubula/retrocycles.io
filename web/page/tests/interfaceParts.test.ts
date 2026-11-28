import test from "node:test";
import assert from "node:assert/strict";
import { latin1, partIsPage } from "../src/aa/host/interface.ts";
import { INTERFACE_CHAT_OPTIONS, INTERFACE_SCORES_OPTIONS } from "../src/settings/schema.ts";
import type { Aa } from "../src/aa/types.ts";

// a desktop client's settings, as aa.getConfig gives them
function client(values: Record<string, string>): Aa {
  return { getConfig: (name: string) => (name in values ? { value: values[name] } : null) } as unknown as Aa;
}

test("the browser: every part is the page's", () => {
  assert.equal(partIsPage(client({ INTERFACE_CHAT: "0" }), "chat"), true);
});

test("the desktop client: the chat is never the page's, whatever an old setting says", () => {
  const g = globalThis as unknown as { window?: unknown };
  g.window = { __rcDesktop: {} };
  try {
    assert.equal(partIsPage(client({ INTERFACE_CHAT: "1" }), "chat"), false);
    assert.equal(partIsPage(client({ INTERFACE_CHAT: "0" }), "chat"), false);
    assert.equal(partIsPage(client({ INTERFACE_CHAT: "2" }), "chat"), false);
  } finally {
    delete g.window;
  }
});

test("the desktop client: the scores are never the page's; the Interface rows offer only modern and classic", () => {
  const g = globalThis as unknown as { window?: unknown };
  g.window = { __rcDesktop: {} };
  try {
    assert.equal(partIsPage(client({ INTERFACE_SCORES: "1" }), "scores"), false);
    assert.equal(partIsPage(client({ INTERFACE_SCORES: "0" }), "scores"), false);
    assert.equal(partIsPage(client({ INTERFACE_SCORES: "2" }), "scores"), false);
    assert.deepEqual(INTERFACE_CHAT_OPTIONS.map((o) => o.value), ["2", "0"]);
    assert.deepEqual(INTERFACE_SCORES_OPTIONS.map((o) => o.value), ["2", "0"]);
    // the other parts as before: anything but 0 is the page's
    assert.equal(partIsPage(client({ INTERFACE_HUD: "2" }), "hud"), true);
    assert.equal(partIsPage(client({ INTERFACE_MENU: "0" }), "menu"), false);
  } finally {
    delete g.window;
  }
});

test("the game-drawn menu's words keep the Polish letters its font has; others go as their plain letter", () => {
  assert.equal(latin1("OPUŚĆ GRĘ"), "OPUŚĆ GRĘ");
  assert.equal(latin1("Żółć"), "Żółć");
  assert.equal(latin1("Őr Ŝ"), "Or S");
  assert.equal(latin1("日本"), "??");
});
