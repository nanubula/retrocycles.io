// Settings profiles (src/settings/profiles.ts) over a mocked game: holds, edit routing, apply and leave,
// the account's blob staying MAIN, caps.
import { test } from "node:test";
import assert from "node:assert/strict";
import { ACTIVE_KEY, createProfiles, MAIN, MAIN_KEY, MAX_PROFILES, parseProfiles, profileable, PROFILES_KEY, serializeProfiles } from "../src/settings/profiles.ts";
import type { ProfileHost } from "../src/settings/profiles.ts";
import { buildBlob, parseBlob } from "../src/settings/sync.ts";
import { HeldValues } from "../src/aa/holds.ts";

// a game with the stacked holds of tConfItemBase (API.md holdConfig) and a page's storage
function rig(storage: Record<string, string> = {}) {
  const live: Record<string, string> = { START_FOV_1: "90", SHOW_HUD: "1", CAMERA_CUSTOM_BACK: "6", COLOR_R_1: "15", PREDICT_OBJECTS: "0" };
  const engine = new HeldValues();
  // the saved text (the first hold's) of a held setting
  const held = { has: (n: string) => engine.has(n), get: (n: string) => engine.saved(n) };
  const page: Record<string, string> = { "rc.killFeed": "1", "rc.hudStyle": "modern" };
  const store = { ...storage };
  let changes = 0;
  const end = (n: string, kind: string) => {
    const back = engine.release(n, kind, true);
    if (back !== null) live[n] = back;
  };
  const host: ProfileHost = {
    value: (n) => (n in page ? page[n] : n in live ? live[n] : null),
    saved: (n) => engine.saved(n) ?? null,
    setEngine(set, hold, restore) {
      for (const n of hold) engine.hold(n, "profile", live[n]);
      for (const [n, v] of set) live[n] = v;
      for (const [n] of restore) end(n, "profile");
    },
    restoreAll() {
      for (const [n, v] of engine.releaseKind("profile", true)) live[n] = v;
    },
    setPage: (k, v) => void (page[k] = v),
    load: (k) => (k in store ? store[k] : null),
    save: (k, v) => {
      if (v === null) delete store[k];
      else store[k] = v;
    },
    changed: () => void changes++
  };
  // what user.cfg and exportConfig write: the held text where there is one
  const exported = () => Object.entries(live).map(([n, v]) => `${n} ${held.get(n) ?? v}`).join("\n");
  // a replay's recorded view (eCamera::ReplayOwnSettings): held, set; its end restores (ReplayOwnOff)
  const replay = (n: string, v: string) => {
    engine.hold(n, "replay", live[n]);
    live[n] = v;
  };
  const replayEnd = (n: string) => end(n, "replay");
  let ids = 0;
  const p = createProfiles(host, () => "p" + ++ids);
  return { p, live, held, engine, page, store, exported, replay, replayEnd, changes: () => changes };
}

test("only the account's settings and the HUD switches may be in a profile", () => {
  assert.ok(profileable("START_FOV_1"));
  assert.ok(profileable("SHOW_HUD"));
  assert.ok(profileable("rc.killFeed"));
  assert.ok(!profileable("COLOR_R_1"));
  assert.ok(!profileable("PLAYER_1"));
  assert.ok(!profileable("PREDICT_OBJECTS"));
  assert.ok(!profileable("KEYBOARD"));
  assert.ok(!profileable("rc.profiles"));
  assert.ok(!profileable("rc.lang"));
});

test("an edit while a profile is on goes to the profile; MAIN stays held", () => {
  const r = rig();
  r.p.create("fortress");
  assert.equal(r.p.activeId(), "p1");
  assert.equal(r.store[ACTIVE_KEY], "p1");
  assert.ok(r.p.route("START_FOV_1", "110"));
  r.live.START_FOV_1 = "110"; // the store sets it live after routing
  assert.equal(r.p.value("START_FOV_1"), "110");
  assert.equal(r.p.mainValue("START_FOV_1"), "90");
  assert.ok(r.p.sets("START_FOV_1"));
  // the saved value and the account's blob: MAIN's
  assert.match(r.exported(), /START_FOV_1 90/);
  const blob = parseBlob(buildBlob(r.exported(), {}));
  assert.ok(blob.engineLines.includes("START_FOV_1 90"));
  // not profileable: MAIN, nothing held
  assert.equal(r.p.route("PREDICT_OBJECTS", "1"), false);
  assert.equal(r.p.route("COLOR_R_1", "3"), false);
  assert.equal(r.held.has("PREDICT_OBJECTS"), false);
  // kept in rc.profiles
  assert.deepEqual(parseProfiles(r.store[PROFILES_KEY])[0].values, { START_FOV_1: "110" });
});

