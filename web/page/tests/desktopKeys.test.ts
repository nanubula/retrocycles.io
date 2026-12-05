// The desktop client's key names (src/aa/host/desktop.ts): the boot's keys, then _keys when the player switches the
// keyboard layout (gBrowserDesktop.cpp KeysFrame). The page's keysymFromCode and codeFromKeysym answer from them.
import { test } from "node:test";
import assert from "node:assert/strict";

test("_keys replaces the boot's key names; two names with one number keep the first", async () => {
  const listeners = new Map<string, (e: { data: string }) => void>();
  const g = globalThis as unknown as Record<string, unknown>;
  const none = () => {};
  g.window = {
    chrome: {
      webview: {
        postMessage: none,
        addEventListener: (type: string, f: (e: { data: string }) => void) => listeners.set(type, f)
      }
    },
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
  const cwrap = module.cwrap as (name: string) => (arg: unknown) => unknown;
  const symOf = (code: string) => cwrap("aa_keysym_from_code")(code);
  const codeOf = (sym: number) => cwrap("aa_code_from_keysym")(sym);
  const message = listeners.get("message")!;
  const post = (type: string, json: unknown) => message({ data: type + "\n" + JSON.stringify(json) });

  // a US layout at the boot
  const boot = { state: {}, config: [], bindings: [], actions: [], votes: [] };
  post("_boot", { ...boot, keys: [["KeyY", 121], ["KeyZ", 122], ["Quote", 39], ["F8", 289]] });
  assert.equal(symOf("KeyY"), 121);
  assert.equal(symOf("KeyZ"), 122);
  assert.equal(codeOf(39), "Quote");

  // German QWERTZ: Y and Z change places, the key right of Ä is #
  post("_keys", [["KeyY", 122], ["KeyZ", 121], ["Quote", 228], ["Backslash", 35], ["IntlBackslash", 35], ["F8", 289]]);
  assert.equal(symOf("KeyY"), 122);
  assert.equal(symOf("KeyZ"), 121);
  assert.equal(codeOf(122), "KeyY");
  assert.equal(codeOf(121), "KeyZ");
  assert.equal(symOf("Quote"), 228);
  // nothing of the old layout stays: ' is no key now
  assert.equal(codeOf(39), "");
  assert.equal(codeOf(35), "Backslash");
  assert.equal(symOf("IntlBackslash"), 35);
  assert.equal(symOf("F8"), 289);
});
