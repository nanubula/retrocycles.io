// The replay viewer's auto camera (components/tournaments/history/replay/director.ts): a round's shots
// planned from its events, ahead of them, never shorter than a few seconds, wide when nothing comes,
// with tronstats' order (cut, center, base, hole, kill) and its holds.
import { test } from "node:test";
import assert from "node:assert/strict";
import { planShots, shotAt } from "../src/components/tournaments/history/replay/director.ts";
import type { ReplayEvent, RoundFacts } from "../src/components/tournaments/history/replay/model.ts";
import { eventsOfPack, foldHoles, posAt, shownName, teamShownName, teamTint } from "../src/components/tournaments/history/replay/pure.ts";

const who = (id: number) => ({ id, name: "p" + id, colour: "#fff", side: null });

function kill(t: number, victim: number, killer = 99): ReplayEvent {
  return { key: "k" + t, t, kind: "kill", actor: who(killer), target: who(victim), team: null, lost: null, x: 0, y: 0 };
}

function facts(length: number, events: ReplayEvent[], zones: RoundFacts["zones"] = []): RoundFacts {
  return { length, start: 0, winner: null, score: { a: null, b: null }, events, zones, bounds: null, colours: { a: null, b: null } };
}

test("a quiet round is one wide shot", () => {
  const plan = planShots(facts(60, []));
  assert.equal(plan.length, 1);
  assert.equal(plan[0].subject, "wide");
  assert.equal(plan[0].from, 0);
  assert.equal(plan[0].to, 60);
});

test("the camera is on a cycle before it dies, and stays a moment after", () => {
  const plan = planShots(facts(60, [kill(30, 7)]));
  const at = shotAt(plan, 27);
  assert.equal(at?.subject, "p7");
  assert.deepEqual(at?.spec, { mode: "chase", player: 7 });
  assert.equal(shotAt(plan, 31)?.subject, "p7");
  assert.equal(shotAt(plan, 40)?.subject, "wide");
  // tronstats' lead: on it 4 s before
  assert.ok((at?.from ?? 99) <= 26);
});

test("the round opens wide", () => {
  const plan = planShots(facts(60, [kill(20, 3)]));
  assert.equal(shotAt(plan, 1)?.subject, "wide");
});

test("a base about to fall wins over a death at the same time", () => {
  const zones = [{ id: 4, x: 250, y: 50, radius: 40, side: "a" as const, fell: 40 }];
  const conquest: ReplayEvent = { key: "z4", t: 40, kind: "conquest", actor: null, target: null, team: "b", lost: "a", x: 250, y: 50 };
  const plan = planShots(facts(60, [kill(39, 5), conquest], zones));
  const at = shotAt(plan, 38);
  assert.equal(at?.subject, "z4");
  assert.equal(at?.spec.mode, "orbit");
});

test("no shot is shorter than 2.5 s, and shots tile the round", () => {
  const events = [kill(10, 1), kill(11, 2), kill(11.5, 3), kill(30, 4), kill(31, 4), kill(50, 6)];
  const plan = planShots(facts(70, events));
  for (const s of plan) assert.ok(s.to - s.from >= 2.5 - 1e-9 || plan.length === 1, s.subject + " " + (s.to - s.from));
  for (let i = 1; i < plan.length; i++) {
    assert.ok(Math.abs(plan[i].from - plan[i - 1].to) < 1e-9);
    assert.notEqual(plan[i].subject, plan[i - 1].subject);
  }
  assert.equal(plan[0].from, 0);
  assert.equal(plan[plan.length - 1].to, 70);
});

test("a death soon after another gets its lead-in, not the time after the first", () => {
  const plan = planShots(facts(40, [kill(10, 1), kill(12.5, 2)]));
  const second = plan.find((x) => x.subject === "p2");
  assert.ok(second, plan.map((x) => x.subject).join(" "));
  // the camera leaves the first 0.4 s after it: 2 s on the second before it dies, not 1
  assert.ok(12.5 - (second?.from ?? 99) >= 2 - 1e-9, "lead " + (12.5 - (second?.from ?? 99)));
  assert.ok((second?.from ?? 0) >= 10.4 - 1e-9);
});

test("a cut wins over a kill and starts 5 s before", () => {
  const cut: ReplayEvent = { key: "c", t: 30, kind: "cut", actor: who(3), target: who(8), team: "a", lost: null, x: 0, y: 0 };
  const plan = planShots(facts(60, [kill(29, 4), cut]));
  assert.equal(shotAt(plan, 26)?.subject, "p3");
  assert.equal(shotAt(plan, 26)?.why, "cut");
});

test("unrelated shots cut, the wide orbit glides", () => {
  const plan = planShots(facts(80, [kill(20, 1), kill(40, 2)]));
  const p1 = plan.find((s) => s.subject === "p1");
  assert.ok(p1 && p1.glide, "wide to a cycle glides");
  const both = planShots(facts(40, [kill(10, 1), kill(15, 2)]));
  const p2 = both.find((s) => s.subject === "p2");
  assert.ok(p2 && !p2.glide, "one cycle to another cuts");
});

