// The replay feed's lines (replay/parts.tsx feedLine, Feed): every kind reads the same way, who in their color, a verb
// in the past tense, what (a player or a team) in its color, and the points as "+N" at the end, the same for a kill,
// a base and a round. A line without points has no "+N".
import { test } from "node:test";
import assert from "node:assert/strict";
import type { ReplayEvent, Side, SideLook, Who } from "../src/components/tournaments/history/replay/model.ts";

// the page modules read the location and the storage as they load
const g = globalThis as unknown as Record<string, unknown>;
if (!g.location) g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
if (!g.localStorage) g.localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };
if (!g.window) g.window = { location: g.location, localStorage: g.localStorage, addEventListener: () => {}, removeEventListener: () => {}, setTimeout, clearTimeout, innerWidth: 1536 };

const { createElement } = await import("react");
const { renderToStaticMarkup } = await import("react-dom/server");
const { Feed, feedLine, feedText } = await import("../src/components/tournaments/history/replay/parts.tsx");

const Pip: Who = { id: 1, name: "Pip", colour: "#ff0000", side: "a" };
const Wren: Who = { id: 2, name: "Wren", colour: "#0000ff", side: "b" };
const hall: Who = { id: 3, name: "Kestrel", colour: "#ff8800", side: "a" };
const sides: Record<Side, SideLook> = {
  a: { side: "a", team: null, name: "KST", tag: "KST", colour: "#ffcc00" },
  b: { side: "b", team: null, name: "VEXA", tag: "VEXA", colour: "#00ccff" }
};
const look = (w: Who) => ({ name: w.name, colour: w.colour });
const ev = (e: Partial<ReplayEvent> & { kind: ReplayEvent["kind"] }): ReplayEvent => ({ key: e.kind + String(e.t ?? 0), t: 1, actor: null, target: null, team: null, lost: null, x: null, y: null, ...e });

// each kind: the event, its line as text, who and what in their colors (in order), and the points
const KINDS: [string, ReplayEvent, string, string[], string | null][] = [
  ["kill", ev({ kind: "kill", actor: Pip, target: Wren, points: 2 }), "Pip killed Wren +2", ["#ff0000", "#0000ff"], "+2"],
  ["kill without points", ev({ kind: "kill", actor: Pip, target: Wren }), "Pip killed Wren", ["#ff0000", "#0000ff"], null],
  ["conquest", ev({ kind: "conquest", team: "a", lost: "b", points: 4 }), "KST conquered VEXA's base +4", ["#ffcc00", "#00ccff"], "+4"],
  ["conquest of a base of no side", ev({ kind: "conquest", teams: [{ name: "Gold", colour: "#ffdd00" }, { name: "Blue", colour: "#0044ff" }], points: 1 }), "Gold, Blue conquered a base +1", ["#ffdd00", "#0044ff"], "+1"],
  ["win", ev({ kind: "win", team: "a", points: 6 }), "KST won the round +6", ["#ffcc00"], "+6"],
  ["cut", ev({ kind: "cut", actor: Pip, target: Wren, team: "a" }), "Pip cut Wren", ["#ff0000", "#0000ff"], null],
  ["hole for a teammate", ev({ kind: "hole", actor: Pip, by: hall, team: "a", ok: true }), "Pip holed for Kestrel", ["#ff0000", "#ff8800"], null],
  ["hole of no use", ev({ kind: "hole", actor: Pip, team: "a", ok: false }), "Pip holed", ["#ff0000"], null],
  ["center", ev({ kind: "center", actor: Pip, team: "a", ok: true }), "Pip centered", ["#ff0000"], null],
  ["center missed", ev({ kind: "center", actor: Pip, team: "a", ok: false }), "Pip missed the center", ["#ff0000"], null],
  ["suicide", ev({ kind: "suicide", target: Wren }), "Wren crashed", ["#0000ff"], null],
  ["teamkill", ev({ kind: "teamkill", actor: hall, target: Pip, points: -1 }), "Pip crashed", ["#ff0000"], null],
  ["death", ev({ kind: "death", target: Wren }), "Wren crashed", ["#0000ff"], null]
];

const plain = (html: string) => html.replace(/<[^>]+>/g, "").replace(/&#x27;|&#39;/g, "'");

for (const [name, e, text, colours, pts] of KINDS) {
  test("the feed line of a " + name + ": who, verb, what, points", () => {
    const html = renderToStaticMarkup(createElement(Feed, { events: [e], now: e.t, sides, look }));
    // the sentence, then the points in their own element at the end
    assert.equal(plain(html), text.replace(/ ([+-]\d+)$/, "$1"));
    const say = /<span class="rp-fd-say">(.*?)<\/span>(?=<span class="rp-fd-pts">|<\/li>)/.exec(html);
    assert.ok(say, html);
    assert.deepEqual([...say[1].matchAll(/color:\s*(#[0-9a-f]{6})/g)].map((m) => m[1]), colours);
    const shown = /<span class="rp-fd-pts">([^<]*)<\/span><\/li>/.exec(html);
    assert.equal(shown ? shown[1] : null, pts);
    // the timeline's marks say the same
    assert.equal(feedText(feedLine(e, sides), look), text);
  });
}

test("a negative score keeps its own sign", () => {
  assert.equal(feedText(feedLine(ev({ kind: "kill", actor: Pip, target: Wren, points: -2 }), sides), look), "Pip killed Wren -2");
});
