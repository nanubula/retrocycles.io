// The account sync (src/settings/configSync.ts) with a mocked platform, game and storage.
import { test } from "node:test";
import assert from "node:assert/strict";
import { createConfigSync, PUT_AFTER_MS } from "../src/settings/configSync.ts";
import type { Read, SyncDeps, Write } from "../src/settings/configSync.ts";
import { buildBlob, mergeThree, parseBlob, SYNC_STATE_KEY } from "../src/settings/sync.ts";

const DEVICE_EXPORT = [
  "PLAYER_1 Kid",
  "USER_1 kid@forums",
  "AUTO_LOGIN_1 1",
  "PASSWORD_STORAGE 1",
  "COLOR_R_1 15",
  "COLOR_B_1 0",
  "KEYBOARD\t97\tPLAYER_BIND\tCYCLE_TURN_LEFT\t1",
  "SHOW_HUD 1",
  "START_CAM_1 3",
  "BROWSER_MSAA 4"
].join("\n");

function rig(opts: { puts?: Write[]; gets?: Read[]; state?: string | null } = {}) {
  const calls = { get: 0, put: [] as Array<{ text: string; version: number; keepalive: boolean }>, imported: [] as string[], written: [] as Array<[string, string | null]> };
  const timers = new Map<number, { fn: () => void; ms: number }>();
  let nextTimer = 1;
  let state: string | null = opts.state ?? null;
  let exportText = DEVICE_EXPORT;
  let importOk = true;
  let hold = false; // the next PUT waits until release()
  let release: (() => void) | null = null;
  const page: Record<string, string | null> = { "rc.hudStyle": "classic", "rc.touchLayout": "x" };
  const gets: Read[] = [...(opts.gets ?? [{ status: "ok", text: "", version: 0 }])];
  const puts = [...(opts.puts ?? [])];
  const deps: SyncDeps = {
    userId: "u1",
    async get() {
      calls.get++;
      return gets.length > 1 ? gets.shift()! : gets[0];
    },
    async put(text, version, keepalive) {
      calls.put.push({ text, version, keepalive });
      if (hold) {
        hold = false;
        await new Promise<void>((res) => (release = res));
      }
      return puts.shift() ?? { status: "ok", version: version + 1 };
    },
    exportConfig: () => exportText,
    importConfig(text) {
      calls.imported.push(text);
      return importOk;
    },
    readPage: (k) => page[k] ?? null,
    writePage(k, v) {
      calls.written.push([k, v]);
      page[k] = v;
    },
    loadState: () => state,
    saveState: (t) => {
      state = t;
    },
    setTimer(fn, ms) {
      const id = nextTimer++;
      timers.set(id, { fn, ms });
      return id;
    },
    clearTimer: (id) => void timers.delete(id),
    log: () => {}
  };
  return {
    deps,
    calls,
    timers,
    state: () => state,
    setExport(t: string) {
      exportText = t;
    },
    setImportOk(ok: boolean) {
      importOk = ok;
    },
    holdNextPut() {
      hold = true;
    },
    release() {
      release?.();
    },
    fire() {
      const [id, t] = [...timers.entries()][0];
      timers.delete(id);
      t.fn();
    }
  };
}

const remoteText = buildBlob("COLOR_R_1 3\nCOLOR_B_1 9\nKEYBOARD 98 PLAYER_BIND CYCLE_TURN_RIGHT 1", { "rc.lang": "de" });
const tick = () => new Promise((r) => setTimeout(r, 5));

