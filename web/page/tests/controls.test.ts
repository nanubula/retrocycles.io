// My controls (src/settings/controls.ts): the next step, matching, the run, caps.
import { test } from "node:test";
import assert from "node:assert/strict";
import { cleanConsole, consoleLineOk, CONTROLS_KEY, createControls, MAX_CONSOLE, MAX_CONTROLS, MAX_PROFILE_STEPS, MAX_STEPS, nextStep, parseControls, sameValue, serializeControls } from "../src/settings/controls.ts";
import type { Control, ControlHost, Step } from "../src/settings/controls.ts";

const step = (name: string, set: Record<string, string> = {}, more: Partial<Step> = {}): Step => ({ name, set, console: "", profile: "", ...more });

function rig() {
  const values: Record<string, string> = { PREDICT_OBJECTS: "0", START_CAM_1: "1", START_FOV_1: "90" };
  let profile = "main";
  const lines: string[] = [];
  const store: Record<string, string> = {};
  const host: ControlHost = {
    value: (n) => (n in values ? values[n] : null),
    set: (n, v) => void (values[n] = v),
    console: (l) => void lines.push(l),
    profile: () => profile,
    useProfile: (id) => void (profile = id),
    load: (k) => store[k] ?? null,
    save: (k, v) => {
      if (v === null) delete store[k];
      else store[k] = v;
    },
    changed: () => {}
  };
  let ids = 0;
  const c = createControls(host, () => "c" + ++ids);
  return { c, values, lines, store, setProfile: (p: string) => void (profile = p), profile: () => profile };
}

test("a toggle flips from whatever is on", () => {
  const r = rig();
  const t = r.c.add("flip", "predict", [step("off", { PREDICT_OBJECTS: "0" }), step("on", { PREDICT_OBJECTS: "1" })])!;
  assert.equal(t.n, 1);
  assert.equal(r.c.press(1), 1);
  assert.equal(r.values.PREDICT_OBJECTS, "1");
  assert.equal(r.c.press(1), 0);
  assert.equal(r.values.PREDICT_OBJECTS, "0");
  // changed in Settings meanwhile: the press still flips it
  r.values.PREDICT_OBJECTS = "1";
  r.c.press(1);
  assert.equal(r.values.PREDICT_OBJECTS, "0");
  // a value neither step has: on from the step run last (OFF)
  r.values.PREDICT_OBJECTS = "2";
  assert.equal(r.c.press(1), 1);
  // and with none run yet, the first step
  const s = rig();
  s.c.add("flip", "predict", [step("off", { PREDICT_OBJECTS: "0" }), step("on", { PREDICT_OBJECTS: "1" })]);
  s.values.PREDICT_OBJECTS = "2";
  assert.equal(s.c.press(1), 0);
});

test("a camera cycle goes on from the camera that is on", () => {
  const r = rig();
  r.c.add("cycle", "cam", [step("cam 1", { START_CAM_1: "1" }), step("cam 2", { START_CAM_1: "4" }), step("cam 3", { START_CAM_1: "5" })]);
  r.values.START_CAM_1 = "4";
  r.c.press(1);
  assert.equal(r.values.START_CAM_1, "5");
  r.c.press(1);
  assert.equal(r.values.START_CAM_1, "1");
});

test("numbers match as numbers", () => {
  assert.ok(sameValue("90.0", "90"));
  assert.ok(sameValue("Next\\ Kid", "Next Kid"));
  assert.ok(!sameValue(null, "0"));
  assert.ok(!sameValue("", "0"));
});

test("steps with console lines only go by the step run last", () => {
  const r = rig();
  r.c.add("cycle", "cfg", [step("one", {}, { console: "INCLUDE cam1.cfg" }), step("two", {}, { console: "INCLUDE cam2.cfg\nSAY hi" })]);
  r.c.press(1);
  r.c.press(1);
  r.c.press(1);
  assert.deepEqual(r.lines, ["INCLUDE cam1.cfg", "INCLUDE cam2.cfg", "SAY hi", "INCLUDE cam1.cfg"]);
});

test("the step run last wins when two steps match", () => {
  const c: Control = { id: "a", n: 1, name: "", kind: "cycle", steps: [step("a", { START_FOV_1: "90" }), step("b", { START_FOV_1: "90" }, { console: "X" }), step("c", { START_FOV_1: "100" })] };
  const host = { value: () => "90", profile: () => "main" };
  assert.equal(nextStep(c, host), 1);
  assert.equal(nextStep(c, host, 1), 2);
  assert.equal(nextStep(c, host, 2), 1); // last no longer matches: the first that does
  assert.equal(nextStep({ ...c, steps: [] }, host), -1);
});

test("profile steps: matched when that profile is on, the profile switched first", () => {
  const r = rig();
  r.c.add("profiles", "profiles", [step("fort", {}, { profile: "f1" }), step("sumo", {}, { profile: "s1" }), step("main", {}, { profile: "main" })]);
  r.setProfile("s1");
  r.c.press(1);
  assert.equal(r.profile(), "main");
  r.c.press(1);
  assert.equal(r.profile(), "f1");
  // a step's settings go after its profile
  const order: string[] = [];
  const c: Control = { id: "z", n: 2, name: "", kind: "cycle", steps: [step("x", { START_FOV_1: "80" }, { profile: "f1", console: "L" })] };
  const host: ControlHost = {
    value: () => null,
    set: () => void order.push("set"),
    console: () => void order.push("console"),
    profile: () => "main",
    useProfile: () => void order.push("profile"),
    load: () => null,
    save: () => {},
    changed: () => {}
  };
  const cc = createControls(host);
  cc.add(c.kind, c.name, c.steps);
  cc.press(1);
  assert.deepEqual(order, ["profile", "set", "console"]);
});

