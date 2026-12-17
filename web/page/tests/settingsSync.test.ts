// The settings sync's allowlist and blob (src/settings/sync.ts): what travels between devices,
// both ways, and what an edited blob can never get into importConfig.
import { test } from "node:test";
import assert from "node:assert/strict";
import { buildBlob, FORMAT_LINE, hashBlob, mergeBlobs, mergeList, NEVER_ENGINE, parseBlob, SYNC_STATE_KEY, SYNCED_PAGE_KEYS, withLocalLists } from "../src/settings/sync.ts";

// what exportConfig gives: user.cfg minus PASSWORD lines, then gBrowserSettingsText's lines
const EXPORT = [
  "PLAYER_1 Kid",
  "USER_1 kid@forums",
  "AUTO_LOGIN_1 1",
  "PASSWORD_STORAGE 1",
  "PASSWORD_1 0 abcdef",
  "COLOR_R_1 15",
  "COLOR_G_1 3",
  "COLOR_B_1 0",
  "COLOR_R_2 7",
  "KEYBOARD\t97\tPLAYER_BIND\tCYCLE_TURN_LEFT\t1",
  "KEYBOARD\t108\tPLAYER_BIND\tCYCLE_TURN_RIGHT\t1",
  "KEYBOARD\t9\tPLAYER_BIND\tSCORE\t0",
  "KEYBOARD\t50\tPLAYER_BIND\tCYCLE_BRAKE\t2",
  "SHOW_HUD 1",
  "SHOW_TIME 1",
  "INSTANT_CHAT_STRING_1_1 gg",
  "START_CAM_1 3",
  "START_FOV_1 90",
  "ALLOW_CAM_1_0 1",
  "SOUND_QUALITY 2",
  "PING_CHARITY 100",
  "TEXT_OUT 1",
  "SHOW_FPS 1",
  "CAMERA_CUSTOM_BACK 6",
  "SCENE_CAMERA_X 10",
  "SCENE_REPLAY 1",
  "BROWSER_MSAA 4",
  "BROWSER_BLOOM 1",
  "BROWSER_QUALITY 2",
  "TRAIL_GLASS 1",
  "SCREEN_SIZE_X 1280",
  "CUSTOM_SCREEN_WIDTH 1280",
  "FULLSCREEN 0"
].join("\n");

const PAGE = {
  "rc.hudStyle": "classic",
  "rc.showFps": "1",
  "rc.rubberGlow": "off",
  "rc.aliveCount": "1",
  "rc.killFeed": "off",
  "rc.killFeedClassic": "1",
  "rc.lang": "de",
  "rc.touchLayout": "{\"a\":1}",
  "rc.cookies": "yes",
  "rc.sharedComputer": "1",
  "rc.serverFilters": "{}",
  "rc.privateRooms": "[]",
  [SYNC_STATE_KEY]: "{\"version\":3}"
};

const FORBIDDEN = /^(PASSWORD|USER_|AUTO_LOGIN|PLAYER_1|SCENE_|BROWSER_|TRAIL_GLASS|SCREEN_|CUSTOM_SCREEN|FULLSCREEN|SOUND_|PING_|TEXT_OUT|SHOW_FPS|COLOR_._2)/;

test("the blob keeps the allowlisted lines, in a stable order", () => {
  assert.equal(
    buildBlob(EXPORT, PAGE),
    [
      FORMAT_LINE,
      "ALLOW_CAM_1_0 1",
      "CAMERA_CUSTOM_BACK 6",
      "COLOR_B_1 0",
      "COLOR_G_1 3",
      "COLOR_R_1 15",
      "INSTANT_CHAT_STRING_1_1 gg",
      "KEYBOARD 108 PLAYER_BIND CYCLE_TURN_RIGHT 1",
      "KEYBOARD 9 PLAYER_BIND SCORE 0",
      "KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1",
      "SHOW_HUD 1",
      "SHOW_TIME 1",
      "START_CAM_1 3",
      "START_FOV_1 90",
      '# rc rc.aliveCount="1"',
      "# rc rc.controls=null",
      '# rc rc.hudStyle="classic"',
      '# rc rc.killFeed="off"',
      '# rc rc.killFeedClassic="1"',
      '# rc rc.lang="de"',
      "# rc rc.profiles=null",
      '# rc rc.rubberGlow="off"',
      '# rc rc.showFps="1"',
      ""
    ].join("\n")
  );
});

