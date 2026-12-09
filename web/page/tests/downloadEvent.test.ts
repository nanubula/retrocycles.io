// The download pages' download_clicked event (src/legal/downloadEvent.ts): which file a link is, where the
// visitor came from, and the link's campaign code. What may be sent is the platform's catalogue
// (AnalyticsCatalog.cs download_clicked): codes and an origin only, never a path.
import { test } from "node:test";
import assert from "node:assert/strict";
import { RELEASES_PAGE } from "../src/legal/download.ts";
import { cameFrom, campaign, fileOf } from "../src/legal/downloadEvent.ts";

const BASE = "https://github.com/nanubula/retrocycles.io/releases/download/desktop.91600/";

test("a link's file is told by its name", () => {
  assert.equal(fileOf(BASE + "retrocycles-0.9.16-windows-x64-setup.exe"), "setup");
  assert.equal(fileOf(BASE + "retrocycles-0.9.16-windows-x64-classic.zip"), "zip");
  assert.equal(fileOf(BASE + "retrocycles-0.9.16-macos-arm64.dmg"), "dmg");
  assert.equal(fileOf(BASE + "retrocycles-0.9.16-linux-x64.AppImage"), "appimage");
  assert.equal(fileOf(BASE + "retrocycles-0.9.16-linux-x64.tar.gz"), "targz");
  assert.equal(fileOf(RELEASES_PAGE), "releases");
  assert.equal(fileOf(BASE + "SHA256SUMS"), "other");
});

test("where the visitor came from: a news post, this site, another site's origin, or nothing", () => {
  const here = "https://retrocycles.io/download/?c=news";
  assert.deepEqual(cameFrom("https://retrocycles.io/news/desktop-game-tournaments-replays-clips", here), { from: "news" });
  assert.deepEqual(cameFrom("https://retrocycles.io/news/", here), { from: "news" });
  assert.deepEqual(cameFrom("https://retrocycles.io/2/news/x", "https://retrocycles.io/2/download/"), { from: "news" });
  assert.deepEqual(cameFrom("https://retrocycles.io/newsletter", here), { from: "site" });
  assert.deepEqual(cameFrom("https://retrocycles.io/", here), { from: "site" });
  assert.deepEqual(cameFrom("https://www.reddit.com/r/tron/comments/abc", here), { from: "other", referrer: "https://www.reddit.com" });
  assert.deepEqual(cameFrom("", here), { from: "direct" });
  assert.deepEqual(cameFrom("not a url", here), { from: "direct" });
});

test("the campaign code is ?c= (or ?ref=) when it is a plain code", () => {
  assert.equal(campaign("?c=news"), "news");
  assert.equal(campaign("?ref=Discord"), "discord");
  assert.equal(campaign("?c=a/b"), undefined);
  assert.equal(campaign(""), undefined);
});
