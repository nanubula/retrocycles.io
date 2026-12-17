// Automatic login on community servers (src/platform/communityLogin.ts): the account's login as community
// servers see it, which requests are for it, and which are answered at once, asked about first, or left to the prompt.
import { test } from "node:test";
import assert from "node:assert/strict";
import { TEAM_CHANGE_GAP_MS, answerFor, asksFor, communityChoiceOf, communityLoginOf, joinLoginWanted, keptAnswerFor, loginLineOf, loginNameOf, ownAuthorityRequest, playAsWanted, refusedLoginStep, teamAgainWanted, teamStepOf } from "../src/platform/communityLogin.ts";
import type { PlatformConfig, PlatformUser } from "../src/platform/types.ts";

const config = (authority: string, communityAuthority?: string) => ({ apiVersion: "1", authority, communityAuthority, features: {} }) as unknown as PlatformConfig;
const user = (handle: string, isGuest = false) => ({ id: "u1", handle, gid: handle + "@io", name: handle, isGuest }) as unknown as PlatformUser;

test("the login names the community authority, else the platform's own", () => {
  assert.equal(communityLoginOf(user("ana"), config("io", "retrocycles.io")), "ana@retrocycles.io");
  assert.equal(communityLoginOf(user("ana"), config("io")), "ana@io");
  assert.equal(communityLoginOf(user("ana"), config("io", "")), "ana@io");
});

test("guests and the signed-out have no login", () => {
  assert.equal(communityLoginOf(user("g-7f3a9c01", true), config("io", "retrocycles.io")), null);
  assert.equal(communityLoginOf(null, config("io", "retrocycles.io")), null);
  assert.equal(communityLoginOf(user("ana"), null), null);
});

const LOGIN = "ana@retrocycles.io";
// what a stock server sends: the name only, the authority in its message (language/english_base.txt login_request)
const stock = (username = "Ana", serverMessage = "Login with Authority retrocycles.io", failed = false) => ({ username, serverMessage, failed });

test("a stock server's request: the name, and the authority in its message", () => {
  assert.ok(asksFor(stock(), LOGIN, false));
  assert.ok(asksFor(stock("ana", "Anmelden mit Autorität retrocycles.io."), LOGIN, false));
  assert.ok(!asksFor(stock("ana", "Login with Authority forums"), LOGIN, false));
  // a longer host name is another authority
  assert.ok(!asksFor(stock("ana", "Login with Authority retrocycles.io.example"), LOGIN, false));
  assert.ok(!asksFor(stock("someone"), LOGIN, false));
});

test("the page's own /login a moment ago needs only the name", () => {
  assert.ok(asksFor(stock("ana", "Bitte einloggen"), LOGIN, true));
  assert.ok(!asksFor(stock("someone", "Bitte einloggen"), LOGIN, true));
});

test("the whole login matches in any case", () => {
  assert.ok(asksFor(stock("Ana@Retrocycles.io", ""), LOGIN, false));
  assert.ok(!asksFor(stock("ana@forums", ""), LOGIN, false));
});

test("a login the player started is answered at once", () => {
  assert.equal(answerFor(stock(), LOGIN, true, true, true, false), "auto");
  assert.equal(answerFor(stock(), LOGIN, true, false, true, false), "auto"); // /login typed by hand
  assert.equal(answerFor(stock(), LOGIN, true, false, false, true), "auto"); // a server said yes to this run
});

test("a request the player did not start asks first", () => {
  assert.equal(answerFor(stock(), LOGIN, true, false, false, false), "ask");
});

test("another id, a refused answer, the setting off or no account: the prompt", () => {
  assert.equal(answerFor(stock("ana", "Login with Authority forums"), LOGIN, true, false, true, true), "prompt");
  assert.equal(answerFor(stock("Ana", "Login with Authority retrocycles.io", true), LOGIN, true, true, true, true), "prompt");
  assert.equal(answerFor(stock(), LOGIN, false, true, true, true), "prompt");
  assert.equal(answerFor(stock(), null, true, true, true, true), "prompt");
});

// a login the desktop client's OS password store keeps (name@forums): the page answers with it, by the same rule
test("a kept login: at once when started or said yes to, else asked about first", () => {
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: true }, true, false), "auto");
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: true }, false, true), "auto");
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: true }, false, false), "ask");
});

test("a kept login answered once on this server in the run: asked about after that", () => {
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: true }, true, true, true), "ask");
});

// a kept password that a server refused in this run (a password changed since) is asked for again, not sent
test("a kept password a server refused in this run: the prompt", () => {
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: true }, true, true, false, "tester", true), "prompt");
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: true }, false, false, false, null, true), "prompt");
});

