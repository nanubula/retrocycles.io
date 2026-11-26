import { test } from "node:test";
import assert from "node:assert/strict";

// The too-old notice (src/components/DesktopUpdate.tsx tooOldView): the player's "update and restart" never dead-ends. The game always
// updates, so the status has no on/off; a request asked with no network connection fails with its reason and keeps the button.
const g = globalThis as unknown as Record<string, unknown>;
g.window = {
  __rcDesktop: true,
  chrome: { webview: { postMessage: () => {}, addEventListener: () => {} } },
  setTimeout,
  clearTimeout,
  innerWidth: 1536
};
if (!g.location) g.location = { search: "", pathname: "/", hostname: "desktop.retrocycles.invalid", href: "https://desktop.retrocycles.invalid/", origin: "https://desktop.retrocycles.invalid" };
g.localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };

const { tooOldView, statusLine } = await import("../src/components/DesktopUpdate.tsx");
const base = { managed: true, release: "desktop.901", channel: "test" as const, canRestart: true };

test("the notice offers the update and restart", () => {
  const view = tooOldView({ ...base, phase: "current" });
  assert.equal(view.button, true);
  assert.match(view.line, /Update and restart/);
});

test("while the update downloads, no second button", () => {
  assert.equal(tooOldView({ ...base, phase: "checking", restarting: true }).button, false);
  assert.equal(tooOldView({ ...base, phase: "ready", ready: 902, restarting: true }).button, false);
});

test("asked with no network connection: the reason, and the button stays", () => {
  const view = tooOldView({ ...base, phase: "failed", error: "no network connection", restarting: true });
  assert.equal(view.button, true);
  assert.match(view.line, /no network connection/);
});

test("an offline status before any request keeps the button too", () => {
  assert.equal(tooOldView({ ...base, phase: "offline" }).button, true);
});

test("where the game cannot restart itself: the manual text, no button", () => {
  const view = tooOldView({ ...base, canRestart: false, phase: "current" });
  assert.equal(view.button, false);
  assert.match(view.line, /Close the game/);
});

test("the update row names the release after a failed check too", () => {
  assert.equal(statusLine({ ...base, release: "desktop.90000", phase: "failed", error: "no answer" }), "You have Retrocycles 0.9.0 beta. The last check failed: no answer.");
  assert.equal(statusLine({ ...base, release: undefined, phase: "failed", error: "no answer" }), "The last check failed: no answer.");
  assert.equal(statusLine({ ...base, release: "desktop.90000", phase: "current" }), "You have Retrocycles 0.9.0 beta.");
});