test("with the arena's bounds a base shot looks out from behind the zone", () => {
  const zones = [{ id: 4, x: 250, y: 50, radius: 40, side: "a" as const, fell: 40 }];
  const conquest: ReplayEvent = { key: "z4", t: 40, kind: "conquest", actor: null, target: null, team: "b", lost: "a", x: 250, y: 50 };
  const f = { ...facts(60, [conquest], zones), bounds: { x0: 0, y0: 0, x1: 500, y1: 500 } };
  const spec = shotAt(planShots(f), 38)?.spec;
  // from behind the zone looking at the field (+y), on the zone and the cycles within 2.2 radii, 48 to 60 degrees down
  // going round it from the shot's start
  const start = shotAt(planShots(f), 38)?.from;
  assert.deepEqual(spec, { mode: "frame", players: [], dir: [0, 1], at: [250, 50], reach: 88, base: 40, behind: 20, pitch: 60, low: 48, margin: 15, min: 56, high: 128, spin: 3, spinAt: start });
});

test("a cycle near a base is watched from the base's orbit", () => {
  const zones = [{ id: 4, x: 250, y: 450, radius: 20, side: "b" as const, fell: null }];
  // cycle 5 of side a drives up to the base of side b: there from 9 s, dies at 20 s
  const path = [0, 250, 100, 0, 1, 30, 9, 250, 430, 1, 0, 0.0001];
  const f = facts(40, [kill(20, 5)], zones);
  f.paths = new Map([[5, path]]);
  f.sides = new Map([[5, "a" as const]]);
  const plan = planShots(f);
  assert.equal(shotAt(plan, 17)?.subject, "z4");
  assert.deepEqual(posAt(path, 1), [250, 130]);
});

test("names: merged by the pack's links or the roster without the clan tag", () => {
  assert.equal(shownName("plant", "merged", { plant: "over" }, []), "over");
  assert.equal(shownName("ct|kestrel", "merged", null, ["Kestrel", "Ana"]), "Kestrel");
  assert.equal(shownName("ct|kestrel", "recording", null, ["Kestrel"]), "ct|kestrel");
  assert.equal(shownName("0xff0000Ana", "merged", null, []), "Ana");
  assert.equal(teamShownName("Redemption 2022"), "Redemption");
  assert.equal(teamShownName("2022"), "2022");
  assert.equal(teamTint([15, 0, 0], "#000000"), "rgb(73,0,0)");
});

test("tronstats plays take the round file's clock from the kills", () => {
  const info = {
    serial: 1, length: 60, start: 0, ended: true, partial: false, map: "m", winner: null,
    teams: [{ id: 1, name: "Team gold", color: [255, 255, 0] as [number, number, number], scoreStart: 0, scoreEnd: 0 }],
    players: [{ id: 7, name: "wind", team: 1, color: [255, 255, 0] as [number, number, number] }],
    deaths: [{ t: 14, player: 7, killer: null, cause: "other" as const, x: 0, y: 0 }],
    zones: [], bounds: null
  };
  const out = eventsOfPack([{ t: 10, kind: "kill", target: "wind" }, { t: 5, kind: "cut", who: "wind", team: "Team gold" }], info, new Map([[1, "a" as const]]));
  assert.equal(out.length, 1);
  assert.equal(out[0].t, 9);
  assert.equal(out[0].actor?.id, 7);
  assert.equal(out[0].team, "a");
});

test("both bases pressed at once: the split view, a cut away from it", () => {
  const zones = [
    { id: 1, x: 250, y: 50, radius: 40, side: "a" as const, fell: null },
    { id: 2, x: 250, y: 450, radius: 40, side: "b" as const, fell: null }
  ];
  // two of side b in a's ring and two of side a in b's ring from 40 s (after the opening's centers)
  const still = (x: number, y: number) => [40, x, y, 0, 1, 0, 60, x, y, 0, 1, 0];
  const paths = new Map<number, number[]>([
    [1, still(250, 60)],
    [2, still(260, 50)],
    [3, still(250, 440)],
    [4, still(240, 450)]
  ]);
  const sides = new Map<number, "a" | "b">([
    [1, "b"],
    [2, "b"],
    [3, "a"],
    [4, "a"]
  ]);
  const plan = planShots({ ...facts(60, [], zones), paths, sides });
  // before anyone reaches a base: the opening, from the side
  assert.equal(shotAt(plan, 20)?.subject, "open");
  const at = shotAt(plan, 48);
  assert.equal(at?.subject, "split");
  assert.deepEqual(at?.spec, { mode: "split", a: [250, 50, 40, 0, 1], b: [250, 450, 40, 0, 1] });
  assert.equal(at?.glide, false);
});

