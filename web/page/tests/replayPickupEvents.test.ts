// The replay viewer on pickup matches: tronstats' points on the round's kills
// and bases, the points of teams without a side folded per moment, and the sumo camera (a slow orbit closing in,
// no chase on a death) (replay/pure.ts withKillPoints, eventsOfPack; replay/director.ts isSumo, wideSpec, planShots).
import { test } from "node:test";
import assert from "node:assert/strict";
import { eventsOfPack, withKillPoints, type PackEvent } from "../src/components/tournaments/history/replay/pure.ts";
import { openingCam } from "../src/components/tournaments/history/replay/prefs.ts";
import { gameKind, isSumo, planShots, ringDistance, ringShare, sumoDistance, sumoSpec, sumoZone, wideSpec, zoneRadiusAt, SUMO_FOV, SUMO_LEAST, SUMO_RING, SUMO_TURN, WIDE_ZOOM } from "../src/components/tournaments/history/replay/director.ts";
import type { ReplayEvent, RoundFacts, Side } from "../src/components/tournaments/history/replay/model.ts";
import type { RoundInfo } from "../src/aa/types.ts";

function info(): RoundInfo {
  return {
    serial: 1,
    length: 80,
    start: 0,
    ended: true,
    partial: false,
    map: "",
    winner: null,
    teams: [
      { id: 1, name: "Team gold", color: [255, 200, 0], scoreStart: 0, scoreEnd: 30 },
      { id: 2, name: "Team ugly", color: [0, 255, 255], scoreStart: 0, scoreEnd: 0 },
      { id: 3, name: "marlo", color: [255, 0, 0], scoreStart: 0, scoreEnd: 0 }
    ],
    players: [
      { id: 10, name: "Pell", team: 1, color: [15, 15, 0] },
      { id: 11, name: "Tamsin", team: 1, color: [15, 0, 0] },
      { id: 12, name: "biscuit", team: 2, color: [0, 15, 15] },
      { id: 14, name: "Quillon", team: 2, color: [0, 9, 9] },
      { id: 13, name: "Marlo", team: 3, color: [15, 0, 0] }
    ],
    deaths: [
      { t: 20, player: 12, killer: 11, cause: "frag", x: 0, y: 0 },
      { t: 40, player: 10, killer: 12, cause: "frag", x: 0, y: 0 }
    ],
    zones: [],
    bounds: null
  };
}

const who = (id: number, name: string) => ({ id, name, colour: "#fff", side: null });

function kills(): ReplayEvent[] {
  return [
    { key: "d0", t: 20, kind: "kill", actor: who(11, "Tamsin"), target: who(12, "biscuit"), team: null, lost: null, x: 0, y: 0 },
    { key: "d1", t: 40, kind: "kill", actor: who(12, "biscuit"), target: who(10, "Pell"), team: null, lost: null, x: 0, y: 0 }
  ];
}

test("a kill takes tronstats' points: the same victim near the same time, on the round file's clock", () => {
  // tronstats counts from the release, 2 s after the round file's start
  const list: PackEvent[] = [
    { t: 18, kind: "kill", who: "Tamsin", target: "biscuit", points: 30 },
    { t: 38.4, kind: "kill", who: "biscuit", target: "Pell", points: 25 }
  ];
  const out = withKillPoints(kills(), list, info());
  assert.deepEqual(
    out.map((e) => e.points),
    [30, 25]
  );
  // no points in the pack: the events as they were
  assert.equal(withKillPoints(kills(), [{ t: 18, kind: "kill", target: "biscuit" }], info())[0].points, undefined);
});

test("a side's base taken takes tronstats' points; teams without a side get one line a moment", () => {
  const sides = new Map<number, Side>([
    [1, "a"],
    [2, "b"]
  ]);
  const base: ReplayEvent = { key: "z1", t: 50, kind: "conquest", actor: null, target: null, team: "a", lost: "b", x: 0, y: 0 };
  const list: PackEvent[] = [{ t: 51, kind: "conquest", team: "Team gold", points: 4 }];
  assert.equal(withKillPoints([base], list, info(), sides)[0].points, 4);

  const many: PackEvent[] = [
    { t: 33.5, kind: "conquest", team: "Team gold", points: 20 },
    { t: 33.5, kind: "conquest", team: "Team ugly", points: 20 },
    { t: 33.5, kind: "conquest", team: "marlo", points: 20 },
    { t: 50, kind: "conquest", team: "Team ugly", points: 30 }
  ];
  const out = eventsOfPack(many, info(), new Map());
  assert.equal(out.length, 2);
  assert.deepEqual(
    out[0].teams?.map((x) => x.name),
    ["Team gold", "Team ugly", "Marlo"] // a team of one is named as its player
  );
  assert.equal(out[0].points, 20);
  assert.equal(out[1].points, 30);
  // a side's conquest is the round file's own: not a second line
  assert.equal(eventsOfPack(many, info(), sides).length, 1);
});

test("isSumo: team sumo, sumobar and a device's sumo, not the 1v1 rooms", () => {
  for (const m of ["tst", "sbt", "pickup-tst", "Team Sumo", "sumobar", "sumo", "Chicago Sumobar"]) assert.equal(isSumo(m), true, m);
  for (const m of ["fort", "qp-ffa", "private-sumo", "fortress", "deathmatch", "", null]) assert.equal(isSumo(m), false, String(m));
});

