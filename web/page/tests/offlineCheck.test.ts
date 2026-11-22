import { test, mock } from "node:test";
import assert from "node:assert/strict";

// The offline rows' own check (src/offline.ts checkConnection, useConnectionCheck; src/components/Strip.tsx): the hint on hover and focus,
// "Checking..." while the game looks, the time limit, one check at a time, the result, and the return to online. The desktop webview's
// bridge is a stand-in, in place before the modules load (as in offline.test.ts). The timers and the clock are node's mock ones.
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
  clearTimeout,
  innerWidth: 1536
};
if (!g.location) g.location = { search: "", pathname: "/", hostname: "desktop.retrocycles.invalid", href: "https://desktop.retrocycles.invalid/", origin: "https://desktop.retrocycles.invalid" };
g.localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };

const host = (type: string, json: string) => {
  for (const fn of listeners) fn({ data: type + "\n" + json });
};
const OFFLINE = '{"online":false,"state":"offline"}';
const ONLINE = '{"online":true,"state":"online"}';
const checks = () => sent.filter((m) => m[0] === "host_net_check").length;

mock.timers.enable({ apis: ["setTimeout", "Date"] });

const offline = await import("../src/offline.ts");
const { createElement } = await import("react");
const { renderToStaticMarkup } = await import("react-dom/server");
const { Strip } = await import("../src/components/Strip.tsx");
const { MODES } = await import("../src/modes.ts");

// the page listens (App's useOffline), and the game says: no connection
offline.subscribeOffline(() => {});
host("_net", OFFLINE);
assert.equal(offline.offlineNow(), true);

function strip(focusedMode: string, isOffline = true): string {
  const focused = MODES.findIndex((m) => m.mode === focusedMode);
  return renderToStaticMarkup(
    createElement(Strip, {
      focused,
      note: null,
      offline: isOffline,
      live: {},
      onFocusTile: () => {},
      onSelect: () => {},
      onPreviewItem: () => {}
    })
  );
}
// one row's button, as rendered
function row(html: string, mode: string): string {
  const m = html.match(new RegExp('<button[^>]*id="tile-' + mode + '"[^>]*>.*?</button>'));
  assert.ok(m, "row " + mode);
  return m[0];
}

test("the hint: only on the focused unavailable row (hover and keys both move the focus)", () => {
  assert.equal(offline.unavailableHint({ phase: "idle", mode: null }, "quick", true), "home.offline.check");
  assert.equal(offline.unavailableHint({ phase: "idle", mode: null }, "quick", false), null);
  const html = strip("browser");
  const browser = row(html, "browser");
  assert.match(browser, /Check the internet connection/);
  assert.match(browser, /aria-disabled="true"/);
  assert.match(browser, /class="tile is-focus is-unavailable"/);
  // the visible hint is not part of the row's name; the row's description says the line and the hint
  assert.match(browser, /<span class="tile-count tile-check" id="tile-check-browser" aria-hidden="true">/);
  assert.match(browser, /aria-describedby="tile-offline tile-offline-check"/);
  assert.match(html, /<span class="vh" id="tile-offline-check">Check the internet connection<\/span>/);
  // the other unavailable rows say nothing; Training is as always
  assert.doesNotMatch(row(html, "quick"), /tile-check/);
  assert.doesNotMatch(row(html, "local"), /aria-disabled|tile-check/);
  // the menu marks the focus on an unavailable row, so that its trail is quieter
  assert.match(html, /class="home-menu is-away-focus"/);
  assert.doesNotMatch(strip("local"), /is-away-focus/);
});

test("the browser page and an online desktop: no hint, no disabled rows", () => {
  const html = strip("quick", false);
  assert.doesNotMatch(html, /aria-disabled|tile-check|is-away-focus|Check the internet connection/);
});

