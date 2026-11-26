// The site's deep links pasted into the desktop client (src/platform/desktopLinksModel.ts)
import { test } from "node:test";
import assert from "node:assert/strict";
import { deepLinkOf } from "../src/platform/desktopLinksModel.ts";

test("deepLinkOf takes the site's clip and share links, from any of its pages", () => {
  const site = "https://retrocycles.io";
  assert.equal(deepLinkOf("https://retrocycles.io/clip/5D1YILCqz1V9ADEel0Zf9_FY7Bp2vx41", site), "/clip/5D1YILCqz1V9ADEel0Zf9_FY7Bp2vx41");
  assert.equal(deepLinkOf("  https://retrocycles.io/2/clip/abcdefgh/ ", site), "/clip/abcdefgh");
  assert.equal(deepLinkOf("https://retrocycles.io/pickup/1854", site), "/pickup/1854");
  assert.equal(deepLinkOf("https://retrocycles.io/pickup/next", site), null);
  assert.equal(deepLinkOf("https://retrocycles.io/replay/" + "a".repeat(32) + "?x=1", site), "/replay/" + "a".repeat(32));
  // the platform's own site (a test's) too
  assert.equal(deepLinkOf("http://localhost:5199/clip/abcdefgh", "http://localhost:5199"), "/clip/abcdefgh");
  // not a link of the site, not a deep link, not a link
  assert.equal(deepLinkOf("https://example.com/clip/abcdefgh", site), null);
  assert.equal(deepLinkOf("https://retrocycles.io/replay/short", site), null);
  assert.equal(deepLinkOf("https://retrocycles.io/tournaments", site), null);
  assert.equal(deepLinkOf("clip/abcdefgh", site), null);
  assert.equal(deepLinkOf("javascript:alert(1)//clip/abcdefgh", site), null);
});