test("logins, the name, device and graphics lines never go out", () => {
  const blob = buildBlob(EXPORT, PAGE);
  for (const line of blob.split("\n").slice(1)) if (!line.startsWith("#")) assert.doesNotMatch(line, FORBIDDEN, line);
  assert.doesNotMatch(blob, /PASSWORD|USER_|AUTO_LOGIN|PLAYER_1 |touchLayout|cookies|sharedComputer|serverFilters|privateRooms|configSync/);
});

test("nor come in from an edited blob", () => {
  const blob = [FORMAT_LINE, ...EXPORT.split("\n"), "# rc rc.touchLayout=\"x\"", "# rc rc.cookies=\"yes\"", `# rc ${SYNC_STATE_KEY}="{}"`].join("\n");
  const p = parseBlob(blob);
  for (const line of p.engineLines) assert.doesNotMatch(line, FORBIDDEN, line);
  assert.deepEqual(Object.keys(p.page), []);
  assert.ok(p.engineLines.includes("COLOR_R_1 15"));
});

test("console commands, chains and includes are dropped", () => {
  const blob = [
    FORMAT_LINE,
    "QUIT",
    "COLOR_RED_1 1; QUIT",
    "COLOR_R_1 1; QUIT",
    "COLOR_G_1 4 QUIT",
    "INCLUDE x",
    "SINCLUDE x",
    "EXEC x",
    "CONNECT example.org",
    "SAY hi",
    "INSTANT_CHAT_STRING_1_2 hi; QUIT",
    "INSTANT_CHAT_STRING_1_26 too many",
    "KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1; QUIT",
    "KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1 QUIT",
    "KEYBOARD -1",
    "KEYBOARD 98 PLAYER_BIND CYCLE_BRAKE 2",
    "SHOW_HUD on",
    "SHOW_HUD\u00001",
    "COLOR_B_1 9",
    "# rc rc.hudStyle=\"<script>\"",
    "# rc rc.lang=nope",
    "# rc rc.showFps=1",
    "# rc rc.rubberGlow=\"on\""
  ].join("\n");
  assert.deepEqual(parseBlob(blob), { engineLines: ["COLOR_B_1 9"], page: {} });
});

test("how zones are drawn travels, the server's zone strength and the base height do not", () => {
  const text = ["ZONE_ALPHA 0.4", "ZONE_ALPHA_TOGGLE 1", "ZONE_SEGMENTS 24", "ZONE_SEG_LENGTH 1", "ZONE_HEIGHT 2.5", "ZONE_BOTTOM 0.5", "ZONE_ALPHA_SERVER 0"].join("\n");
  const blob = buildBlob(text, {});
  assert.equal(
    blob,
    [FORMAT_LINE, "ZONE_ALPHA 0.4", "ZONE_ALPHA_TOGGLE 1", "ZONE_HEIGHT 2.5", "ZONE_SEGMENTS 24", "ZONE_SEG_LENGTH 1", ...SYNCED_PAGE_KEYS.map((k) => `# rc ${k}=null`), ""].join("\n")
  );
  assert.deepEqual(parseBlob(blob).engineLines.length, 5);
});

test("a text without the format line is not a blob", () => {
  assert.deepEqual(parseBlob("COLOR_R_1 15\nSHOW_HUD 1\n"), { engineLines: [], page: {} });
  assert.deepEqual(parseBlob("# retrocycles-config 2\nCOLOR_R_1 15\n"), { engineLines: [], page: {} });
});