test("a newer remote is applied: allowlisted lines only, and its version recorded", async () => {
  const evil = remoteText + 'PASSWORD_1 0 abc\nUSER_1 x\nQUIT\nSCENE_CAMERA_X 5\nBROWSER_MSAA 8\n# rc rc.touchLayout="y"\n';
  const r = rig({ gets: [{ status: "ok", text: evil, version: 4 }] });
  await createConfigSync(r.deps).start();
  assert.equal(r.calls.get, 1);
  assert.equal(r.calls.put.length, 0);
  assert.equal(r.calls.imported.length, 1);
  assert.match(r.calls.imported[0], /COLOR_R_1 3/);
  assert.match(r.calls.imported[0], /KEYBOARD 98 PLAYER_BIND CYCLE_TURN_RIGHT 1/);
  assert.doesNotMatch(r.calls.imported[0], /PASSWORD|USER_|QUIT|SCENE_|BROWSER_/);
  assert.ok(r.calls.written.some(([k, v]) => k === "rc.lang" && v === "de"));
  assert.ok(!r.calls.written.some(([k]) => k === "rc.touchLayout"));
  assert.equal(JSON.parse(r.state()!).users.u1.v, 4);
});

test("a remote at the version already synced is not applied, and unsynced local edits are kept and sent", async () => {
  const first = rig(); // uploaded: version 1
  await createConfigSync(first.deps).start();
  const same = rig({ gets: [{ status: "ok", text: remoteText, version: 1 }], state: first.state() });
  await createConfigSync(same.deps).start();
  assert.equal(same.calls.imported.length, 0);
  assert.equal(same.timers.size, 0);
  const edited = rig({ gets: [{ status: "ok", text: remoteText, version: 1 }], state: first.state() });
  edited.setExport(DEVICE_EXPORT.replace("COLOR_R_1 15", "COLOR_R_1 2")); // changed while signed out
  const s = createConfigSync(edited.deps);
  await s.start();
  assert.equal(edited.calls.imported.length, 0); // the local edits are not overwritten
  assert.equal(edited.timers.size, 1);
  edited.fire();
  await tick();
  assert.equal(edited.calls.put.length, 1);
  assert.equal(edited.calls.put[0].version, 1);
});

test("a tab keeps its own baseline: another tab's stored version is not adopted", async () => {
  const r = rig();
  const s = createConfigSync(r.deps);
  await s.start(); // uploaded: version 1
  r.deps.saveState(JSON.stringify({ users: { u1: { v: 5, h: "00000000" } }, last: "u1" })); // another tab saved
  r.setExport(DEVICE_EXPORT.replace("COLOR_R_1 15", "COLOR_R_1 2"));
  s.changed();
  r.fire();
  await tick();
  assert.equal(r.calls.put[1].version, 1); // its own, so the platform answers 409 and the merge runs
});

test("version 0 uploads this device's settings with If-Match 0", async () => {
  const r = rig();
  await createConfigSync(r.deps).start();
  assert.equal(r.calls.put.length, 1);
  assert.equal(r.calls.put[0].version, 0);
  assert.match(r.calls.put[0].text, /COLOR_R_1 15/);
  assert.match(r.calls.put[0].text, /rc\.hudStyle="classic"/);
  assert.equal(JSON.parse(r.state()!).users.u1.v, 1);
  assert.equal(r.calls.imported.length, 0);
});

test("a PUT never carries PASSWORD, USER_, AUTO_LOGIN or device lines", async () => {
  const r = rig();
  await createConfigSync(r.deps).start();
  const body = r.calls.put[0].text;
  assert.doesNotMatch(body, /PASSWORD|USER_|AUTO_LOGIN|PLAYER_1|BROWSER_|touchLayout/);
});

test("a forbidden answer (a guest) stops quietly", async () => {
  const r = rig({ gets: [{ status: "forbidden" }] });
  const s = createConfigSync(r.deps);
  await s.start();
  s.changed();
  assert.equal(r.timers.size, 0);
  assert.equal(r.calls.put.length, 0);
});

test("an unchanged blob makes no PUT", async () => {
  const r = rig();
  const s = createConfigSync(r.deps);
  await s.start();
  assert.equal(r.calls.put.length, 1);
  r.setExport(DEVICE_EXPORT + "\nBROWSER_MSAA 2\nPASSWORD_1 0 zzz"); // only things that do not sync changed
  s.changed();
  r.fire();
  await tick();
  assert.equal(r.calls.put.length, 1);
});