test("no profile on: nothing is routed", () => {
  const r = rig();
  assert.equal(r.p.route("START_FOV_1", "110"), false);
  assert.equal(r.p.activeId(), MAIN);
});

test("switching applies the profile's values and leaving restores MAIN", () => {
  const r = rig();
  const sumo = r.p.create("sumo")!;
  r.p.route("CAMERA_CUSTOM_BACK", "9");
  r.live.CAMERA_CUSTOM_BACK = "9";
  r.p.route("rc.killFeed", "0");
  r.page["rc.killFeed"] = "0";
  r.p.use(MAIN);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "6");
  assert.equal(r.page["rc.killFeed"], "1");
  assert.equal(r.held.has("CAMERA_CUSTOM_BACK"), false);
  assert.equal(r.store[ACTIVE_KEY], undefined);
  assert.equal(r.store[MAIN_KEY], undefined);
  // a later MAIN change reaches the profile's other settings
  r.live.START_FOV_1 = "100";
  r.p.use(sumo.id);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "9");
  assert.equal(r.live.START_FOV_1, "100");
  assert.equal(r.page["rc.killFeed"], "0");
  assert.equal(r.held.get("CAMERA_CUSTOM_BACK"), "6");
  // the page value's MAIN is kept for a reload
  assert.deepEqual(JSON.parse(r.store[MAIN_KEY]), { "rc.killFeed": "1" });
  assert.equal(r.p.mainValue("rc.killFeed"), "1");
});

test("one profile to another: MAIN between them", () => {
  const r = rig();
  const a = r.p.create("a")!;
  r.p.route("START_FOV_1", "120");
  r.live.START_FOV_1 = "120";
  const b = r.p.create("b")!;
  assert.equal(r.p.activeId(), b.id);
  assert.equal(r.live.START_FOV_1, "90");
  r.p.route("SHOW_HUD", "0");
  r.live.SHOW_HUD = "0";
  r.p.use(a.id);
  assert.equal(r.live.SHOW_HUD, "1");
  assert.equal(r.live.START_FOV_1, "120");
  assert.match(r.exported(), /START_FOV_1 90/);
});

test("reset: the row follows MAIN again", () => {
  const r = rig();
  r.p.create("x");
  r.p.route("START_FOV_1", "70");
  r.live.START_FOV_1 = "70";
  r.p.reset("START_FOV_1");
  assert.equal(r.live.START_FOV_1, "90");
  assert.equal(r.held.has("START_FOV_1"), false);
  assert.equal(r.p.sets("START_FOV_1"), false);
  assert.deepEqual(r.p.active()!.values, {});
});

test("init: MAIN's page values back first, then the profile that was on", () => {
  const list = serializeProfiles([{ id: "abc", name: "fort", modes: [], values: { "rc.killFeed": "0", START_FOV_1: "105" } }]);
  // the page went away with the profile on: its kill feed value is in storage, MAIN's in MAIN_KEY
  const r = rig({ [PROFILES_KEY]: list, [ACTIVE_KEY]: "abc", [MAIN_KEY]: JSON.stringify({ "rc.killFeed": "1" }) });
  r.page["rc.killFeed"] = "0";
  r.p.init();
  assert.equal(r.p.activeId(), "abc");
  assert.equal(r.p.mainValue("rc.killFeed"), "1");
  assert.equal(r.p.mainValue("START_FOV_1"), "90");
  assert.equal(r.live.START_FOV_1, "105");
  r.p.use(MAIN);
  assert.equal(r.page["rc.killFeed"], "1");
});