test("the never list holds against everything the allowlist lets through", () => {
  const p = parseBlob(buildBlob(EXPORT, PAGE));
  for (const line of p.engineLines) assert.doesNotMatch(line.split(" ")[0], NEVER_ENGINE);
  assert.ok(!SYNCED_PAGE_KEYS.includes(SYNC_STATE_KEY));
  assert.ok(!SYNCED_PAGE_KEYS.includes("rc.touchLayout"));
});

test("the round trip is stable", () => {
  const blob = buildBlob(EXPORT, PAGE);
  const p = parseBlob(blob);
  assert.deepEqual(p.page, { "rc.aliveCount": "1", "rc.controls": null, "rc.hudStyle": "classic", "rc.killFeed": "off", "rc.killFeedClassic": "1", "rc.lang": "de", "rc.profiles": null, "rc.rubberGlow": "off", "rc.showFps": "1" });
  assert.equal(buildBlob(p.engineLines.join("\n"), p.page), blob);
  assert.equal(hashBlob(blob), hashBlob(buildBlob(p.engineLines.join("\n"), p.page)));
});

test("a page key not set goes as null and comes back as null", () => {
  const blob = buildBlob("COLOR_R_1 1", {});
  assert.match(blob, /# rc rc\.hudStyle=null/);
  assert.deepEqual(parseBlob(blob).page, { "rc.aliveCount": null, "rc.controls": null, "rc.hudStyle": null, "rc.killFeed": null, "rc.killFeedClassic": null, "rc.lang": null, "rc.profiles": null, "rc.rubberGlow": null, "rc.showFps": null });
});

test("the hash is stable under reordering and ignores dropped lines", () => {
  const lines = EXPORT.split("\n");
  const a = buildBlob(lines.join("\n"), PAGE);
  const b = buildBlob([...lines].reverse().join("\n"), PAGE); // no name twice in EXPORT
  assert.equal(hashBlob(a), hashBlob(b));
  const shuffled = [a.split("\n")[0], ...a.split("\n").slice(1).reverse(), "QUIT"].join("\n");
  assert.equal(hashBlob(shuffled), hashBlob(a));
  assert.match(hashBlob(a), /^[0-9a-f]{8}$/);
  assert.notEqual(hashBlob(a), hashBlob(buildBlob(EXPORT.replace("COLOR_G_1 3", "COLOR_G_1 4"), PAGE)));
});

test("later lines win, as when the game loads the file", () => {
  assert.deepEqual(parseBlob([FORMAT_LINE, "COLOR_R_1 1", "COLOR_R_1 2", "KEYBOARD 97 PLAYER_BIND A 1", "KEYBOARD 97 PLAYER_BIND B 1"].join("\n")).engineLines, ["COLOR_R_1 2", "KEYBOARD 97 PLAYER_BIND B 1"]);
});

test("merge: the account wins where both have a setting, this device's own are kept", () => {
  const local = buildBlob(["COLOR_R_1 1", "SHOW_TIME 1", "KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1", "KEYBOARD 120 PLAYER_BIND CHAT 1"].join("\n"), { "rc.hudStyle": "classic", "rc.lang": "fr" });
  const remote = [FORMAT_LINE, "COLOR_R_1 9", "KEYBOARD 97 PLAYER_BIND GLANCE_LEFT 1", "COLOR_B_1 2", '# rc rc.lang="de"', "QUIT"].join("\n");
  const merged = mergeBlobs(local, remote);
  assert.deepEqual(parseBlob(merged), {
    engineLines: ["COLOR_B_1 2", "COLOR_R_1 9", "KEYBOARD 120 PLAYER_BIND CHAT 1", "KEYBOARD 97 PLAYER_BIND GLANCE_LEFT 1", "SHOW_TIME 1"],
    page: { "rc.aliveCount": null, "rc.controls": null, "rc.hudStyle": "classic", "rc.killFeed": null, "rc.killFeedClassic": null, "rc.lang": "de", "rc.profiles": null, "rc.rubberGlow": null, "rc.showFps": null }
  });
  assert.equal(mergeBlobs(merged, remote), merged);
  assert.equal(parseBlob(mergeBlobs(local, "not a blob")).engineLines.length, 4);
});

test("the rubber warning glow travels, off and back on", () => {
  const off = parseBlob(buildBlob("", { "rc.rubberGlow": "off" }));
  assert.equal(off.page["rc.rubberGlow"], "off");
  assert.equal(buildBlob(off.engineLines.join("\n"), off.page), buildBlob("", { "rc.rubberGlow": "off" }));
  assert.equal(parseBlob(buildBlob("", {})).page["rc.rubberGlow"], null);
  assert.equal(parseBlob(buildBlob("", { "rc.rubberGlow": "on" })).page["rc.rubberGlow"], null);
});

test("keepEngineBlob: this device's engine lines only, the account's page keys", async () => {
  const { keepEngineBlob } = await import("../src/settings/sync.ts");
  const local = buildBlob("COLOR_R_1 15\nKEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1", { "rc.hudStyle": "classic", "rc.showFps": "1" });
  const remote = buildBlob("COLOR_R_1 3\nSHOW_RUBBER 0\nKEYBOARD 98 PLAYER_BIND CYCLE_TURN_RIGHT 1", { "rc.lang": "de" });
  const kept = parseBlob(keepEngineBlob(local, remote));
  assert.deepEqual(kept.engineLines, ["COLOR_R_1 15", "KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1"]);
  assert.equal(kept.page["rc.lang"], "de");
  assert.equal(kept.page["rc.hudStyle"], null);
  assert.equal(kept.page["rc.showFps"], "1"); // SHOW_FPS, which the import set
});

test("profiles and controls merge by id: the account's where both have one, this device's own kept", () => {
  const ctl = (id: string, n: number, name = id) => ({ id, n, name, kind: "cycle", steps: [] });
  const local = JSON.stringify([ctl("a", 1, "mine"), ctl("b", 2), ctl("c", 3)]);
  const remote = JSON.stringify([ctl("a", 1, "theirs"), ctl("d", 2)]);
  const merged = JSON.parse(mergeList("rc.controls", local, remote)!);
  assert.deepEqual(merged.map((c: { id: string; n: number; name: string }) => [c.id, c.n, c.name]), [["a", 1, "theirs"], ["d", 2, "d"], ["b", 3, "b"], ["c", 4, "c"]]);
  // the account's null is "none set": this device's stay
  assert.equal(mergeList("rc.controls", local, null), local);
  assert.equal(mergeList("rc.profiles", null, remote), remote);
  // at most 8 profiles; what does not fit is this device's, left out
  const p = (id: string) => ({ id, name: id, modes: [], values: {} });
  const many = JSON.parse(mergeList("rc.profiles", JSON.stringify(["l1", "l2", "l3"].map(p)), JSON.stringify(["r1", "r2", "r3", "r4", "r5", "r6", "r7"].map(p)))!);
  assert.deepEqual(many.map((x: { id: string }) => x.id), ["r1", "r2", "r3", "r4", "r5", "r6", "r7", "l1"]);
  // in a conflict's merge
  const lb = buildBlob("", { "rc.controls": local, "rc.profiles": JSON.stringify([p("l1")]) });
  const rb = buildBlob("", { "rc.controls": remote, "rc.profiles": null });
  const m = parseBlob(mergeBlobs(lb, rb));
  assert.equal(JSON.parse(m.page["rc.controls"]!).length, 4);
  assert.equal(JSON.parse(m.page["rc.profiles"]!)[0].id, "l1");
  // a sign-in's: the account's blob with this device's lists in
  const w = parseBlob(withLocalLists(rb, lb));
  assert.equal(JSON.parse(w.page["rc.controls"]!).length, 4);
  assert.equal(JSON.parse(w.page["rc.profiles"]!)[0].id, "l1");
});