test("a hole's own death is the hole's line; a frag at a hole stays", () => {
  const ev = (key: string, t: number, kind: ReplayEvent["kind"], actor: number | null, target: number | null): ReplayEvent => ({
    key,
    t,
    kind,
    actor: actor !== null ? who(actor) : null,
    target: target !== null ? who(target) : null,
    team: null,
    lost: null,
    x: 0,
    y: 0
  });
  const events = [
    ev("h1", 50, "hole", 3, null),
    ev("d1", 50.2, "suicide", null, 3),
    ev("h2", 80, "hole", 4, null),
    ev("d2", 80, "teamkill", 5, 4),
    ev("h3", 90, "hole", 6, null),
    ev("k3", 90, "kill", 7, 6),
    ev("d4", 120, "suicide", null, 3)
  ];
  assert.deepEqual(
    foldHoles(events).map((e) => e.key),
    ["h1", "h2", "h3", "k3", "d4"]
  );
});

// two teams of two driving at each other from their bases (40 a second, states every second); after `turn`
// seconds the ones in `on` keep going to the other base, the rest turn away along x
function opening(on: number[], turn = 6, events: ReplayEvent[] = []) {
  const zones = [
    { id: 1, x: 250, y: 50, radius: 40, side: "a" as const, fell: null },
    { id: 2, x: 250, y: 450, radius: 40, side: "b" as const, fell: null }
  ];
  const sides = new Map<number, "a" | "b">([
    [1, "a"],
    [2, "a"],
    [3, "b"],
    [4, "b"]
  ]);
  const paths = new Map<number, number[]>();
  for (const [id, side] of sides) {
    const x = id % 2 ? 240 : 260;
    const dir = side === "a" ? 1 : -1;
    const states: number[] = [];
    let y = side === "a" ? 60 : 440;
    let px = x;
    for (let t = 0; t <= 40; t++) {
      const away = t >= turn && !on.includes(id);
      states.push(t, px, y, away ? (id % 2 ? -1 : 1) : 0, away ? 0 : dir, 40);
      if (away) px += (id % 2 ? -1 : 1) * 40;
      else y += dir * 40;
      px = Math.max(5, Math.min(495, px));
      y = Math.max(5, Math.min(495, y));
    }
    paths.set(id, states);
  }
  return { ...facts(40, events, zones), bounds: { x0: 0, y0: 0, x1: 500, y1: 500 }, paths, sides };
}

test("the opening: from the side on the cycles that go forward, side a's base on the left, until a center", () => {
  const plan = planShots(opening([]));
  const first = shotAt(plan, 1);
  assert.equal(first?.subject, "open");
  assert.equal(first?.spec.mode, "frame");
  if (first?.spec.mode === "frame") {
    // the line between the bases is +y: looking along -x puts b on the right
    assert.deepEqual(first.spec.dir, [-1, 0]);
    assert.deepEqual(first.spec.players, [1, 2, 3, 4]);
    // on the line through the middle between the bases: it never moves to the side
    assert.deepEqual(first.spec.at, [250, 250]);
  }
  // no center: it stays on them
  assert.equal(shotAt(plan, 12)?.subject, "open");
});

// a center as tronstats records it
const centerAt = (t: number, id: number): ReplayEvent => ({ key: "c" + id, t, kind: "center", actor: who(id), target: null, team: null, lost: null, x: 0, y: 0 });

test("a center from each team at once: the split view on both, side a's on the left", () => {
  const plan = planShots(opening([1, 3], 6, [centerAt(9, 1), centerAt(9, 3)]));
  const pair = plan.find((s) => s.subject === "pair");
  assert.ok(pair, plan.map((s) => s.subject).join(" "));
  assert.deepEqual(pair?.spec, { mode: "split", chase: [1, 3] });
  assert.equal(pair?.glide, false);
  // until both centers are over, not the first one's end
  const ends = plan.filter((x) => x.subject === "p1" || x.subject === "p3").map((x) => x.from);
  for (const e of ends) assert.ok(e >= (pair?.to ?? 0) - 1e-9, "a single chase inside the pair at " + e);
});

test("a hole from each side far apart in time: no split view", () => {
  const hole = (t: number, id: number): ReplayEvent => ({ key: "h" + id, t, kind: "hole", actor: who(id), target: null, team: null, lost: null, x: 0, y: 0 });
  const plan = planShots(opening([], 6, [hole(9, 1), hole(30, 3)]));
  assert.ok(!plan.some((s) => s.subject === "pair"), plan.map((s) => s.subject).join(" "));
});

test("centers found from the paths only: no split view", () => {
  const plan = planShots(opening([1, 3]));
  assert.ok(!plan.some((s) => s.subject === "pair"), plan.map((s) => s.subject).join(" "));
});

test("one center: the camera follows it", () => {
  const plan = planShots(opening([2]));
  assert.ok(plan.some((s) => s.subject === "p2" && s.spec.mode === "chase"), plan.map((s) => s.subject).join(" "));
  assert.ok(!plan.some((s) => s.subject === "pair"));
});

