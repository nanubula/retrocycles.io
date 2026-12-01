// The desktop client's classic list from the platform (GET /v1/servers/community) and the fallback to the master servers:
// no answer in time, an error, an empty or too old list all ask the masters as before.
import test from "node:test";
import assert from "node:assert/strict";

const g = globalThis as unknown as Record<string, unknown>;
if (!g.location) g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
if (!g.window) g.window = { location: g.location, addEventListener: () => {}, removeEventListener: () => {}, setTimeout, clearTimeout, innerWidth: 1536 };
const { usableCommunityList, fetchCommunityList, COMMUNITY_LIST_MAX_AGE_S } = await import("../src/platform/communityList.ts");
const { requestMasterServers } = await import("../src/aa/host/interface.ts");

const server = { name: "0xff0000Fort", address: "203.0.113.5", port: 4534, players: 3, maxPlayers: 16, version: "0.2.9", release: "0.2.9-sty+ct+ap", lastAnsweredAt: "2026-12-01T12:00:00Z" };
const answer = (ageSeconds: number, servers: unknown[] = [server]) => ({ updatedAt: "2026-12-01T12:00:00Z", ageSeconds, mastersAt: "2026-12-01T12:00:00Z", servers });

test("a fresh list gives its servers as the game takes them", () => {
  assert.deepEqual(usableCommunityList(answer(30)), [
    { host: "203.0.113.5", port: 4534, name: "0xff0000Fort", players: 3, maxPlayers: 16, release: "0.2.9-sty+ct+ap" },
  ]);
});

test("a list too old, empty, or not a list is not used", () => {
  assert.equal(usableCommunityList(answer(COMMUNITY_LIST_MAX_AGE_S + 1)), null);
  assert.notEqual(usableCommunityList(answer(COMMUNITY_LIST_MAX_AGE_S)), null);
  assert.equal(usableCommunityList(answer(10, [])), null);
  assert.equal(usableCommunityList({ servers: [server] }), null); // no age
  assert.equal(usableCommunityList({ ageSeconds: 5, servers: "x" }), null);
  assert.equal(usableCommunityList(null), null);
  assert.equal(usableCommunityList("error"), null);
});

test("bad entries are left out, and a list of only bad entries is not used", () => {
  const bad = [{ ...server, port: 0 }, { ...server, port: 70000 }, { ...server, address: "" }, { ...server, address: 5 }, null];
  assert.equal(usableCommunityList(answer(5, bad)), null);
  const list = usableCommunityList(answer(5, [...bad, { address: "fort.example.org", port: 4540, players: -2, maxPlayers: "9" }]));
  assert.deepEqual(list, [{ host: "fort.example.org", port: 4540, name: "", players: 0, maxPlayers: 0, release: "" }]);
});

test("the fetch gives null on an error and on no answer in time, and ends the request", async () => {
  assert.equal(await fetchCommunityList(() => Promise.reject(new Error("503")), 1000), null);
  let aborted = false;
  const never = (signal: AbortSignal) =>
    new Promise<unknown>(() => {
      signal.addEventListener("abort", () => (aborted = true));
    });
  const started = Date.now();
  assert.equal(await fetchCommunityList(never, 50), null);
  assert.ok(Date.now() - started < 1000);
  assert.ok(aborted);
  assert.equal((await fetchCommunityList(() => Promise.resolve(answer(5)), 1000))?.length, 1);
});

// a game that takes the list (or not), recording what the page sends it
function fakeHost(lists: boolean) {
  const sent: string[] = [];
  (g.window as Record<string, unknown>).__rcDesktop = {
    requestMaster: (_f: unknown, refresh?: boolean) => sent.push(refresh ? "master refresh" : "master"),
    canListMaster: () => lists,
    showSavedMaster: () => sent.push("saved"),
    listMaster: (_f: unknown, servers: unknown[]) => sent.push("list " + servers.length),
  };
  return sent;
}
const settle = () => new Promise((r) => setTimeout(r, 0));
const one = usableCommunityList(answer(5))!;

test("the platform's list goes to the game, with the saved list shown while it comes", async () => {
  const sent = fakeHost(true);
  requestMasterServers(() => {}, false, () => Promise.resolve(one));
  assert.deepEqual(sent, ["saved"]);
  await settle();
  assert.deepEqual(sent, ["saved", "list 1"]);
});

test("no platform list: the game asks the master servers as before, REFRESH kept", async () => {
  for (const failed of [() => Promise.resolve(null), () => Promise.reject(new Error("down"))]) {
    const sent = fakeHost(true);
    requestMasterServers(() => {}, true, failed);
    await settle();
    assert.deepEqual(sent, ["saved", "master refresh"]);
  }
});

test("without the platform's list, or with a game that cannot take it, nothing changes", async () => {
  let sent = fakeHost(true);
  requestMasterServers(() => {}, false);
  assert.deepEqual(sent, ["master"]);
  sent = fakeHost(false);
  let asked = false;
  requestMasterServers(() => {}, false, () => ((asked = true), Promise.resolve(one)));
  await settle();
  assert.deepEqual(sent, ["master"]);
  assert.equal(asked, false);
});