test("changes are sent once, 5 s after the last one", async () => {
  const r = rig();
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("COLOR_R_1 15", "COLOR_R_1 2"));
  s.changed();
  s.changed();
  s.changed();
  assert.equal(r.timers.size, 1);
  assert.equal([...r.timers.values()][0].ms, PUT_AFTER_MS);
  assert.equal(r.calls.put.length, 1);
  r.fire();
  await tick();
  assert.equal(r.calls.put.length, 2);
  assert.equal(r.calls.put[1].version, 1);
  assert.match(r.calls.put[1].text, /COLOR_R_1 2/);
  assert.equal(r.calls.get, 1);
});

test("pagehide flushes now with keepalive", async () => {
  const r = rig();
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("SHOW_HUD 1", "SHOW_HUD 0"));
  s.changed();
  await s.flush(true);
  assert.equal(r.timers.size, 0);
  assert.equal(r.calls.put.length, 2);
  assert.equal(r.calls.put[1].keepalive, true);
});

test("a 409 reads again, merges, applies the merge and retries once", async () => {
  const remote2 = buildBlob("COLOR_R_1 3\nSHOW_PING 1", {});
  const r = rig({
    gets: [
      { status: "ok", text: "", version: 0 },
      { status: "ok", text: remote2, version: 7 }
    ],
    puts: [
      { status: "ok", version: 1 },
      { status: "conflict", version: 7 }
    ]
  });
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("COLOR_B_1 0", "COLOR_B_1 6"));
  s.changed();
  r.fire();
  await tick();
  assert.equal(r.calls.get, 2);
  assert.equal(r.calls.put.length, 3);
  const retry = r.calls.put[2];
  assert.equal(retry.version, 7);
  assert.match(retry.text, /COLOR_B_1 6/); // this device's own change kept
  assert.match(retry.text, /SHOW_PING 1/); // the other device's kept
  assert.match(retry.text, /COLOR_R_1 3/); // the account's where both have one
  assert.match(r.calls.imported.at(-1)!, /SHOW_PING 1/);
  assert.equal(JSON.parse(r.state()!).users.u1.v, 8);
});

test("a failed retry keeps the local settings and tries no more", async () => {
  const r = rig({
    gets: [
      { status: "ok", text: "", version: 0 },
      { status: "ok", text: remoteText, version: 7 }
    ],
    puts: [
      { status: "ok", version: 1 },
      { status: "conflict", version: 7 },
      { status: "conflict", version: 8 }
    ]
  });
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("COLOR_B_1 0", "COLOR_B_1 6"));
  s.changed();
  r.fire();
  await tick();
  assert.equal(r.calls.put.length, 3);
  assert.equal(r.calls.get, 2);
  assert.equal(r.timers.size, 0);
});

test("the state key is the documented one", () => {
  assert.equal(SYNC_STATE_KEY, "rc.configSync");
});

test("a conflict merge keeps edits made while the PUT and the read were pending", async () => {
  const remote2 = buildBlob("SHOW_PING 1", {});
  const r = rig({
    gets: [
      { status: "ok", text: "", version: 0 },
      { status: "ok", text: remote2, version: 7 }
    ],
    puts: [
      { status: "ok", version: 1 },
      { status: "conflict", version: 7 }
    ]
  });
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("COLOR_B_1 0", "COLOR_B_1 6"));
  s.changed();
  r.fire();
  r.setExport(DEVICE_EXPORT.replace("COLOR_B_1 0", "COLOR_B_1 11")); // edited after the PUT left
  await tick();
  assert.match(r.calls.put[2].text, /COLOR_B_1 11/);
  assert.doesNotMatch(r.calls.put[2].text, /COLOR_B_1 6/);
});

test("a sync stopped during conflict recovery applies nothing and sends nothing", async () => {
  const r = rig({
    gets: [
      { status: "ok", text: "", version: 0 },
      { status: "ok", text: remoteText, version: 7 }
    ],
    puts: [
      { status: "ok", version: 1 },
      { status: "conflict", version: 7 }
    ]
  });
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("COLOR_B_1 0", "COLOR_B_1 6"));
  s.changed();
  r.fire();
  s.stop(); // signed out while the PUT is in flight
  await tick();
  assert.equal(r.calls.put.length, 2);
  assert.equal(r.calls.imported.length, 0);
});

