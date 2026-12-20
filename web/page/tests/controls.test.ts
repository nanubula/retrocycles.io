// My controls (src/settings/controls.ts): the next step, matching, the run, caps.
import { test } from "node:test";
import assert from "node:assert/strict";
import { addColumn, AUTO_NAME_MAX, autoName, cleanConsole, consoleLineOk, controlColumns, CONTROLS_KEY, copyLast, createControls, fillStep, freshSteps, MAX_CONSOLE, MAX_CONTROLS, MAX_PROFILE_STEPS, MAX_SETS, MAX_STEPS, nextStep, parseControls, removeColumn, sameValue, serializeControls } from "../src/settings/controls.ts";
import type { Control, ControlHost, ControlWords, Step } from "../src/settings/controls.ts";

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

// ---- the editor's table (myControls.tsx) ----

const words: ControlWords = {
  label: (n) => ({ START_FOV_1: "FIELD OF VIEW", PREDICT_OBJECTS: "PREDICT OBJECTS", START_CAM_1: "START CAMERA" })[n] ?? n,
  value: (n, v) => (n === "START_FOV_1" ? v + "°" : n === "PREDICT_OBJECTS" ? (v === "1" ? "ON" : "OFF") : v),
  profile: (id) => (id === "main" ? "MAIN" : id.toUpperCase()),
  profileKey: "PROFILE",
  presses: (n) => n + " PRESSES"
};

test("columns are the settings of all presses, in the order they first come", () => {
  assert.deepEqual(controlColumns([step("", { START_CAM_1: "1" }), step("", { START_FOV_1: "90", START_CAM_1: "4" }), step("")]), ["START_CAM_1", "START_FOV_1"]);
  assert.deepEqual(controlColumns([]), []);
});

test("the automatic name: the column that changes and each press's value there, short", () => {
  assert.equal(autoName([step("", { PREDICT_OBJECTS: "0" }), step("", { PREDICT_OBJECTS: "1" })], words), "PREDICT OBJECTS  OFF ⇄ ON");
  assert.equal(autoName([step("", {}, { profile: "main" }), step("", {}, { profile: "fort" })], words), "PROFILE  MAIN ⇄ FORT");
  assert.equal(autoName([step("", { START_FOV_1: "90" }), step("", { START_FOV_1: "110" })], words), "FIELD OF VIEW  90° ⇄ 110°");
  // the first column that changes leads; no list of the others
  const fov = [step("", { START_CAM_1: "1", START_FOV_1: "90" }), step("", { START_CAM_1: "1", START_FOV_1: "110" })];
  assert.equal(autoName(fov, words), "FIELD OF VIEW  90° ⇄ 110°");
  // too long for 32: the presses' numbers, then their count
  const three = [step("", { START_FOV_1: "90" }), step("", { START_FOV_1: "110" }), step("", { START_FOV_1: "100" }), step("", { START_FOV_1: "70" })];
  assert.equal(autoName(three, words), "FIELD OF VIEW  1 → 2 → 3 → 4");
  const nine = Array.from({ length: 9 }, (_, i) => step("", { START_FOV_1: String(60 + i * 10) }));
  assert.equal(autoName(nine, words), "FIELD OF VIEW  9 PRESSES");
  for (const x of [three, nine, fov]) assert.ok(autoName(x, words).length <= AUTO_NAME_MAX);
  // a press that leaves the column says its name, else a dash
  assert.equal(autoName([step("", { START_CAM_1: "1" }), step("close", {}), step("", { START_CAM_1: "5" })], words), "START CAMERA  1 → close → 5");
  // an older control with named steps and nothing set yet keeps its names; an empty one has none
  assert.equal(autoName([step("near"), step("far")], words), "near ⇄ far");
  assert.equal(autoName([step(""), step("")], words), "");
  assert.equal(autoName([], words), "");
  assert.equal(autoName([step("", {}, { console: "INCLUDE a.cfg\nX 1" }), step("", {}, { console: "INCLUDE b.cfg" })], words), "INCLUDE a.cfg ⇄ INCLUDE b.cfg");
});

test("a new table: two presses at the values now; ADD A PRESS copies the last press; use my settings now", () => {
  const now = (n: string) => ({ START_CAM_1: "4", START_FOV_1: "105" })[n] ?? null;
  const fresh = freshSteps(["START_CAM_1", "START_FOV_1", "UNKNOWN_ONE"], now);
  assert.deepEqual(fresh, [0, 1].map(() => ({ name: "", set: { START_CAM_1: "4", START_FOV_1: "105" }, console: "", profile: "" })));
  assert.notEqual(fresh[0].set, fresh[1].set);
  const steps = [step("near", { START_FOV_1: "90" }), step("far", { START_FOV_1: "110" }, { console: "X 1", profile: "fort" })];
  const copy = copyLast(steps);
  assert.deepEqual(copy, { name: "", set: { START_FOV_1: "110" }, console: "X 1", profile: "fort" });
  assert.notEqual(copy.set, steps[1].set);
  assert.deepEqual(copyLast([]), { name: "", set: {}, console: "", profile: "" });
  const s = step("near", { START_CAM_1: "1" }, { console: "X 1", profile: "fort" });
  assert.deepEqual(fillStep(s, ["START_CAM_1", "START_FOV_1", "UNKNOWN_ONE"], now), { name: "near", set: { START_CAM_1: "4", START_FOV_1: "105" }, console: "X 1", profile: "fort" });
});

test("a column added goes into every press at the value now; removed from every press", () => {
  const steps = [step("", { START_CAM_1: "1" }), step("", { START_CAM_1: "4", START_FOV_1: "80" })];
  const added = addColumn(steps, "START_FOV_1", "90");
  assert.deepEqual(added.map((s) => s.set), [{ START_CAM_1: "1", START_FOV_1: "90" }, { START_CAM_1: "4", START_FOV_1: "80" }]);
  assert.deepEqual(removeColumn(added, "START_CAM_1").map((s) => s.set), [{ START_FOV_1: "90" }, { START_FOV_1: "80" }]);
  // at 8 columns no more
  const full = [step("", Object.fromEntries(Array.from({ length: MAX_SETS }, (_, i) => ["SET_" + i, "1"])))];
  assert.equal(Object.keys(addColumn(full, "ONE_MORE", "1")[0].set).length, MAX_SETS);
});

test("a press table control keeps the saved format: names, sets, console, profile per step", () => {
  const r = rig();
  const [one, two] = freshSteps(["START_FOV_1"], (n) => r.values[n] ?? null);
  r.c.add("cycle", "", [one, { ...two, set: { START_FOV_1: "110" } }]);
  const saved = JSON.parse(r.store[CONTROLS_KEY]);
  assert.deepEqual(saved[0].steps[0], { name: "", set: { START_FOV_1: "90" }, console: "", profile: "" });
  assert.equal(r.c.press(1), 1);
  assert.equal(r.values.START_FOV_1, "110");
  assert.equal(r.c.press(1), 0);
  assert.equal(r.values.START_FOV_1, "90");
});
