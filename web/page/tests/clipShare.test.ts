// Sharing a clip outside the page: Discord Activity launches, the clip card's player
// (src/platform/clipShare.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { clipEmbedTokenOf, launchOf } from "../src/platform/clipShare.ts";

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

test("the clip card's player is a clip path with ?embed", () => {
  assert.equal(clipEmbedTokenOf("/clip/" + LINK_ID, "?embed=1&c=x-clip"), LINK_ID);
  assert.equal(clipEmbedTokenOf("/2/clip/" + LINK_ID, "?embed"), LINK_ID);
  assert.equal(clipEmbedTokenOf("/clip/" + LINK_ID + "/", "?embed=1"), LINK_ID);
  assert.equal(clipEmbedTokenOf("/clip/" + LINK_ID, ""), null);
  assert.equal(clipEmbedTokenOf("/", "?embed=1"), null);
  assert.equal(clipEmbedTokenOf("/replay/" + LINK_ID, "?embed=1"), null);
  assert.equal(clipEmbedTokenOf("/clip/abc", "?embed=1"), null);
});
