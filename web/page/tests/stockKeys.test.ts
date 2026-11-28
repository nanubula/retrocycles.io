// The once-only key changes of keys.ts (F8 is the clip key, no mouse-motion camera) and a key map the desktop client
// imported before the page's first load: the imported binds stay.
import { test } from "node:test";
import assert from "node:assert/strict";

// the page modules read the location and the storage as they load
const store = new Map<string, string>();
const g = globalThis as unknown as Record<string, unknown>;
g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
g.localStorage = {
  getItem: (k: string) => store.get(k) ?? null,
  setItem: (k: string, v: string) => void store.set(k, v),
  removeItem: (k: string) => void store.delete(k)
};
g.window = { location: g.location, localStorage: g.localStorage, addEventListener: () => {}, removeEventListener: () => {} };
const { dropMouseCamera, dropStockF8 } = await import("../src/keys.ts");

function fakeAa(imported: boolean) {
  let binds = [
    { keysym: 289, keyName: "F8", action: "INSTANT_CHAT_8", player: 1, code: "F8" },
    { keysym: 324, keyName: "", action: "MOVE_RIGHT", player: 1, code: "" }
  ];
  const aa = {
    getBindings: () => binds,
    unbind: (k: number) => {
      binds = binds.filter((b) => b.keysym !== k);
      return true;
    },
    saveConfig() {},
    getConfig: (name: string) => (name === "IMPORT_KEEP_ON_SYNC" ? { name, value: imported ? "1" : "0", savable: true, writable: true } : null)
  };
  return { aa: aa as never, binds: () => binds };
}

test("a stock F8 and the mouse camera go once, on a map that was not imported", () => {
  store.clear();
  const r = fakeAa(false);
  assert.equal(dropStockF8(r.aa), true);
  assert.equal(dropMouseCamera(r.aa), true);
  assert.deepEqual(r.binds(), []);
});

test("an imported map keeps F8 and the mouse, and the changes do not run later", () => {
  store.clear();
  const r = fakeAa(true);
  assert.equal(dropStockF8(r.aa), false);
  assert.equal(dropMouseCamera(r.aa), false);
  assert.equal(r.binds().length, 2);
  const later = fakeAa(false); // after the sync: the flag is 0 again
  assert.equal(dropStockF8(later.aa), false);
  assert.equal(dropMouseCamera(later.aa), false);
  assert.equal(later.binds().length, 2);
});