test("signing back into an account after another restores its settings, whatever the version", async () => {
  const a = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }] });
  await createConfigSync(a.deps).start(); // account u1 synced at 4
  const b = rig({ gets: [{ status: "ok", text: buildBlob("COLOR_R_1 1", {}), version: 2 }], state: a.state() });
  b.deps.userId = "u2";
  await createConfigSync(b.deps).start(); // another account signs in here
  const back = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }], state: b.state() });
  const s = createConfigSync(back.deps);
  await s.start();
  assert.equal(back.calls.imported.length, 1);
  assert.match(back.calls.imported[0], /COLOR_R_1 3/);
  assert.equal(back.calls.put.length, 0);
  assert.equal(back.timers.size, 0);
});

test("an import the game refuses records nothing, sends nothing, and the next start tries again", async () => {
  const r = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }] });
  r.setImportOk(false);
  const s = createConfigSync(r.deps);
  await s.start();
  assert.equal(r.state(), null);
  s.changed();
  assert.equal(r.timers.size, 0);
  assert.equal(r.calls.put.length, 0);
  r.setImportOk(true);
  await createConfigSync(r.deps).start();
  assert.equal(r.calls.imported.length, 2);
  assert.equal(JSON.parse(r.state()!).users.u1.v, 4);
});

test("a pagehide flush during a pending save is sent with keepalive", async () => {
  const r = rig();
  const s = createConfigSync(r.deps);
  await s.start();
  r.setExport(DEVICE_EXPORT.replace("COLOR_R_1 15", "COLOR_R_1 2"));
  r.holdNextPut();
  s.changed();
  r.fire(); // the save is now waiting on its PUT
  await tick();
  r.setExport(DEVICE_EXPORT.replace("COLOR_R_1 15", "COLOR_R_1 4")); // changed meanwhile
  const leaving = s.flush(true);
  r.release();
  await leaving;
  await tick();
  assert.equal(r.calls.put.length, 3);
  assert.equal(r.calls.put[1].keepalive, false);
  assert.equal(r.calls.put[2].keepalive, true);
  assert.match(r.calls.put[2].text, /COLOR_R_1 4/);
});

// an import of old settings on the desktop client (IMPORT_KEEP_ON_SYNC)
function keeping(r: ReturnType<typeof rig>) {
  let keep = true;
  r.deps.keepLocal = () => keep;
  r.deps.keptLocal = () => {
    keep = false;
  };
  return () => keep;
}

test("after an import, a device that never synced keeps its engine settings and sends them; the account's page keys apply", async () => {
  const r = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }] });
  const keep = keeping(r);
  await createConfigSync(r.deps).start();
  assert.equal(r.calls.imported.length, 0); // nothing of the account's over the import
  assert.equal(r.calls.put.length, 1);
  assert.equal(r.calls.put[0].version, 4);
  assert.match(r.calls.put[0].text, /COLOR_R_1 15/);
  assert.match(r.calls.put[0].text, /KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1/);
  assert.doesNotMatch(r.calls.put[0].text, /KEYBOARD 98/); // the account's keys are not added to the imported map
  assert.match(r.calls.put[0].text, /# rc rc.lang="de"/);
  assert.ok(r.calls.written.some(([k, v]) => k === "rc.lang" && v === "de"));
  assert.equal(keep(), false);
  assert.equal(JSON.parse(r.state()!).users.u1.v, 5);
});

test("after an import, a save that is not taken keeps the flag and sends nothing more", async () => {
  const r = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }], puts: [{ status: "conflict", version: 6 }] });
  const keep = keeping(r);
  const s = createConfigSync(r.deps);
  await s.start();
  assert.equal(r.calls.imported.length, 0);
  assert.equal(keep(), true);
  s.changed();
  assert.equal(r.timers.size, 0); // not ready: nothing goes over the account's settings
});