// The OS store keeps a login by name and method only: tester@forums and tester@retrocycles.io (both md5, no prefix or
// suffix) share an entry. A request for the platform's own authority never takes the kept one, signed in or not
test("a request for the platform's own authority, by its message or the whole login", () => {
  const ask = (username: string, serverMessage: string) => ({ username, serverMessage });
  assert.equal(ownAuthorityRequest(ask("tester", "Login with Authority retrocycles.io"), "retrocycles.io"), true);
  assert.equal(ownAuthorityRequest(ask("tester@retrocycles.io", ""), "retrocycles.io"), true);
  assert.equal(ownAuthorityRequest(ask("Tester", "Please log in with your retrocycles.io account."), "Retrocycles.io"), true);
  assert.equal(ownAuthorityRequest(ask("tester", "Login with Authority forums"), "retrocycles.io"), false);
  assert.equal(ownAuthorityRequest(ask("tester@forums", "Login with Authority forums"), "retrocycles.io"), false);
  assert.equal(ownAuthorityRequest(ask("tester", "Login, please"), "retrocycles.io"), false);
  assert.equal(ownAuthorityRequest(ask("tester", "Login with Authority retrocycles.io"), null), false);
});

test("nothing kept, or the kept one refused: the prompt", () => {
  assert.equal(keptAnswerFor({ username: "tester", failed: false, stored: false }, true, true), "prompt");
  assert.equal(keptAnswerFor({ username: "tester", failed: false }, true, true), "prompt");
  assert.equal(keptAnswerFor({ username: "tester", failed: true, stored: true }, true, true), "prompt");
});

// the ID LOG IN uses (Settings, `rc.communityLogin`): a linked old ID by default, it keeps the rights admins gave it
const linked = (gid: string, playAs = false) => ({ gid, linkedAt: 0, serverId: "page", playAs });
const ACCOUNT = "ana@retrocycles.io";

test("nothing chosen: the linked old ID the account plays as, else the oldest, else the account", () => {
  assert.deepEqual(communityChoiceOf(null, ACCOUNT, [linked("a@forums"), linked("b@ct", true)]), { kind: "linked", login: "b@ct" });
  assert.deepEqual(communityChoiceOf(null, ACCOUNT, [linked("a@forums"), linked("b@ct")]), { kind: "linked", login: "a@forums" });
  assert.deepEqual(communityChoiceOf(null, ACCOUNT, []), { kind: "account", login: ACCOUNT });
  assert.deepEqual(communityChoiceOf(null, ACCOUNT, null), { kind: "account", login: ACCOUNT });
  assert.deepEqual(communityChoiceOf(null, null, null), { kind: "off" });
});

test("a choice: the account, a linked ID in any case, or off", () => {
  assert.deepEqual(communityChoiceOf("account", ACCOUNT, [linked("a@forums")]), { kind: "account", login: ACCOUNT });
  assert.deepEqual(communityChoiceOf("A@Forums", ACCOUNT, [linked("a@forums"), linked("b@ct", true)]), { kind: "linked", login: "a@forums" });
  assert.deepEqual(communityChoiceOf("off", ACCOUNT, [linked("a@forums")]), { kind: "off" });
});

test("a chosen ID the account no longer has counts as no choice", () => {
  assert.deepEqual(communityChoiceOf("gone@forums", ACCOUNT, [linked("a@forums")]), { kind: "linked", login: "a@forums" });
  assert.deepEqual(communityChoiceOf("gone@forums", ACCOUNT, []), { kind: "account", login: ACCOUNT });
});

test("a kept password answers at once only for the name the player's /login asked for", () => {
  const req = { username: "Tester", failed: false, stored: true };
  assert.equal(keptAnswerFor(req, true, false, false, "tester"), "auto");
  assert.equal(keptAnswerFor(req, true, false, false, "other"), "ask");
  assert.equal(keptAnswerFor(req, true, false, false, null), "auto");
  assert.equal(loginNameOf("/login tester@forums"), "tester");
  assert.equal(loginNameOf("/login tester@"), "tester");
  assert.equal(loginNameOf("/login forums"), null);
  assert.equal(loginNameOf("/login"), null);
  assert.equal(loginNameOf("/login @forums"), null);
});

// A linked ID as the platform lists it is the game's escaped form (Blue\_Comet@forums); a server asks the authority for the
// name as typed after /login and escapes it only when the login went through (gameNames.ts). Checked on a
// local dedicated server with a stand-in forums authority: "/login Blue\_Test@forums" asked it for "Blue\_Test"
// (UNKNOWN_USER); "/login Blue Test@forums" asked for "Blue Test" and logged in as Blue\_Test@forums.
test("LOG IN with a linked ID sends the plain name, and the kept answer matches the server's request for it", () => {
  assert.equal(loginLineOf("Blue\\_Comet@forums"), "/login Blue Comet@forums");
  assert.equal(loginLineOf("cycler@forums"), "/login cycler@forums");
  assert.equal(loginLineOf("under_score@forums"), "/login under_score@forums");
  assert.equal(loginNameOf(loginLineOf("Blue\\_Comet@forums")), "Blue Comet");
  assert.equal(loginNameOf("/login  Blue Comet@forums  "), "Blue Comet");
  // the server's request names the plain name: the kept password answers it at once after LOG IN
  const req = { username: "Blue Comet", failed: false, stored: true };
  assert.equal(keptAnswerFor(req, true, false, false, loginNameOf(loginLineOf("Blue\\_Comet@forums"))), "auto");
  // the chosen ID stays the platform's form (the setting stores it, the list matches on it)
  assert.deepEqual(communityChoiceOf("blue\\_comet@forums", ACCOUNT, [{ gid: "Blue\\_Comet@forums", linkedAt: 1, serverId: "page" }]), { kind: "linked", login: "Blue\\_Comet@forums" });
});