test("controls take the lowest free CONTROL_n, at most 16", () => {
  const r = rig();
  for (let i = 0; i < MAX_CONTROLS; i++) assert.ok(r.c.add("cycle", "c" + i, [step("a")]));
  assert.equal(r.c.add("cycle", "more", []), null);
  const third = r.c.list()[2];
  r.c.remove(third.id);
  assert.equal(r.c.add("flip", "again", [])!.n, 3);
  assert.equal(r.c.press(17), -1);
  assert.equal(parseControls(r.store[CONTROLS_KEY]).length, MAX_CONTROLS);
});

test("steps, sets and console boxes are capped and cleaned", () => {
  const r = rig();
  const many = Array.from({ length: 12 }, (_, i) => step("s" + i, { START_FOV_1: String(i) }));
  const c = r.c.add("cycle", "x", many)!;
  assert.equal(c.steps.length, MAX_STEPS);
  const long = "SAY " + "a".repeat(400);
  assert.equal(cleanConsole(long).length, MAX_CONSOLE);
  assert.equal(cleanConsole("PASSWORD secret\nSAY ok\n\n  password x"), "SAY ok");
  const parsed = parseControls(
    JSON.stringify([
      { id: "a", n: 1, name: "n", kind: "weird", steps: [{ name: "s", set: { PLAYER_1: "x", USER_1: "y", "rc.killFeed": "2", START_FOV_1: "1;QUIT", SHOW_HUD: "0", "rc.hudStyle": "classic" }, console: "", profile: "BAD ID" }] },
      { id: "b", n: 1, name: "same n", steps: [] },
      { id: "c", n: 99, name: "out of range", steps: [] }
    ])
  );
  assert.equal(parsed.length, 1);
  assert.equal(parsed[0].kind, "cycle");
  assert.deepEqual(parsed[0].steps[0], { name: "s", set: { SHOW_HUD: "0", "rc.hudStyle": "classic" }, console: "", profile: "" });
});

test("the saved list stays under the account's size", () => {
  const full: Control[] = Array.from({ length: MAX_CONTROLS }, (_, i) => ({
    id: "c" + i,
    n: i + 1,
    name: "c" + i,
    kind: "cycle",
    steps: Array.from({ length: MAX_STEPS }, (_, j) => step("s" + j, {}, { console: ("SAY " + "x".repeat(300)).slice(0, MAX_CONSOLE) }))
  }));
  const text = serializeControls(full);
  assert.ok(text.length <= 32000);
  assert.ok(parseControls(text).length >= 1);
});

test("an edit forgets the step run last", () => {
  const r = rig();
  const c = r.c.add("cycle", "cfg", [step("one", {}, { console: "A" }), step("two", {}, { console: "B" })])!;
  r.c.press(1);
  r.c.update(c.id, { steps: [step("one", {}, { console: "A" }), step("two", {}, { console: "B" })] });
  r.c.press(1);
  assert.deepEqual(r.lines, ["A", "A"]);
});

test("console boxes keep no login, account, device or remote-file line, saved or run", () => {
  assert.equal(cleanConsole("ADMIN_PASS x\nLOCAL_USER y\nRINCLUDE http://x/y.cfg\nUSER_1 z\nINCLUDE cam1.cfg\nSAY hi; PASSWORD p\nSINCLUDE cam2.cfg"), "INCLUDE cam1.cfg\nSINCLUDE cam2.cfg");
  assert.ok(consoleLineOk("START_CAM_1 3"));
  assert.ok(!consoleLineOk("start_cam_1 3;admin_pass x"));
  // a list edited elsewhere is cleaned as it is read, and the run checks each line again
  const r = rig();
  r.c.add("cycle", "c", [step("a", {}, { console: "INCLUDE a.cfg" }), step("b", {}, { console: "SAY b" })]);
  r.c.update(r.c.list()[0].id, { steps: [step("a", {}, { console: "RINCLUDE http://x/a.cfg\nINCLUDE a.cfg" }), step("b")] });
  r.c.press(1);
  assert.deepEqual(r.lines, ["INCLUDE a.cfg"]);
  const parsed = parseControls(JSON.stringify([{ id: "x1", n: 2, name: "x", kind: "cycle", steps: [{ name: "a", set: {}, console: "LOCAL_USER me\nSAY ok", profile: "" }] }]));
  assert.equal(parsed[0].steps[0].console, "SAY ok");
});

test("a profile cycle holds MAIN and all 8 profiles; other cycles 8 steps", () => {
  const r = rig();
  const nine = Array.from({ length: 9 }, (_, i) => step("", {}, { profile: i ? "p" + i : "main" }));
  const c = r.c.add("profiles", "", nine)!;
  assert.equal(c.steps.length, MAX_PROFILE_STEPS);
  assert.equal(parseControls(r.store[CONTROLS_KEY])[0].steps.length, 9);
  const d = r.c.add("cycle", "", nine)!;
  assert.equal(d.steps.length, MAX_STEPS);
});
