// Google Analytics' tag where consent is needed: not loaded before Accept (googleTag.ts tagLoads).
import { test } from "node:test";
import assert from "node:assert/strict";

const g = globalThis as unknown as Record<string, unknown>;
if (!g.window) g.window = { setTimeout, clearTimeout };
if (!g.location) g.location = { search: "", pathname: "/", hostname: "retrocycles.invalid", href: "https://retrocycles.invalid/", origin: "https://retrocycles.invalid" };
const { desktopAsks, storageGranted, tagLoads } = await import("../src/googleTag.ts");
const { hideEndsSession, officialDesktop, usageOn } = await import("../src/platform/analytics.ts");

test("consent needed: the tag loads only with an Accept", () => {
  assert.equal(tagLoads(true, null), false);
  assert.equal(tagLoads(true, "denied"), false);
  assert.equal(tagLoads(true, "granted"), true);
  assert.equal(storageGranted(true, null), false);
});

test("consent not needed: the tag loads, a Decline (or the switch off) keeps it from loading", () => {
  assert.equal(tagLoads(false, null), true);
  assert.equal(tagLoads(false, "granted"), true);
  assert.equal(tagLoads(false, "denied"), false);
  assert.equal(storageGranted(false, "denied"), false);
  assert.equal(storageGranted(false, null), true);
});

test("desktop client: asks about the usage statistics only where they are on and need consent, until answered", () => {
  assert.equal(desktopAsks(true, true, null, false), true);
  assert.equal(desktopAsks(true, true, "granted", false), false);
  assert.equal(desktopAsks(true, true, "denied", false), false);
  assert.equal(desktopAsks(true, true, "granted", true), true); // /?cookies
  assert.equal(desktopAsks(true, false, null, false), false);
  assert.equal(desktopAsks(false, true, null, true), false);
});

test("desktop client: hiding the page in a game does not end the session; a browser's hide always does", () => {
  assert.equal(hideEndsSession(true, true), false);
  assert.equal(hideEndsSession(true, false), true);
  assert.equal(hideEndsSession(false, true), true);
  assert.equal(hideEndsSession(false, false), true);
});

test("usage statistics: the banner's answer and the Settings switch are one choice", () => {
  // consent needed: only after Accept (or the switch turned on)
  assert.equal(usageOn(true, null), false);
  assert.equal(usageOn(true, "granted"), true);
  assert.equal(usageOn(true, "denied"), false);
  // elsewhere: on unless the switch is off
  assert.equal(usageOn(false, null), true);
  assert.equal(usageOn(false, "granted"), true);
  assert.equal(usageOn(false, "denied"), false);
});

test("only an official desktop release sends usage statistics", () => {
  assert.equal(officialDesktop({ managed: true, release: "desktop.90000" }), true);
  assert.equal(officialDesktop({ managed: false }), false); // built from source: no release.txt
  assert.equal(officialDesktop({ managed: true, release: "desktop.0" }), false);
  assert.equal(officialDesktop({ managed: true }), false);
  assert.equal(officialDesktop(null), false);
});
