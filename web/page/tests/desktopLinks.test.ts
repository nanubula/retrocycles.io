// The site's deep links pasted into the desktop client (src/platform/desktopLinksModel.ts)
import { test } from "node:test";
import assert from "node:assert/strict";
import { appHostPortOk, appInviteLink, appOfferOf, deepLinkOf, duelUrlOf, inviteOfRoute, inviteUrlOf, linkBaseOf } from "../src/platform/desktopLinksModel.ts";

test("deepLinkOf takes the site's clip and share links, from any of its pages", () => {
  const site = "https://retrocycles.io";
  assert.equal(deepLinkOf("https://retrocycles.io/clip/5D1YILCqz1V9ADEel0Zf9_FY7Bp2vx41", site), "/clip/5D1YILCqz1V9ADEel0Zf9_FY7Bp2vx41");
  assert.equal(deepLinkOf("  https://retrocycles.io/2/clip/abcdefgh/ ", site), "/clip/abcdefgh");
  assert.equal(deepLinkOf("https://retrocycles.io/pickup/1854", site), "/pickup/1854");
  assert.equal(deepLinkOf("https://retrocycles.io/pickup/next", site), null);
  // a match link's moment goes along; other parameters do not
  assert.equal(deepLinkOf("https://retrocycles.io/pickup/1854?round=3&t=42", site), "/pickup/1854?round=3&t=42");
  assert.equal(deepLinkOf("https://retrocycles.io/2/pickup/1854?t=42&utm_source=x", site), "/pickup/1854?round=1&t=42");
  assert.equal(deepLinkOf("https://retrocycles.io/pickup/1854?round=x&t=42", site), "/pickup/1854");
  assert.equal(deepLinkOf("https://retrocycles.io/clip/abcdefgh?round=3&t=42", site), "/clip/abcdefgh");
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

test("the links the page makes for others: the site's on the desktop client and in Discord, else the page's own", () => {
  // the desktop client's webview (the bug: https://desktop.retrocycles.invalid/index.html?join=...)
  const app = linkBaseOf(true, "https://retrocycles.io", "https://desktop.retrocycles.invalid", "/");
  assert.equal(app, "https://retrocycles.io/");
  assert.equal(inviteUrlOf(app, "DQ4X9E", "ikx9gibfiq", null), "https://retrocycles.io/?join=DQ4X9E&c=invite&l=ikx9gibfiq");
  assert.equal(inviteUrlOf(app, "x", null, "1.2.3.4:4534"), "https://retrocycles.io/?connect=1.2.3.4%3A4534&c=invite");
  assert.equal(duelUrlOf(app, "AB12CD"), "https://retrocycles.io/?duel=AB12CD&c=invite");
  // a site address with a slash at its end, a test platform's
  assert.equal(linkBaseOf(true, "http://localhost:5199/", "https://desktop.retrocycles.invalid", "/"), "http://localhost:5199/");
  // the site itself, and its test slot /2/
  assert.equal(linkBaseOf(false, "https://retrocycles.io", "https://retrocycles.io", "/2/"), "https://retrocycles.io/2/");
  assert.equal(inviteUrlOf(linkBaseOf(false, "https://retrocycles.io", "https://retrocycles.io", "/2/"), "us-qp1", null, null), "https://retrocycles.io/2/?join=us-qp1&c=invite");
});

test("appInviteLink: the app's link for the site's invites, only what the app's rules take", () => {
  assert.equal(appInviteLink({ join: "DQ4X9E" }, "ikx9gibfiq"), "retrocycles://join/DQ4X9E/ikx9gibfiq");
  assert.equal(appInviteLink({ join: "us-qp1" }, null), "retrocycles://join/us-qp1");
  // a code that is not the platform's: left out
  assert.equal(appInviteLink({ join: "us-qp1" }, "A B"), "retrocycles://join/us-qp1");
  // a server id of other characters, or too long: no app link
  assert.equal(appInviteLink({ join: "us qp1" }, null), null);
  assert.equal(appInviteLink({ join: "-x" }, null), null);
  assert.equal(appInviteLink({ join: "a".repeat(65) }, null), null);
  // Direct Connect: as the page keeps the address (the default port added, IPv6 in brackets)
  assert.equal(appInviteLink({ connect: "1.2.3.4:4534" }, null), "retrocycles://connect/1.2.3.4:4534");
  assert.equal(appInviteLink({ connect: "Play.Example.com" }, "abc"), "retrocycles://connect/play.example.com:4534/abc");
  assert.equal(appInviteLink({ connect: "[2001:DB8::1]:4600" }, null), "retrocycles://connect/[2001:db8::1]:4600");
  // a server's own wss:// URL and anything else: no app link (the browser only)
  assert.equal(appInviteLink({ connect: "wss://play.example.com/signal" }, null), null);
  assert.equal(appInviteLink({ connect: "localhost:4534" }, null), null);
  assert.equal(appInviteLink({ connect: "1.2.3.4:99999" }, null), null);
});

test("inviteOfRoute: the paths the game gives for retrocycles://join and retrocycles://connect", () => {
  assert.deepEqual(inviteOfRoute("/join/us-qp1"), { join: "us-qp1", code: null });
  assert.deepEqual(inviteOfRoute("/join/DQ4X9E/ikx9gibfiq"), { join: "DQ4X9E", code: "ikx9gibfiq" });
  assert.deepEqual(inviteOfRoute("/connect/1.2.3.4:4534"), { connect: "1.2.3.4:4534", code: null });
  assert.deepEqual(inviteOfRoute("/connect/[::1]:4534/abc"), { connect: "[::1]:4534", code: "abc" });
  assert.deepEqual(inviteOfRoute("/connect/play.example.com:4534"), { connect: "play.example.com:4534", code: null });
  for (const bad of ["/join/", "/join/a b", "/join/-a", "/join/a/B", "/join/a/b/c", "/join/a?x=1", "/connect/1.2.3.4", "/connect/1.2.3.4:0", "/connect/1.2.3.4:04534", "/connect/localhost:4534", "/connect/1.2.3.256:4534", "/connect/2130706433:4534", "/connect/[::1]", "/connect/[1::2::3]:4534", "/connect/[fe80::1%25eth0]:4534", "/connect/a_b.com:4534", "/clip/abcdefgh", "/connect/wss:", "join/a"])
    assert.equal(inviteOfRoute(bad), null, bad);
});

test("appHostPortOk: a name of two labels or more, an IPv4 or a bracketed IPv6 address, and a port", () => {
  for (const ok of ["a.b:1", "1.2.3.4:65535", "[::ffff:1.2.3.4]:4534", "x-1.example.org:4534", "a".repeat(63) + ".com:4534"]) assert.ok(appHostPortOk(ok), ok);
  for (const bad of ["a:1", "a.b:65536", "-a.b:1", "a-.b:1", "a..b:1", "a.b.:1", "01.2.3.4:1", "1.2.3:1", "a".repeat(64) + ".com:4534", "[::1]4534", "::1:4534", "a.b:1/x"]) assert.equal(appHostPortOk(bad), false, bad);
});

test("appOfferOf: the choice only in a desktop computer's browser, for an invite the app takes, until always-browser", () => {
  const where = { browser: true, computer: true, always: false };
  assert.equal(appOfferOf({ join: "us-qp1" }, "abc", where), "retrocycles://join/us-qp1/abc");
  assert.equal(appOfferOf({ connect: "1.2.3.4:4534" }, null, where), "retrocycles://connect/1.2.3.4:4534");
  assert.equal(appOfferOf(null, null, where), null);
  // a phone or a tablet, the desktop client itself (or an embed), the visitor's "always play in the browser"
  assert.equal(appOfferOf({ join: "us-qp1" }, null, { ...where, computer: false }), null);
  assert.equal(appOfferOf({ join: "us-qp1" }, null, { ...where, browser: false }), null);
  assert.equal(appOfferOf({ join: "us-qp1" }, null, { ...where, always: true }), null);
  // an invite the app does not take: the browser as before
  assert.equal(appOfferOf({ connect: "wss://play.example.com/" }, null, where), null);
});