test("an import made while the page runs is cleared by the next save", async () => {
  const r = rig();
  let keep = false;
  r.deps.keepLocal = () => keep;
  r.deps.keptLocal = () => {
    keep = false;
  };
  const s = createConfigSync(r.deps);
  await s.start();
  keep = true; // Settings > IMPORT
  r.setExport(DEVICE_EXPORT.replace("COLOR_R_1 15", "COLOR_R_1 2"));
  s.changed();
  r.fire();
  await tick();
  assert.equal(r.calls.put.length, 2);
  assert.equal(keep, false);
});

test("an import made while the page runs that changes nothing is cleared without a save", async () => {
  const r = rig();
  let keep = false;
  r.deps.keepLocal = () => keep;
  r.deps.keptLocal = () => {
    keep = false;
  };
  const s = createConfigSync(r.deps);
  await s.start();
  keep = true; // Settings > IMPORT of the same settings
  s.changed();
  r.fire();
  await tick();
  assert.equal(r.calls.put.length, 1); // only the first upload
  assert.equal(keep, false);
});

test("an import belongs to the account that first saw it: another account on this computer takes its own settings", async () => {
  let bound: string | null = "u2";
  const r = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }] });
  const keep = keeping(r);
  r.deps.importUser = () => bound;
  r.deps.setImportUser = (id) => {
    bound = id;
  };
  await createConfigSync(r.deps).start();
  assert.equal(r.calls.imported.length, 1); // the account's settings, not the import
  assert.equal(r.calls.put.length, 0);
  assert.equal(keep(), true); // still waiting for u2
  assert.equal(bound, "u2");
});

test("an import with no account yet is bound to the first one, and the binding goes once it is saved", async () => {
  let bound: string | null = null;
  const seen: Array<string | null> = [];
  const r = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }] });
  const keep = keeping(r);
  r.deps.importUser = () => bound;
  r.deps.setImportUser = (id) => {
    seen.push(id);
    bound = id;
  };
  await createConfigSync(r.deps).start();
  assert.equal(r.calls.put.length, 1);
  assert.equal(keep(), false);
  assert.deepEqual(seen, ["u1", null]);
});

test("the account's page values are told at the first read, also when nothing is applied", async () => {
  const text = buildBlob(DEVICE_EXPORT, { "rc.hudStyle": "classic" });
  const first = rig({ gets: [{ status: "ok", text, version: 3 }] });
  await createConfigSync(first.deps).start();
  const pages: Array<Record<string, string | null>> = [];
  const same = rig({ gets: [{ status: "ok", text, version: 3 }], state: first.state() });
  same.deps.accountPage = (p) => pages.push(p);
  await createConfigSync(same.deps).start();
  assert.equal(same.calls.imported.length, 0);
  assert.equal(pages.length, 1);
  assert.equal(pages[0]["rc.hudStyle"], "classic");
});

test("signing in on a device that never synced keeps its controls and profiles beside the account's, and sends them", async () => {
  const ctl = (id: string, n: number) => ({ id, n, name: id, kind: "cycle", steps: [] });
  const account = buildBlob("COLOR_R_1 3", { "rc.controls": JSON.stringify([ctl("r", 1)]), "rc.profiles": null });
  const r = rig({ gets: [{ status: "ok", text: account, version: 4 }] });
  r.deps.writePage("rc.controls", JSON.stringify([ctl("l", 1)]));
  r.deps.writePage("rc.profiles", JSON.stringify([{ id: "p1", name: "fort", modes: [], values: {} }]));
  const s = createConfigSync(r.deps);
  await s.start();
  const controls = JSON.parse(r.deps.readPage("rc.controls")!);
  assert.deepEqual(controls.map((c: { id: string; n: number }) => [c.id, c.n]), [["r", 1], ["l", 2]]);
  assert.equal(JSON.parse(r.deps.readPage("rc.profiles")!)[0].id, "p1");
  // the merge goes to the account
  assert.equal(r.timers.size, 1);
  r.fire();
  await tick();
  assert.equal(r.calls.put.length, 1);
  assert.match(r.calls.put[0].text, /\\"p1\\"/);
  assert.match(r.calls.put[0].text, /\\"l\\"/);
});