test("an unknown profile id at init: MAIN", () => {
  const r = rig({ [ACTIVE_KEY]: "gone" });
  r.p.init();
  assert.equal(r.p.activeId(), MAIN);
  assert.equal(r.store[ACTIVE_KEY], undefined);
});

test("around: MAIN live while the account's settings are imported, then the profile again", () => {
  const r = rig();
  r.p.create("x");
  r.p.route("START_FOV_1", "70");
  r.live.START_FOV_1 = "70";
  r.p.route("SHOW_HUD", "0");
  r.live.SHOW_HUD = "0";
  let seen = "";
  r.p.around(() => {
    seen = r.live.START_FOV_1;
    r.live.SHOW_HUD = "1"; // the account's MAIN
    r.live.START_FOV_1 = "95";
  });
  assert.equal(seen, "90");
  assert.equal(r.live.START_FOV_1, "70");
  assert.equal(r.p.mainValue("START_FOV_1"), "95");
  assert.match(r.exported(), /START_FOV_1 95/);
});

test("rename, delete, caps", () => {
  const r = rig();
  const made = [];
  for (let i = 0; i < MAX_PROFILES; i++) made.push(r.p.create("p" + i));
  assert.equal(r.p.create("one more"), null);
  assert.equal(r.p.list().length, MAX_PROFILES);
  r.p.rename(made[0]!.id, "  a  very long profile name indeed  ");
  assert.equal(r.p.list()[0].name, "a very long profile ");
  // deleting the one on: MAIN first
  r.p.use(made[2]!.id);
  r.p.route("START_FOV_1", "60");
  r.live.START_FOV_1 = "60";
  r.p.remove(made[2]!.id);
  assert.equal(r.p.activeId(), MAIN);
  assert.equal(r.live.START_FOV_1, "90");
  assert.equal(r.p.list().length, MAX_PROFILES - 1);
});

test("rc.profiles from the account: only what a profile may hold", () => {
  const text = JSON.stringify([
    { id: "a1", name: "ok", modes: ["fortress", "bad mode"], values: { START_FOV_1: "100", PLAYER_1: "x", "rc.killFeed": "0", SHOW_HUD: "1; QUIT", "rc.hudStyle": "fancy" } },
    { id: "main", name: "main", values: {} },
    { id: "a1", name: "twice", values: {} },
    { id: "b2", name: "", values: {} },
    ...Array.from({ length: 12 }, (_, i) => ({ id: "z" + i, name: "n" + i, values: {} }))
  ]);
  const list = parseProfiles(text);
  assert.equal(list.length, MAX_PROFILES);
  assert.deepEqual(list[0], { id: "a1", name: "ok", modes: ["fortress"], values: { START_FOV_1: "100", "rc.killFeed": "0" } });
  assert.deepEqual(parseProfiles("not json"), []);
  assert.deepEqual(parseProfiles('{"a":1}'), []);
});

test("rc.profiles and rc.controls travel with the account", () => {
  const profilesText = serializeProfiles([{ id: "a1", name: "fort", modes: [], values: { START_FOV_1: "100" } }]);
  const blob = buildBlob("", { "rc.profiles": profilesText, "rc.controls": "[]", "rc.profile": "a1" });
  const parsed = parseBlob(blob);
  assert.equal(parsed.page["rc.profiles"], profilesText);
  assert.equal(parsed.page["rc.controls"], "[]");
  // the profile on is this device's
  assert.equal("rc.profile" in parsed.page, false);
  // not a JSON array: left out (never null, which would delete the account's), as a list too long for the key
  assert.equal("rc.profiles" in parseBlob(buildBlob("", { "rc.profiles": "PASSWORD x" })).page, false);
  assert.equal("rc.controls" in parseBlob(buildBlob("", { "rc.controls": "[" + "1,".repeat(20000) + "1]" })).page, false);
  assert.equal(parseBlob(buildBlob("", { "rc.profiles": null })).page["rc.profiles"], null);
});

