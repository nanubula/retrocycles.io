import test from "node:test";
import assert from "node:assert/strict";

// servers.ts reads the page's address when it loads (links.ts)
const g = globalThis as unknown as Record<string, unknown>;
if (!g.location) g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
if (!g.window) g.window = { location: g.location, addEventListener: () => {}, removeEventListener: () => {}, setTimeout, clearTimeout, innerWidth: 1536 };
const { toView } = await import("../src/servers.ts");

test("a tournament's relay on the platform's board is to watch, every other server is not", () => {
  const relay = { name: "Ladle relay 1", url: "wss://nj.example/signal/relay1", description: "Watch Ladle 184 here. Watchers only.", serverId: "l184-relay-1", watchOnly: true, lobby: { humans: 3, maxPlayers: 32 } };
  const v = toView(relay, null);
  assert.equal(v.watch, true);
  assert.equal(v.humans, 3);
  assert.equal(toView({ ...relay, watchOnly: undefined }, null).watch, false);
  assert.equal(toView({ name: "Fort", url: "wss://a.example/signal", description: "" }, null).watch, false);
});
