// The list when servers.json cannot be read or is empty: the desktop client shows no developer entries ("this host",
// the local test server), the browser page keeps its own host.
import { test } from "node:test";
import assert from "node:assert/strict";
const g = globalThis as unknown as { window?: unknown; location?: unknown; fetch: typeof fetch };
// servers.ts reads the page address when it loads (links.ts)
g.location ??= { search: "", hash: "", pathname: "/", href: "http://localhost/", origin: "http://localhost", hostname: "localhost" };
const { FALLBACK_SERVERS, fallbackServers, loadServers } = await import("../src/servers.ts");

function withWindow<T>(desktop: boolean, run: () => T): T {
  const had = "window" in g;
  const old = g.window;
  g.window = desktop ? { __rcDesktop: {} } : {};
  try {
    return run();
  } finally {
    if (had) g.window = old;
    else delete g.window;
  }
}

test("the desktop client has no fallback entries", () => {
  assert.deepEqual(withWindow(true, () => fallbackServers()), []);
});

test("the browser page falls back to its own host", () => {
  assert.deepEqual(withWindow(false, () => fallbackServers()), FALLBACK_SERVERS);
});

test("an empty servers.json on the desktop gives an empty list", async () => {
  const oldFetch = g.fetch;
  g.fetch = (async () => new Response("[]", { status: 200 })) as typeof fetch;
  const had = "window" in g;
  const old = g.window;
  g.window = { __rcDesktop: {} };
  try {
    const got = await loadServers();
    assert.deepEqual(got, { list: [], ok: false });
  } finally {
    g.fetch = oldFetch;
    if (had) g.window = old;
    else delete g.window;
  }
});