test("an account already synced here wins its lists as they are (a profile deleted elsewhere goes)", async () => {
  const first = rig({ gets: [{ status: "ok", text: buildBlob("", { "rc.profiles": JSON.stringify([{ id: "p1", name: "a", modes: [], values: {} }]) }), version: 3 }] });
  await createConfigSync(first.deps).start();
  const again = rig({ gets: [{ status: "ok", text: buildBlob("", { "rc.profiles": null }), version: 5 }], state: first.state() });
  again.deps.writePage("rc.profiles", JSON.stringify([{ id: "p1", name: "a", modes: [], values: {} }]));
  await createConfigSync(again.deps).start();
  assert.equal(again.deps.readPage("rc.profiles"), null);
});

test("a key unbound on the other device is unbound here when the account's settings are applied", async () => {
  const r = rig({ gets: [{ status: "ok", text: remoteText, version: 4 }] });
  r.setExport(DEVICE_EXPORT + "\nKEYBOARD\t98\tPLAYER_BIND\tCYCLE_TURN_RIGHT\t1\nKEYBOARD\t325\tPLAYER_BIND\tCAMERA_RIGHT\t1");
  await createConfigSync(r.deps).start();
  const lines = r.calls.imported[0].split("\n");
  assert.ok(lines.includes("KEYBOARD 97 PLAYER_BIND NONE 1")); // the account has no key 97: it was unbound there
  assert.ok(!lines.some((l) => l.startsWith("KEYBOARD 98 PLAYER_BIND NONE"))); // the account still binds 98
  assert.ok(!lines.some((l) => l.startsWith("KEYBOARD 325"))); // mouse motion: a browser never sends it
  assert.ok(lines.indexOf("KEYBOARD 97 PLAYER_BIND NONE 1") < lines.indexOf("KEYBOARD 98 PLAYER_BIND CYCLE_TURN_RIGHT 1"));
});

test("an account blob with no keys at all unbinds nothing", async () => {
  const noKeys = buildBlob("COLOR_R_1 3", { "rc.lang": "de" });
  const r = rig({ gets: [{ status: "ok", text: noKeys, version: 4 }] });
  await createConfigSync(r.deps).start();
  assert.doesNotMatch(r.calls.imported[0], /NONE/);
});

// ---- a setting changed here stays (players' reports) -------------------------------------------------------

const Z = (height: string, back: string) => DEVICE_EXPORT + `\nZONE_HEIGHT ${height}\nCAMERA_GLANCE_BACK ${back}`;
// what importConfig was given last, as name -> value
const taken = (r: ReturnType<typeof rig>) => Object.fromEntries((r.calls.imported.at(-1) ?? "").trim().split("\n").map((l) => [l.split(" ")[0], l.split(" ").slice(1).join(" ")]));
// a device that has synced `text` as version 1
async function syncedWith(text: string) {
  const r = rig();
  r.setExport(text);
  const s = createConfigSync(r.deps);
  await s.start();
  return { r, s };
}

test("a save whose answer was lost, then a change in the game: the change stays and is sent", async () => {
  const { r, s } = await syncedWith(Z("5", "6"));
  r.setExport(Z("0.3", "6"));
  r.holdNextPut();
  void s.flush(true); // the page closes for the game: the account takes it, nobody hears so
  s.stop();
  const sent = r.calls.put.at(-1)!.text;
  // in the game: the glance changed, and the zones back as they were first
  const back = rig({ gets: [{ status: "ok", text: sent, version: 2 }], state: r.state() });
  back.setExport(Z("5", "20"));
  await createConfigSync(back.deps).start();
  assert.equal(back.calls.imported.length, 0);
  back.fire();
  await tick();
  assert.equal(back.calls.put.length, 1);
  assert.equal(back.calls.put[0].version, 2);
  assert.match(back.calls.put[0].text, /ZONE_HEIGHT 5\n/);
  assert.match(back.calls.put[0].text, /CAMERA_GLANCE_BACK 20\n/);
});

