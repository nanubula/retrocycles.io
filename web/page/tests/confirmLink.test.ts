// "Link <provider> to <handle>?" with or without the account's password (platform/confirmLink.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { confirmBody, confirmResultOf, pendingLinkOf, removedLoginNames } from "../src/platform/confirmLink.ts";

const user = { id: "u1", handle: "vexa", gid: "vexa@retrocycles", name: "Vexa", isGuest: false };

test("the pending link of an account with a password asks for it", () => {
  const p = pendingLinkOf({ provider: "google", providerName: "Google", handle: "vexa", email: "v@example.com", hasPassword: true });
  assert.deepEqual(p, { provider: "google", providerName: "Google", handle: "vexa", email: "v@example.com", hasPassword: true });
});

test("a platform from before hasPassword: no password is asked for", () => {
  const p = pendingLinkOf({ provider: "discord", providerName: "Discord", handle: "vexa", email: "v@example.com" });
  assert.equal(p?.hasPassword, false);
  assert.equal(pendingLinkOf({ provider: "google", handle: "vexa", hasPassword: "yes" })?.hasPassword, false);
});

test("a pending link without a provider or handle is no pending link", () => {
  assert.equal(pendingLinkOf(null), null);
  assert.equal(pendingLinkOf({ provider: "google" }), null);
  assert.equal(pendingLinkOf({ handle: "vexa" }), null);
});

test("confirmed with the password: nothing was removed", () => {
  const r = confirmResultOf({ ...user, passwordRemoved: false, loginsRemoved: [], sessionsEnded: 0 });
  assert.deepEqual(r.user, user);
  assert.equal(r.removed, null);
});

test("a platform from before the new fields: the user, nothing removed", () => {
  const r = confirmResultOf({ ...user });
  assert.deepEqual(r.user, user);
  assert.equal(r.removed, null);
});

test("confirmed without the password: what was removed, without the fields in the user", () => {
  const r = confirmResultOf({ ...user, passwordRemoved: true, loginsRemoved: ["discord"], sessionsEnded: 3 });
  assert.deepEqual(r.user, user);
  assert.deepEqual(r.removed, { password: true, logins: ["discord"], sessions: 3 });
});

test("odd values in the answer are read as nothing", () => {
  const r = confirmResultOf({ ...user, passwordRemoved: "true", loginsRemoved: "discord", sessionsEnded: -1 });
  assert.equal(r.removed, null);
  const s = confirmResultOf({ ...user, loginsRemoved: ["", 7, "google"], sessionsEnded: 2.7 });
  assert.deepEqual(s.removed, { password: false, logins: ["google"], sessions: 2 });
});

test("removed providers by the names the platform offers", () => {
  const providers = [{ id: "google", name: "Google" }, { id: "discord", name: "Discord" }];
  assert.deepEqual(removedLoginNames(["Discord", "google", "github"], providers), ["Discord", "Google", "github"]);
  assert.deepEqual(removedLoginNames(["google", "Google"], providers), ["Google"]);
});

test("the body has the password only when one was typed", () => {
  assert.deepEqual(confirmBody("secret pass"), { password: "secret pass" });
  assert.equal(confirmBody(""), undefined);
  assert.equal(confirmBody(null), undefined);
});
