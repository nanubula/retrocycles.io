import test from "node:test";
import assert from "node:assert/strict";

// servers.ts reads the page's address when it loads (links.ts)
const g = globalThis as unknown as Record<string, unknown>;
if (!g.location) g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
if (!g.window) g.window = { location: g.location, addEventListener: () => {}, removeEventListener: () => {}, setTimeout, clearTimeout, innerWidth: 1536 };
const { toView } = await import("../src/servers.ts");
const { masterEntries } = await import("../src/aa/host/interface.ts");

const entry = (lobby: Record<string, unknown>) => ({ name: "Fort", url: "wss://a.example/signal", description: "", lobby });

test("a server that sends CYCLE_RUBBER shows it, 0 included", () => {
  assert.equal(toView(entry({ rubber: 5 }), null).rubber, 5);
  assert.equal(toView(entry({ rubber: 2.5 }), null).rubber, 2.5);
  assert.equal(toView(entry({ rubber: 0 }), null).rubber, 0);
});

test("a stock server sends no rubber, and nothing is invented", () => {
  assert.equal(toView(entry({}), null).rubber, null);
  assert.equal(toView({ name: "Fort", url: "wss://a.example/signal", description: "" }, null).rubber, null);
  for (const bad of [-1, "5", null, NaN, Infinity]) assert.equal(toView(entry({ rubber: bad }), null).rubber, null, String(bad));
});

test("the desktop client's classic list passes the rubber on when the game has it", () => {
  const base = { name: "Fort", host: "203.0.113.5", port: 4534, players: 2, maxPlayers: 16, ping: 40, reachable: true, release: "0.2.9" };
  const [ours, stock] = masterEntries([{ ...base, rubber: 7.5 }, base]);
  assert.equal(ours.lobby?.rubber, 7.5);
  assert.equal(stock.lobby?.rubber, undefined);
  assert.equal(toView(stock, null).rubber, null);
});
