// Server-sent events read by hand (src/platform/sse.ts): the event stream of a bearer session (messages.ts).
// `npm test` (node's runner, types stripped).
import { test } from "node:test";
import assert from "node:assert/strict";

const { sseParser } = await import("../src/platform/sse.ts");

test("the platform's stream: ready, a message with its id, the heartbeat left out", () => {
  const p = sseParser();
  const out = p.feed('retry: 3000\nevent: ready\ndata: {"after":12}\n\n: ping\n\nid: 13\nevent: message\ndata: {"id":13}\n\n');
  assert.deepEqual(out, [
    { event: "ready", data: '{"after":12}', id: null },
    { event: "message", data: '{"id":13}', id: "13" }
  ]);
  assert.equal(p.lastId(), "13");
  assert.equal(p.retry(), 3000);
});

test("pieces split anywhere, CRLF too: the same events", () => {
  const text = "id: 7\r\nevent: message\r\ndata: a\r\ndata: b\r\n\r\nevent: friends\r\ndata: {}\r\n\r\n";
  const whole = sseParser().feed(text);
  for (let cut = 1; cut < text.length; cut++) {
    const p = sseParser();
    assert.deepEqual([...p.feed(text.slice(0, cut)), ...p.feed(text.slice(cut))], whole, "cut at " + cut);
  }
  assert.deepEqual(whole, [
    { event: "message", data: "a\nb", id: "7" },
    { event: "friends", data: "{}", id: null }
  ]);
});

test("an event with no data is no event; one with no name is a message", () => {
  const p = sseParser();
  assert.deepEqual(p.feed("event: read\n\ndata: x\n\n"), [{ event: "message", data: "x", id: null }]);
});
