// The page in a frame (links.ts frameAllowed): the embed, and a Discord Activity on Discord's host; no other frame.
import { test } from "node:test";
import assert from "node:assert/strict";

const g = globalThis as unknown as Record<string, unknown>;
if (!g.window) g.window = { setTimeout, clearTimeout };
if (!g.location) g.location = { search: "", pathname: "/", hostname: "retrocycles.invalid", href: "https://retrocycles.invalid/", origin: "https://retrocycles.invalid" };
const { frameAllowed } = await import("../src/links.ts");

test("a page that is not framed always starts (the site, the desktop client's webview)", () => {
  assert.equal(frameAllowed({ framed: false, embed: false, discord: false, host: "retrocycles.io" }), true);
  assert.equal(frameAllowed({ framed: false, embed: false, discord: false, host: "desktop.retrocycles.invalid" }), true);
});

test("framed: the embed starts, a Discord Activity only on discordsays.com, nothing else", () => {
  assert.equal(frameAllowed({ framed: true, embed: true, discord: false, host: "retrocycles.io" }), true);
  assert.equal(frameAllowed({ framed: true, embed: true, discord: true, host: "1234567890.discordsays.com" }), true);
  assert.equal(frameAllowed({ framed: true, embed: true, discord: true, host: "retrocycles.io" }), false);
  assert.equal(frameAllowed({ framed: true, embed: true, discord: true, host: "discordsays.com.example.net" }), false);
  assert.equal(frameAllowed({ framed: true, embed: false, discord: false, host: "retrocycles.io" }), false);
});