test("gameKind: the mode first, else the server's name", () => {
  assert.equal(gameKind("sumo", "Some Server"), "sumo");
  assert.equal(gameKind("sbt", ""), "sumo");
  assert.equal(gameKind("fortress", "Chicago Sumobar"), "fortress");
  assert.equal(gameKind("qp-fort", null), "fortress");
  assert.equal(gameKind("fort", null), "fortress");
  assert.equal(gameKind("deathmatch", "Sumo Lovers"), "other");
  assert.equal(gameKind("private-sumo", null), "other");
  assert.equal(gameKind("", "Chicago Sumobar"), "sumo");
  assert.equal(gameKind(null, "Open Fortress US"), "fortress");
  assert.equal(gameKind(null, "Snake Survival"), "other");
});

test("openingCam: FOLLOW for a game that is not sumo or fortress, unless the viewer chose", () => {
  const none = { cam: "auto" as const, camSet: false };
  assert.equal(openingCam(none, false, "other"), "follow");
  assert.equal(openingCam(none, false, "sumo"), "auto");
  assert.equal(openingCam(none, false, "fortress"), "auto");
  assert.equal(openingCam(none, true, "other"), "auto");
  assert.equal(openingCam({ cam: "auto", camSet: true }, false, "other"), "auto");
  assert.equal(openingCam({ cam: "wide", camSet: true }, false, "sumo"), "wide");
});

function facts(sumo: boolean, events: ReplayEvent[]): RoundFacts {
  return { length: 80, start: 0, winner: null, score: { a: null, b: null }, events, zones: [], bounds: { x0: 0, y0: 0, x1: 200, y1: 200 }, colours: { a: null, b: null }, sumo };
}

test("sumo: the wide orbit closes in and is the whole round; a death takes no chase", () => {
  const wide = wideSpec({ bounds: { x0: 0, y0: 0, x1: 200, y1: 200 }, sumo: true });
  assert.equal(wide.mode, "orbit");
  assert.deepEqual("zoom" in wide ? wide.zoom : null, WIDE_ZOOM);
  assert.ok(wide.mode === "orbit" && wide.speed === SUMO_TURN.speed && wide.angle === SUMO_TURN.angle && wide.spinAt === 0);
  assert.equal("zoom" in wideSpec({ bounds: null, sumo: false }), false);
  const plan = planShots(facts(true, kills()));
  assert.deepEqual(
    plan.map((s) => s.subject),
    ["wide"]
  );
  // other modes: a death still has its shot
  assert.ok(planShots(facts(false, kills())).some((s) => s.subject !== "wide"));
});

test("sumo: tronstats' points for teams in the zone take no base shot", () => {
  const zone = { id: 900, x: 100, y: 100, radius: 40, side: null, fell: null };
  const points: ReplayEvent = { key: "q1", t: 30, kind: "conquest", actor: null, target: null, team: null, lost: null, x: null, y: null, points: 20, teams: [{ name: "Team gold", colour: "#fc0" }] };
  const f = { ...facts(true, [points]), zones: [zone] };
  assert.deepEqual(
    planShots(f).map((s) => s.subject),
    ["wide"]
  );
});

test("sumo: the orbit goes round the zone, its ring 60% of the picture at the start, closing in slowly", () => {
  // a team sumo zone as the pickup rooms make it: 70.7 units, shrinking 0.71 a second
  const zone = { id: 900, x: 85, y: 85, radius: 70.7, side: null, fell: null, radii: [0, 70.7, -0.7071, 44.3, 39.37, -0.7071] };
  assert.ok(Math.abs(zoneRadiusAt(zone, 0) - 70.7) < 1e-9);
  assert.ok(Math.abs(zoneRadiusAt(zone, 60) - (39.37 - 0.7071 * 15.7)) < 1e-6);
  assert.equal(zoneRadiusAt(zone, 500), 0);
  const spec = wideSpec({ bounds: { x0: 0, y0: 0, x1: 300, y1: 300 }, sumo: true, zones: [zone], length: 99 });
  assert.ok(spec.mode === "orbit" && spec.speed === SUMO_TURN.speed && spec.angle === SUMO_TURN.angle && spec.spinAt === 0);
  assert.ok(spec.mode === "orbit" && spec.x === 85 && spec.y === 85 && spec.zoom && spec.fov === SUMO_FOV);
  if (spec.mode !== "orbit" || !spec.zoom || spec.radius === undefined || spec.height === undefined) return;
  const d0 = Math.hypot(spec.radius, spec.height);
  const at = (t: number) => d0 * (spec.zoom![0] + (1 - spec.zoom![0]) * Math.exp(-t / spec.zoom![1]));
  // 60% of the height at the start; the engine's curve within 15% of the distance wanted over the round
  assert.ok(Math.abs(ringShare(d0, 70.7) - SUMO_RING[0]) < 0.01);
  for (const t of [10, 30, 60, 90]) assert.ok(Math.abs(at(t) / sumoDistance(zone, t) - 1) < 0.15, "t " + t);
  // never nearer than the view of a ring of 30% of the first radius at 80% of the height
  assert.ok(sumoDistance(zone, 99) >= ringDistance(70.7 * SUMO_LEAST, SUMO_RING[1]) - 1e-6);
  // a zone with no radius track (an older client): its first radius all round; the same picture for any size
  const big = sumoSpec({ x: 0, y: 0, radius: 60 });
  const small = sumoSpec({ x: 0, y: 0, radius: 30 });
  assert.ok(big.mode === "orbit" && small.mode === "orbit" && Math.abs((big.radius ?? 0) / (small.radius ?? 1) - 2) < 1e-6);
  // a team's base is no sumo zone; the Wide camera (no sumo) stays wide
  assert.equal(sumoZone([{ ...zone, side: "a" }]), null);
  assert.equal("zoom" in wideSpec({ bounds: null, zones: [zone] }), false);
});
