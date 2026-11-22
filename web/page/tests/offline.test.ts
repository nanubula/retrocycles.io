import { test } from "node:test";
import assert from "node:assert/strict";

// The desktop client's offline state (src/offline.ts, src/aa/host/interface.ts): the host's _net message, what works offline, the
// return to online, the platform's next try. A stand-in for the desktop webview's bridge is in place before the modules load, as
// the real one is (src/tron/gPageHostWin32.cpp sets window.__rcDesktop before the first script).
type Listener = (e: { data: unknown }) => void;
const sent: unknown[][] = [];
const listeners: Listener[] = [];
const g = globalThis as unknown as Record<string, unknown>;
g.window = {
  __rcDesktop: true,
  chrome: {
    webview: {
      postMessage: (text: string) => sent.push(JSON.parse(text) as unknown[]),
      addEventListener: (_type: string, fn: Listener) => listeners.push(fn)
    }
  },
  setTimeout,
  clearTimeout
};
if (!g.location) g.location = { search: "", pathname: "/", hostname: "desktop.retrocycles.invalid", href: "https://desktop.retrocycles.invalid/", origin: "https://desktop.retrocycles.invalid" };

const host = (type: string, json: string) => {
  for (const fn of listeners) fn({ data: type + "\n" + json });
};

const offline = await import("../src/offline.ts");
const iface = await import("../src/aa/host/interface.ts");

test("only Training works offline", () => {
  assert.equal(offline.worksOffline("local"), true);
  for (const m of ["quick", "fort", "ranked", "browser", "boards", "tours", "custom"] as const) assert.equal(offline.worksOffline(m), false, m);
});

test("offline only when the host says so", () => {
  assert.equal(offline.isOffline(null), false);
  assert.equal(offline.isOffline({ online: true }), false);
  assert.equal(offline.isOffline({ online: true, state: "unknown" }), false);
  assert.equal(offline.isOffline({ online: false, state: "offline" }), true);
});

test("the platform's next try: quickly at first, then once a minute", () => {
  assert.equal(offline.platformRetryMs(0), 10_000);
  assert.equal(offline.platformRetryMs(2), 10_000);
  assert.equal(offline.platformRetryMs(3), 60_000);
  assert.equal(offline.platformRetryMs(100), 60_000);
});

test("the host's _net message: offline, back online, offline again", () => {
  assert.equal(iface.isDesktop(), true);
  const seen: boolean[] = [];
  // a subscriber, as useOffline's useSyncExternalStore
  const stop = iface.onHostNet((s) => seen.push(s.online));
  let changes = 0;
  const unwatch = offlineSubscribe(() => changes++);
  assert.equal(offline.offlineNow(), false, "no word yet: online");
  host("_net", '{"online":false,"state":"offline"}');
  assert.equal(offline.offlineNow(), true);
  host("_net", '{"online":true,"state":"online"}');
  assert.equal(offline.offlineNow(), false);
  host("_net", '{"online":false,"state":"offline"}');
  assert.equal(offline.offlineNow(), true);
  host("_net", '{"online":true,"state":"unknown"}');
  assert.equal(offline.offlineNow(), false, "unknown acts as online");
  assert.deepEqual(seen, [false, true, false, true]);
  assert.equal(changes, 4);
  stop();
  unwatch();
});

test("a choice that needs the network asks the game to look again", () => {
  sent.length = 0;
  offline.checkConnection();
  assert.deepEqual(sent, [["host_net_check"]]);
  // the game's answer (online here) ends the check
  host("_net", '{"online":true,"state":"online"}');
  assert.equal(offline.checkNow().phase, "idle");
});

test("the update status knows the offline phase", () => {
  let phase: string | undefined;
  const stop = iface.onHostUpdate((s) => (phase = s.phase));
  host("_update", '{"managed":true,"release":"desktop.901","phase":"offline","on":true}');
  assert.equal(phase, "offline");
  stop();
});

// useOffline's store without React: the same subscribe it hands to useSyncExternalStore
function offlineSubscribe(fn: () => void): () => void {
  return offline.subscribeOffline(fn);
}
