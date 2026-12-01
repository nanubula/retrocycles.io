// A staff warning the room shows (its player_notice command): a server line in the room's red, marked staff, so the
// chat draws it strongly and the compact view keeps it (src/chat/sort.ts). `npm test` (node's runner, types stripped).
import { test } from "node:test";
import assert from "node:assert/strict";

(globalThis as { localStorage?: unknown }).localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };
const g = globalThis as unknown as Record<string, unknown>;
if (!g.window) g.window = { setTimeout, clearTimeout };
if (!g.location) g.location = { search: "", pathname: "/", hostname: "retrocycles.invalid", href: "https://retrocycles.invalid/", origin: "https://retrocycles.invalid" };

const { sortConsole } = await import("../src/chat/sort.ts");

test("the room's warning line is a staff server line in its colour", () => {
  const e = sortConsole("0xff4040Warning from the Retrocycles staff: Keep the chat friendly.", 0)!;
  assert.equal(e.kind, "server");
  assert.equal(e.staff, true);
  assert.equal(e.text, "Warning from the Retrocycles staff: Keep the chat friendly.");
  assert.equal(e.runs?.[0]?.color, "#ff4040");
});

test("other server lines are not staff lines", () => {
  const e = sortConsole("Admin: The server will be restarted in 30s.", 0)!;
  assert.equal(e.kind, "server");
  assert.equal(e.staff, undefined);
  const said = sortConsole("Tove: Warning from the Retrocycles staff: fake", 0);
  assert.notEqual(said?.staff, true);
});

test("on a server that is not ours the same words are a plain server line", async () => {
  const { filterEntry } = await import("../src/chat/useChat.ts");
  const e = filterEntry(sortConsole("0xff4040Warning from the Retrocycles staff: Keep the chat friendly.", 0)!);
  assert.equal(e.kind, "server");
  assert.equal(e.staff, undefined);
  assert.equal(e.text, "Warning from the Retrocycles staff: Keep the chat friendly.");
});
