// WATCH on a tournament match (src/platform/watch.ts) and the newer build of the page (src/platform/pageBuildOf.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { isClientExit, isFullReason, isPutOut, joinFailText, watchRefusal } from "../src/platform/watch.ts";
import { buildOf } from "../src/platform/pageBuildOf.ts";

test("the platform's refusals: wait for a place or the room, stop for no match", () => {
  assert.equal(watchRefusal(503, "watch_full"), "full");
  assert.equal(watchRefusal(409, "room_full"), "full");
  assert.equal(watchRefusal(503, "room_unavailable"), "unavailable");
  assert.equal(watchRefusal(0, null), "unavailable");
  assert.equal(watchRefusal(429, null), "unavailable");
  assert.equal(watchRefusal(409, "no_room"), "no_room");
  assert.equal(watchRefusal(404, null), "not_found");
  assert.equal(watchRefusal(403, null), null);
});

test("what ended a session: the client itself, a full room, the server or the network", () => {
  assert.ok(isClientExit("quit"));
  assert.ok(isClientExit("exception Foo: bar"));
  assert.ok(!isClientExit("connection aborted (You have been kicked by the server administrator; please stay away.)"));
  assert.ok(isPutOut("connection aborted (You have been kicked by the server administrator; please stay away.)"));
  assert.ok(isPutOut("login denied (You are banned for at least 5 minutes. )"));
  assert.ok(!isPutOut("connection lost"));
  assert.ok(!isPutOut("connection aborted (The server was shut down.)"));
  assert.ok(!isClientExit("login timeout"));
  assert.ok(isFullReason("login denied (The server is full.)"));
  assert.ok(isFullReason("login denied (Too many players were logged in from your connection.)"));
  assert.ok(!isFullReason("login denied"));
});

test("the plain words of a join that ended by itself", () => {
  assert.equal(joinFailText("login denied (The server is full.)", true, false), "tour.watch.full");
  assert.equal(joinFailText("login timeout", true, false), "tour.watch.failed");
  assert.equal(joinFailText("connection lost", true, true), "tour.watch.lost");
  assert.equal(joinFailText("quit", false, false), "tour.ym.err.notIn");
  assert.equal(joinFailText("connection lost", false, true), "tour.ym.err.lost");
});

test("a build is the client's version and the page's script; the document and the served file name it alike", () => {
  const html = (client: string, hash: string) =>
    `<!doctype html>\n<html data-client="${client}" lang="en" data-build="opt">\n<head><script type="application/ld+json">{}</script>\n<script type="module" crossorigin src="./assets/index-${hash}.js"></script></head>`;
  const now = buildOf(html("230bd88d2074", "LMkvlTfG"));
  assert.equal(now, "230bd88d2074 assets/index-LMkvlTfG.js");
  assert.notEqual(buildOf(html("230bd88d2074", "other")), now);
  assert.notEqual(buildOf(html("ffffffffffff", "LMkvlTfG")), now);
  // the document of a running page: more attributes, another script
  assert.equal(buildOf('<html lang="en" data-client="230bd88d2074" data-move=""><head><script type="module" crossorigin="" src="./assets/index-LMkvlTfG.js"></script><script async src="https://www.googletagmanager.com/gtag/js?id=G"></script></head>'), now);
  assert.equal(buildOf('<html lang="en"><script type="module" src="/src/main.tsx"></script>'), null);
});