test("a profile ends before a replay that held over it: MAIN saved, and live once the replay ends", () => {
  const r = rig();
  r.p.create("fort");
  r.p.route("CAMERA_CUSTOM_BACK", "50");
  r.live.CAMERA_CUSTOM_BACK = "50";
  r.replay("CAMERA_CUSTOM_BACK", "20");
  r.p.use(MAIN);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "20"); // the replay's view stays while it plays
  assert.match(r.exported(), /CAMERA_CUSTOM_BACK 6/);
  r.replayEnd("CAMERA_CUSTOM_BACK");
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "6");
  assert.equal(r.held.has("CAMERA_CUSTOM_BACK"), false);
  assert.match(r.exported(), /CAMERA_CUSTOM_BACK 6/);
});

test("a replay ends before the profile: the profile's value back, then MAIN", () => {
  const r = rig();
  r.p.create("fort");
  r.p.route("CAMERA_CUSTOM_BACK", "50");
  r.live.CAMERA_CUSTOM_BACK = "50";
  r.replay("CAMERA_CUSTOM_BACK", "20");
  r.replayEnd("CAMERA_CUSTOM_BACK");
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "50");
  assert.match(r.exported(), /CAMERA_CUSTOM_BACK 6/);
  r.p.use(MAIN);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "6");
});

test("a setting a replay holds: the profile takes MAIN from the saved value, not the replay's live one", () => {
  const r = rig();
  r.replay("CAMERA_CUSTOM_BACK", "20");
  r.p.create("fort");
  // a control step or an edit during the replay
  assert.ok(r.p.route("CAMERA_CUSTOM_BACK", "50"));
  r.live.CAMERA_CUSTOM_BACK = "50";
  assert.equal(r.p.mainValue("CAMERA_CUSTOM_BACK"), "6");
  assert.match(r.exported(), /CAMERA_CUSTOM_BACK 6/);
  // the replay ends first: the profile's value stays
  r.replayEnd("CAMERA_CUSTOM_BACK");
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "50");
  r.p.use(MAIN);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "6");
  // and the profile applied again during a replay: MAIN from the saved value too
  r.replay("CAMERA_CUSTOM_BACK", "20");
  r.p.use(r.p.list()[0].id);
  assert.equal(r.p.mainValue("CAMERA_CUSTOM_BACK"), "6");
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "50");
  r.p.use(MAIN);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "20");
  r.replayEnd("CAMERA_CUSTOM_BACK");
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "6");
  assert.match(r.exported(), /CAMERA_CUSTOM_BACK 6/);
});

test("init after the desktop page loaded again: the game's profile holds from before end first, MAIN stays MAIN", () => {
  const list = serializeProfiles([{ id: "abc", name: "fort", modes: [], values: { CAMERA_CUSTOM_BACK: "9" } }]);
  const r = rig({ [PROFILES_KEY]: list, [ACTIVE_KEY]: "abc" });
  // the game ran on with the profile on
  r.engine.hold("CAMERA_CUSTOM_BACK", "profile", "6");
  r.live.CAMERA_CUSTOM_BACK = "9";
  r.p.init();
  assert.equal(r.p.activeId(), "abc");
  assert.equal(r.p.mainValue("CAMERA_CUSTOM_BACK"), "6");
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "9");
  assert.match(r.exported(), /CAMERA_CUSTOM_BACK 6/);
  r.p.use(MAIN);
  assert.equal(r.live.CAMERA_CUSTOM_BACK, "6");
  assert.equal(r.held.has("CAMERA_CUSTOM_BACK"), false);
});

test("a profile needs a name; rc.profiles keeps what fits", () => {
  const r = rig();
  assert.equal(r.p.create("  \u0001 "), null);
  assert.equal(r.p.list().length, 0);
  const big = Array.from({ length: MAX_PROFILES }, (_, i) => ({ id: "q" + i, name: "n" + i, modes: [], values: { START_FOV_1: "1".repeat(10) } }));
  const fat = big.map((p, i) => (i === 7 ? { ...p, name: "x".repeat(40000) } : p));
  const text = serializeProfiles(fat);
  assert.ok(text.length <= 32000);
  assert.equal(JSON.parse(text).length, MAX_PROFILES - 1);
});