test("saved elsewhere since: what changed here stays and is sent, the rest is the account's, also a key unbound there", async () => {
  const { r } = await syncedWith(Z("5", "6") + "\nKEYBOARD 98 PLAYER_BIND CHAT 1");
  const theirs = buildBlob(Z("5", "7").replace("COLOR_R_1 15", "COLOR_R_1 4"), {});
  const pc = rig({ gets: [{ status: "ok", text: theirs, version: 2 }], state: r.state() });
  pc.setExport(Z("0.3", "6") + "\nKEYBOARD 98 PLAYER_BIND CHAT 1");
  await createConfigSync(pc.deps).start();
  assert.equal(taken(pc).ZONE_HEIGHT, "0.3");
  assert.equal(taken(pc).CAMERA_GLANCE_BACK, "7");
  assert.equal(taken(pc).COLOR_R_1, "4");
  assert.match(pc.calls.imported.at(-1)!, /KEYBOARD 98 PLAYER_BIND NONE 1/);
  assert.equal(pc.timers.size, 1);
});

test("a conflict: the setting changed here wins over the account's old one", async () => {
  const theirs = buildBlob(Z("5", "7"), {});
  const { r, s } = await syncedWith(Z("5", "6"));
  r.deps.get = async () => ({ status: "ok", text: theirs, version: 2 });
  let n = 0;
  const put = r.deps.put;
  r.deps.put = async (t, v, k) => (n++ === 0 ? (await put(t, v, k), { status: "conflict", version: 2 }) : put(t, v, k));
  r.setExport(Z("0.3", "6"));
  s.changed();
  r.fire();
  await tick();
  assert.equal(taken(r).ZONE_HEIGHT, "0.3");
  assert.match(r.calls.put.at(-1)!.text, /ZONE_HEIGHT 0\.3\n/);
  assert.match(r.calls.put.at(-1)!.text, /CAMERA_GLANCE_BACK 7\n/);
});

test("the desktop page still reads the old values right after an import: they do not count as changed here", async () => {
  const HUD = { "rc.hudStyle": "classic" }; // the rig's own
  const { r } = await syncedWith(Z("5", "6"));
  const pc = rig({ gets: [{ status: "ok", text: buildBlob(Z("5", "7"), HUD), version: 2 }], state: r.state() });
  pc.setExport(Z("5", "6")); // the rig never changes it on an import: the copy lags
  await createConfigSync(pc.deps).start();
  const later = rig({ gets: [{ status: "ok", text: buildBlob(Z("5", "9"), HUD), version: 3 }], state: pc.state() });
  later.setExport(Z("5", "7")); // the copy has caught up
  await createConfigSync(later.deps).start();
  assert.equal(taken(later).CAMERA_GLANCE_BACK, "9");
  assert.equal(later.timers.size, 0);
});

test("profiles: one changed here, one deleted there, one added on each side", async () => {
  const list = (...items: Array<[string, string]>) => JSON.stringify(items.map(([id, name]) => ({ id, name })));
  const page = (v: string) => ({ "rc.profiles": v });
  const base = buildBlob("", page(list(["a", "A"], ["b", "B"])));
  const local = buildBlob("", page(list(["a", "A2"], ["b", "B"], ["c", "C"])));
  const remote = buildBlob("", page(list(["a", "A"], ["d", "D"])));
  const merged = parseBlob(mergeThree(base, local, remote)).page["rc.profiles"]!;
  assert.deepEqual((JSON.parse(merged) as Array<{ name: string }>).map((x) => x.name).sort(), ["A2", "C", "D"]);
});

test("only the account signed in last keeps its settings' text in the browser", async () => {
  const { r } = await syncedWith(Z("5", "6"));
  const other = rig({ state: r.state() });
  other.deps.userId = "u2";
  await createConfigSync(other.deps).start();
  const users = JSON.parse(other.state()!).users;
  assert.equal(users.u1.t, undefined);
  assert.equal(typeof users.u2.t, "string");
});
