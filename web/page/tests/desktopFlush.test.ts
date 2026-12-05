// The desktop client's recordFlush (src/aa/host/desktop.ts): aa_api.js calls it only where the module has the export, and it
// goes to the game as an aa_record_flush message (gBrowserApi.cpp gBrowserApiCall), as the browser's wasm export does
import { test } from "node:test";
import assert from "node:assert/strict";

test("recordFlush on the desktop client sends aa_record_flush to the game", async () => {
  const posted: string[] = [];
  const g = globalThis as unknown as Record<string, unknown>;
  const none = () => {};
  g.window = {
    chrome: { webview: { postMessage: (m: string) => posted.push(m), addEventListener: none } },
    addEventListener: none,
    setInterval: () => 0,
    setTimeout: () => 0,
    clearTimeout: none,
    innerWidth: 1280,
    innerHeight: 720,
    __rcDesktop: {}
  };
  g.document = { documentElement: { dataset: {} }, addEventListener: none, querySelectorAll: () => [], visibilityState: "visible" };
  g.MutationObserver = class {
    observe() {}
  };
  const { startDesktop } = await import("../src/aa/host/desktop.ts");
  const module = {} as Record<string, unknown>;
  startDesktop(module as never);

  // aa_api.js: `if (Module._aa_record_flush) fns.recordFlush()`, fns from cwrap
  assert.equal(typeof module._aa_record_flush, "function");
  const cwrap = module.cwrap as (name: string) => () => void;
  assert.equal(cwrap("aa_record_flush"), module._aa_record_flush);
  posted.length = 0;
  cwrap("aa_record_flush")();
  assert.deepEqual(posted.map((m) => JSON.parse(m)), [["aa_record_flush"]]);
});
