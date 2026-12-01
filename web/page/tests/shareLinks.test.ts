// Clip links and their visits (plans/analytics-gaps-20261130.md): the link carries campaign clip and the clip's number,
// never more of the token than its path; a landing reads them as page_view's campaign and link; the landing path keeps
// no token (links.ts publicPathOf); the viewer's watch kind (platform/shareEvents.ts).
import { test } from "node:test";
import assert from "node:assert/strict";

const g = globalThis as unknown as Record<string, unknown>;
if (!g.window) g.window = { setTimeout, clearTimeout };
if (!g.location) g.location = { search: "", pathname: "/", hostname: "retrocycles.invalid", href: "https://retrocycles.invalid/", origin: "https://retrocycles.invalid" };
const { clipUrlOf, deepLinkOf } = await import("../src/platform/desktopLinksModel.ts");
const { campaign, link } = await import("../src/platform/analytics.ts");
const { publicPathOf } = await import("../src/links.ts");
const { clipTokenOf } = await import("../src/platform/clips.ts");
const { clipEmbedTokenOf } = await import("../src/platform/clipShare.ts");
const { watchKindOf } = await import("../src/platform/shareEvents.ts");

const TOKEN = "clipTok0".repeat(4);

test("a clip's link carries campaign clip and the clip's number, only when the number is one", () => {
  assert.equal(clipUrlOf("https://retrocycles.io/", TOKEN, "1234"), "https://retrocycles.io/clip/" + TOKEN + "?c=clip&l=1234");
  assert.equal(clipUrlOf("https://retrocycles.io/2/", TOKEN, "7"), "https://retrocycles.io/2/clip/" + TOKEN + "?c=clip&l=7");
  assert.equal(clipUrlOf("https://retrocycles.io/", TOKEN, null), "https://retrocycles.io/clip/" + TOKEN);
  assert.equal(clipUrlOf("https://retrocycles.io/", TOKEN, undefined), "https://retrocycles.io/clip/" + TOKEN);
  assert.equal(clipUrlOf("https://retrocycles.io/", TOKEN, TOKEN), "https://retrocycles.io/clip/" + TOKEN); // never a token as the number
  assert.equal(clipUrlOf("https://retrocycles.io/", TOKEN, "12a"), "https://retrocycles.io/clip/" + TOKEN);
});

test("a clip link's landing counts campaign clip and the clip's number", () => {
  const search = new URL(clipUrlOf("https://retrocycles.io/", TOKEN, "1234")).search;
  assert.equal(campaign(search), "clip");
  assert.equal(link(search), "1234");
  // an old link without them: no campaign (the platform counts it as clip-untagged)
  assert.equal(campaign(""), undefined);
  assert.equal(link("?l=1234"), undefined);
});

test("the parameters do not change the clip the page plays, its embed, or a pasted link", () => {
  const url = new URL(clipUrlOf("https://retrocycles.io/", TOKEN, "1234"));
  assert.equal(clipTokenOf(url.pathname), TOKEN);
  assert.equal(clipEmbedTokenOf(url.pathname, url.search), null);
  assert.equal(clipEmbedTokenOf(url.pathname, url.search + "&embed"), TOKEN);
  assert.equal(deepLinkOf(url.href, "https://retrocycles.io"), "/clip/" + TOKEN);
});

test("the landing path keeps no clip, replay or team token", () => {
  assert.equal(publicPathOf("/clip/" + TOKEN), "/clip");
  assert.equal(publicPathOf("/2/clip/" + TOKEN), "/2/clip");
  assert.equal(publicPathOf("/replay/" + TOKEN), "/replay");
  assert.equal(publicPathOf("/tournaments/team/" + TOKEN), "/tournaments/team");
  assert.equal(publicPathOf("/pickup/4998"), "/pickup");
});

test("the viewer's watch kind", () => {
  assert.equal(watchKindOf(undefined), "tournament");
  assert.equal(watchKindOf({ play: { win: {} } }), "clip");
  assert.equal(watchKindOf({ play: { win: {} }, link: () => "" }), "clip");
  assert.equal(watchKindOf({ link: () => "" }), "pickup");
  assert.equal(watchKindOf({ play: null, link: null }), "player");
});