test("a click: Checking..., then the game's answer (still offline): Still no internet connection., then the dimmed row again", () => {
  sent.length = 0;
  assert.equal(offline.checkConnection("quick"), true);
  assert.equal(checks(), 1);
  assert.deepEqual(offline.checkNow(), { phase: "checking", mode: "quick" });
  let html = strip("quick");
  assert.match(row(html, "quick"), /Checking\.\.\./);
  assert.match(row(html, "quick"), /tile-check is-result/);
  // no result to announce yet
  assert.match(html, /id="tile-offline-result" role="status" aria-live="polite"><\/span>/);
  // the game answers at once: "Checking..." still stays a moment, so that it can be read
  host("_net", OFFLINE);
  assert.equal(offline.checkNow().phase, "checking");
  mock.timers.tick(offline.CHECK_MIN_MS);
  assert.deepEqual(offline.checkNow(), { phase: "still", mode: "quick" });
  html = strip("local");
  assert.match(row(html, "quick"), /Still no internet connection\./);
  // the result, said once to a screen reader (the polite status region holds it while it shows)
  assert.match(html, /id="tile-offline-result" role="status" aria-live="polite">Still no internet connection\.<\/span>/);
  mock.timers.tick(offline.STILL_MS);
  assert.deepEqual(offline.checkNow(), { phase: "idle", mode: null });
  html = strip("local");
  assert.doesNotMatch(row(html, "quick"), /tile-check/);
  assert.match(row(html, "quick"), /aria-disabled="true"/);
  assert.match(html, /id="tile-offline-result" role="status" aria-live="polite"><\/span>/);
});

test("the time limit: the game never answers, Checking... ends all the same", () => {
  sent.length = 0;
  assert.equal(offline.checkConnection("boards"), true);
  mock.timers.tick(offline.CHECK_LIMIT_MS - 1);
  assert.equal(offline.checkNow().phase, "checking");
  mock.timers.tick(1);
  assert.deepEqual(offline.checkNow(), { phase: "still", mode: "boards" });
  mock.timers.tick(offline.STILL_MS);
  assert.equal(offline.checkNow().phase, "idle");
  assert.equal(checks(), 1);
});

test("more clicks while it checks: one check only; a click after the result checks again", () => {
  sent.length = 0;
  assert.equal(offline.checkConnection("quick"), true);
  assert.equal(offline.checkConnection("quick"), false);
  assert.equal(offline.checkConnection("browser"), false);
  assert.equal(offline.checkConnection("quick"), false);
  assert.equal(checks(), 1);
  // the row of the first click keeps the words
  assert.deepEqual(offline.checkNow(), { phase: "checking", mode: "quick" });
  mock.timers.tick(offline.CHECK_LIMIT_MS);
  assert.equal(offline.checkNow().phase, "still");
  assert.equal(offline.checkConnection("quick"), true);
  assert.equal(checks(), 2);
  host("_net", OFFLINE);
  mock.timers.tick(offline.CHECK_MIN_MS);
  assert.equal(offline.checkNow().phase, "still");
  mock.timers.tick(offline.STILL_MS);
  assert.equal(offline.checkNow().phase, "idle");
});

test("back online during the check: the page goes online by itself, no result line", () => {
  sent.length = 0;
  let seen = 0;
  const stop = offline.subscribeCheck(() => seen++);
  assert.equal(offline.checkConnection("quick"), true);
  host("_net", ONLINE);
  assert.equal(offline.offlineNow(), false);
  assert.deepEqual(offline.checkNow(), { phase: "idle", mode: null });
  assert.ok(seen >= 2);
  // no timer is left that could bring the result line back
  mock.timers.tick(offline.CHECK_LIMIT_MS + offline.STILL_MS);
  assert.equal(offline.checkNow().phase, "idle");
  const html = strip("quick", offline.offlineNow());
  assert.doesNotMatch(html, /aria-disabled|tile-check|Still no internet connection/);
  stop();
  // back online while the result shows: the result goes at once
  host("_net", OFFLINE);
  offline.checkConnection("quick");
  mock.timers.tick(offline.CHECK_LIMIT_MS);
  assert.equal(offline.checkNow().phase, "still");
  host("_net", ONLINE);
  assert.equal(offline.checkNow().phase, "idle");
});
