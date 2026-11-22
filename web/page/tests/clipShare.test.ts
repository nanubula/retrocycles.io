// Sharing a clip outside the page: Discord Activity links and launches, the clip card's player
// (src/platform/clipShare.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { clipEmbedTokenOf, clipTokenOfLink, customIdOf, discordActivityLink, isLinkToken, launchOf } from "../src/platform/clipShare.ts";

const LINK_ID = "Ab3dEf6hIj9lMn2pQr5tUv8xYz1_cD4f";

test("a launch's custom_id opens a clip or a replay only with a real token", () => {
  assert.deepEqual(launchOf("clip-" + LINK_ID), { kind: "clip", token: LINK_ID });
  assert.deepEqual(launchOf("replay-" + LINK_ID), { kind: "replay", token: LINK_ID });
  assert.equal(launchOf("room:ab-qp1"), null);
  assert.equal(launchOf(null), null);
  assert.equal(launchOf(""), null);
  assert.equal(launchOf("clip-" + LINK_ID.slice(1)), null); // 31 characters
  assert.equal(launchOf("clip-" + LINK_ID + "x"), null);
  assert.equal(launchOf("clip-" + LINK_ID.slice(0, 31) + "/"), null);
  assert.equal(launchOf("clip-../../" + LINK_ID.slice(6)), null);
  assert.equal(launchOf("video-" + LINK_ID), null);
  assert.equal(launchOf(" clip-" + LINK_ID), null);
});

test("the Activity link carries the custom_id and needs the app id", () => {
  assert.equal(customIdOf("clip", LINK_ID), "clip-" + LINK_ID);
  assert.equal(discordActivityLink("1557121168920547440", "clip", LINK_ID), "https://discord.com/activities/1557121168920547440?custom_id=clip-" + LINK_ID);
  assert.equal(discordActivityLink(null, "clip", LINK_ID), null);
  assert.equal(discordActivityLink("", "clip", LINK_ID), null);
  assert.equal(discordActivityLink("localhost", "clip", LINK_ID), null);
  assert.equal(discordActivityLink("1557121168920547440", "clip", "short"), null);
  // what the link names, a launch reads back
  const link = new URL(discordActivityLink("1557121168920547440", "replay", LINK_ID)!);
  assert.deepEqual(launchOf(link.searchParams.get("custom_id")), { kind: "replay", token: LINK_ID });
});

test("the clip card's player is a clip path with ?embed", () => {
  assert.equal(clipEmbedTokenOf("/clip/" + LINK_ID, "?embed=1&c=x-clip"), LINK_ID);
  assert.equal(clipEmbedTokenOf("/2/clip/" + LINK_ID, "?embed"), LINK_ID);
  assert.equal(clipEmbedTokenOf("/clip/" + LINK_ID + "/", "?embed=1"), LINK_ID);
  assert.equal(clipEmbedTokenOf("/clip/" + LINK_ID, ""), null);
  assert.equal(clipEmbedTokenOf("/", "?embed=1"), null);
  assert.equal(clipEmbedTokenOf("/replay/" + LINK_ID, "?embed=1"), null);
  assert.equal(clipEmbedTokenOf("/clip/abc", "?embed=1"), null);
});

test("a clip link the page made gives its token back", () => {
  assert.equal(clipTokenOfLink("https://retrocycles.io/clip/" + LINK_ID), LINK_ID);
  assert.equal(clipTokenOfLink("http://localhost:5199/2/clip/" + LINK_ID + "?c=x"), LINK_ID);
  assert.equal(clipTokenOfLink("https://retrocycles.io/replay/" + LINK_ID), null);
  assert.equal(isLinkToken(LINK_ID), true);
  assert.equal(isLinkToken(LINK_ID + "="), false);
});