test("the team step: the login running, the teams, the sign-in for no account, else LOG IN", () => {
  const step = (loginRunning: boolean, needsLogin: boolean, accountLogin: boolean, accountsOffered: boolean) =>
    teamStepOf({ loginRunning, needsLogin, accountLogin, accountsOffered });
  assert.equal(step(true, true, true, true), "logging");
  assert.equal(step(false, false, true, true), "teams");
  assert.equal(step(false, false, false, true), "teams");
  // a guest or nobody signed in, browser or desktop: one act, the sign-in
  assert.equal(step(false, true, false, true), "account");
  // an account whose login did not go through: LOG IN
  assert.equal(step(false, true, true, true), "login");
  // no platform with accounts (community mode): LOG IN opens the chat's /login
  assert.equal(step(false, true, false, false), "login");
});

test("a signed-in account has a login in the browser as on the desktop; a guest none", () => {
  const cfg = config("io", "retrocycles.io");
  assert.equal(communityLoginOf(user("ana"), cfg), "ana@retrocycles.io");
  assert.equal(communityLoginOf(user("g-7f3a9c01", true), cfg), null);
});

test("a login at each join: every community server, with the exceptions", () => {
  const want = (needsLogin: boolean, choice: "account" | "linked" | "off", canKeep = true, declined = false, noGlobalIds = false) =>
    joinLoginWanted({ needsLogin, noGlobalIds, choice, canKeep, declined });
  // a server that needs a login: as before
  assert.equal(want(true, "account"), true);
  assert.equal(want(true, "linked", false, true), true);
  // one that lets anyone play: the account, and a linked ID where its password can be kept and the player did not say NOT NOW
  assert.equal(want(false, "account"), true);
  assert.equal(want(false, "linked"), true);
  assert.equal(want(false, "linked", false), false);
  assert.equal(want(false, "linked", true, true), false);
  // a server that said it checks no global IDs, and the setting off
  assert.equal(want(false, "account", true, false, true), false);
  assert.equal(want(false, "off"), false);
  assert.equal(want(true, "off"), false);
});

// the desktop client's "play as" (the login token's ID) follows the ID in use, also one that comes by itself
test("a first link with nothing chosen: the new ID is in use, and the platform plays as it", () => {
  const ids = [linked("new@forums")];
  const choice = communityChoiceOf(null, ACCOUNT, ids);
  assert.deepEqual(choice, { kind: "linked", login: "new@forums" });
  assert.deepEqual(playAsWanted(choice, ids), { gid: "new@forums" });
  // after the platform has it: no change
  assert.equal(playAsWanted(choice, [linked("new@forums", true)]), null);
  assert.equal(playAsWanted({ kind: "linked", login: "New@Forums" }, [linked("new@forums", true)]), null);
});

test("play as: the account in use clears a linked ID; off and an unknown list change nothing", () => {
  const ids = [linked("a@forums", true), linked("b@ct")];
  assert.deepEqual(playAsWanted({ kind: "account", login: ACCOUNT }, ids), { gid: null });
  assert.equal(playAsWanted({ kind: "account", login: ACCOUNT }, [linked("a@forums")]), null);
  assert.deepEqual(playAsWanted({ kind: "linked", login: "b@ct" }, ids), { gid: "b@ct" });
  assert.equal(playAsWanted({ kind: "off" }, ids), null);
  assert.equal(playAsWanted({ kind: "linked", login: "a@forums" }, null), null);
});

test("no team chosen again right after a team change", () => {
  assert.ok(!teamAgainWanted(10_000, 10_000 + TEAM_CHANGE_GAP_MS - 1));
  assert.ok(teamAgainWanted(10_000, 10_000 + TEAM_CHANGE_GAP_MS));
  assert.ok(teamAgainWanted(0, 1_000_000));
});

test("a login the game refuses: the page's own at a join ends, no chat; the player's press gets the chat", () => {
  // a server older than 0.2.8 (aa.login false), the page's own login: no "/login name@forums" in a chat
  assert.equal(refusedLoginStep({ auto: true, hasLogin: true, requestWaiting: false }), "failed");
  // a password request waits: its prompt is the login, for both
  assert.equal(refusedLoginStep({ auto: true, hasLogin: true, requestWaiting: true }), "wait");
  assert.equal(refusedLoginStep({ auto: false, hasLogin: true, requestWaiting: true }), "wait");
  // LOG IN pressed: the chat with the line
  assert.equal(refusedLoginStep({ auto: false, hasLogin: true, requestWaiting: false }), "chat");
  // a client with no aa.login: the /login line is its only way
  assert.equal(refusedLoginStep({ auto: true, hasLogin: false, requestWaiting: false }), "chat");
});
