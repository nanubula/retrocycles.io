// What travels between a player's devices with their account: the allowlist and the blob's text.
// Pure, no imports: no aa, no network, no storage (the sync itself lives with App and the hooks).
// The blob is plain text, so the platform only ever sees text:
//
//   # retrocycles-config 1
//   COLOR_B_1 15
//   KEYBOARD 97 PLAYER_BIND CYCLE_TURN_LEFT 1
//   SHOW_HUD 1
//   # rc rc.hudStyle="classic"
//   # rc rc.lang=null
//
// The engine lines are user.cfg lines (as exportConfig gives them); the page keys are comments, a
// JSON string or null (null: the key is not set on that device, the page's default). Both ways,
// in and out, only what is on the lists below passes: an edited blob cannot get a console command,
// a login or a device setting into importConfig.

export const FORMAT_LINE = "# retrocycles-config 1";
const PAGE_PREFIX = "# rc ";

// the browser's own localStorage key for the sync's state (never in the blob itself)
export const SYNC_STATE_KEY = "rc.configSync";

// ---- the allowlist ---------------------------------------------------------------------------

// player 1's colour, the HUD tab's switches (schema.ts "hud", "grid"), team preferences, how zones are drawn
// (GRAPHICS > ZONES: a look, like the HUD, not what the device can do) and the CAMERA tab's rows (the
// camera goes with the account). Not here, on purpose: the rest of graphics and display, sound, the connection,
// TEXT_OUT and SHOW_FPS (the page sets both itself)
export const ENGINE_NAMES: ReadonlySet<string> = new Set([
  "COLOR_R_1", "COLOR_G_1", "COLOR_B_1",
  "SHOW_HUD", "SHOW_SPEED", "SHOW_RUBBER", "SHOW_BRAKE", "SHOW_PING", "SHOW_SCORE", "SHOW_ALIVE",
  "SHOW_FASTEST", "SHOW_TIME", "SHOW_TIME_24", "SHOW_MAP", "MINIMAP_X", "MINIMAP_Y", "MINIMAP_SIZE",
  "COCKPIT_SHOW_CLOCK", "COCKPIT_SHOW_FPS_BAR",
  "COCKPIT_SHOW_MAP", "LAG_O_METER", "AXES_INDICATOR", "FONT_SHARP", "FONT_TYPE", "LINE_HEIGHT",
  "DISPLAY_COLORED_NAMES_OVER_CYCLES", "FADEOUT_NAME_OPACITY",
  "NAME_TEAM_AFTER_PLAYER_1", "FAV_NUM_PER_TEAM_PLAYER_1", "CHAT_ONLY_WHEN_TYPING",
  "FILTER_COLOR_STRINGS",
  "ZONE_ALPHA", "ZONE_ALPHA_TOGGLE", "ZONE_SEGMENTS", "ZONE_SEG_LENGTH", "ZONE_HEIGHT",
  "START_CAM_1", "START_FOV_1", "AUTO_INCAM_1", "CAMWOBBLE_1", "CAMCENTER_1",
  "ALLOW_CAM_1_0", "ALLOW_CAM_1_1", "ALLOW_CAM_1_2", "ALLOW_CAM_1_3", "ALLOW_CAM_1_4", "ALLOW_CAM_1_5",
  "CAMERA_CUSTOM_BACK", "CAMERA_CUSTOM_RISE", "CAMERA_CUSTOM_PITCH", "CAMERA_CUSTOM_ZOOM",
  "CAMERA_CUSTOM_BACK_FROMSPEED", "CAMERA_CUSTOM_RISE_FROMSPEED", "CAMERA_CUSTOM_TURN_SPEED", "CAMERA_CUSTOM_TURN_SPEED_180",
  "CAMERA_GLANCE_BACK", "CAMERA_GLANCE_RISE", "CAMERA_GLANCE_PITCH", "CAMERA_GLANCE_BACK_FROMSPEED", "CAMERA_GLANCE_RISE_FROMSPEED",
  "CAMERA_GLANCE_MODE", "CAMERA_GLANCE_RETURN", "CAMERA_GLANCE_STACKING", "CAMERA_GLANCE_SNAP", "CAMERA_GLANCE_HOLD",
  "CAMERA_GLANCE_TAKEOVER", "CAMERA_FOLLOW_MODEL_TURN", "CAMERA_IN_TURN_SPEED"
]);
// the instant chats (schema.ts INSTANT_CHATS: 25), free text
const INSTANT_CHAT = /^INSTANT_CHAT_STRING_1_([1-9]|1\d|2[0-5])$/;
// a key of the keyboard (player 1's or a global action); touch layouts are page keys and stay
const KEY_LINE = /^KEYBOARD\s+(\d{1,10})\s+PLAYER_BIND\s+([A-Z][A-Z0-9_]{0,47})\s+([01])$/;
const NUMBER = /^-?\d{1,10}(\.\d{1,10})?$/;

// never synced whatever the list above says; kept for the tests to hold the list against
export const NEVER_ENGINE = /^(PASSWORD|USER_|AUTO_LOGIN_|PLAYER_\d|ADMIN|LOCAL_USER|GLOBAL_ID|SCENE_|BROWSER_|TRAIL_GLASS$|SCREEN_|FULLSCREEN|CUSTOM_SCREEN|COLORDEPTH|ZDEPTH|INCLUDE|SINCLUDE|RINCLUDE|QUIT|EXIT)/;

// the page's localStorage keys that are the player's, each with the values it may take. Not
// here: rc.touchLayout (per device), rc.cookies, rc.sharedComputer, the server lists, filters
// and bookmarks, private rooms, the look and arena tests, the compact HUD, once-only flags,
// anything about signing in, and SYNC_STATE_KEY
const PAGE_KEYS: Readonly<Record<string, RegExp>> = {
  "rc.hudStyle": /^classic$/,
  "rc.showFps": /^1$/,
  // MODERN's rubber warning glow (hudStyle.ts): "off" while it is off, else not set
  "rc.rubberGlow": /^off$/,
  // MODERN's alive count (hudStyle.ts): "1" while it is on, else not set
  "rc.aliveCount": /^1$/,
  // MODERN's kill feed (hudStyle.ts): "off" while it is off, else not set
  "rc.killFeed": /^off$/,
  // CLASSIC's kill feed (hudStyle.ts): "1" while it is on, else not set
  "rc.killFeedClassic": /^1$/,
  "rc.lang": /^[a-z]{2,3}(-[A-Za-z0-9]{2,8})?$/,
  // the settings profiles and My controls (settings/profiles.ts, settings/controls.ts check them again as
  // they read them): JSON arrays on one line
  "rc.profiles": /^\[[^\u0000-\u001f]*\]$/,
  "rc.controls": /^\[[^\u0000-\u001f]*\]$/
};
// the longest value a page key may have (MAX_LINE for the others)
export const PAGE_KEY_MAX: Readonly<Record<string, number>> = { "rc.profiles": 32000, "rc.controls": 32000 };

// the page settings a profile or a control step may set (settings/pageSettings.ts has their setters), each with the
// values it takes there: "1"/"0", or the HUD style's name
export const PROFILE_PAGE_VALUES: Readonly<Record<string, RegExp>> = {
  "rc.hudStyle": /^(modern|classic)$/,
  "rc.rubberGlow": /^[01]$/,
  "rc.aliveCount": /^[01]$/,
  "rc.killFeed": /^[01]$/,
  "rc.killFeedClassic": /^[01]$/
};

export const SYNCED_PAGE_KEYS: readonly string[] = Object.keys(PAGE_KEYS).sort();

// the page keys that hold lists of things with an id (settings/profiles.ts, settings/controls.ts), each with the most it
// keeps: two devices' lists are merged by id, not one replaced by the other (a conflict, a sign-in), and the account's
// null there means "none set", never "delete this device's"
const LIST_KEYS: Readonly<Record<string, number>> = { "rc.profiles": 8, "rc.controls": 16 };

export function isListKey(key: string): boolean {
  return Object.prototype.hasOwnProperty.call(LIST_KEYS, key);
}

function listOf(text: string | null): Array<Record<string, unknown>> {
  if (!text) return [];
  try {
    const data: unknown = JSON.parse(text);
    return Array.isArray(data) ? data.filter((x): x is Record<string, unknown> => !!x && typeof x === "object" && typeof (x as { id?: unknown }).id === "string") : [];
  } catch {
    return [];
  }
}

// a list key's two values as one: the account's (remote) items, then this device's that the account does not have. A
// control keeps its CONTROL_n unless the account's has it (then the lowest free one); what does not fit is left out
export function mergeList(key: string, local: string | null, remote: string | null): string | null {
  const max = LIST_KEYS[key] ?? 0;
  if (remote === null) return local;
  if (local === null) return remote;
  const out = listOf(remote).slice(0, max);
  const base = out.length;
  for (const item of listOf(local)) {
    if (out.length >= max) break;
    if (out.some((x) => x.id === item.id)) continue;
    const add = { ...item };
    if (typeof add.n === "number") {
      if (out.some((x) => x.n === add.n)) {
        let n = 1;
        while (n <= max && out.some((x) => x.n === n)) n++;
        if (n > max) continue;
        add.n = n;
      }
    }
    out.push(add);
  }
  const cap = PAGE_KEY_MAX[key] ?? MAX_LINE;
  let text = JSON.stringify(out);
  while (text.length > cap && out.length > base) {
    out.pop();
    text = JSON.stringify(out);
  }
  return text.length > cap ? remote : text;
}

const MAX_TEXT = 256 * 1024;
const MAX_LINE = 1024;

// ---- lines -----------------------------------------------------------------------------------

interface Setting {
  key: string; // the setting's identity for a merge: the name, or KEYBOARD <keysym>
  line: string; // the normalised user.cfg line
}

// an engine line on the allowlist, normalised (one blank between the words), or null
function engineSetting(raw: string): Setting | null {
  const line = raw.trim();
  if (!line || line.length > MAX_LINE || /[\u0000-\u0008\u000b-\u001f\u007f;]/.test(line)) return null;
  const m = /^(\S+)(?:\s+(.*))?$/.exec(line);
  if (!m) return null;
  const name = m[1].toUpperCase();
  const value = (m[2] ?? "").trim();
  if (NEVER_ENGINE.test(name)) return null;
  if (name === "KEYBOARD") {
    const k = KEY_LINE.exec(("KEYBOARD " + value).replace(/\s+/g, " ").toUpperCase());
    if (!k) return null;
    const keysym = String(Number(k[1]));
    return { key: "KEYBOARD " + keysym, line: `KEYBOARD ${keysym} PLAYER_BIND ${k[2]} ${k[3]}` };
  }
  if (INSTANT_CHAT.test(name)) return { key: name, line: value ? `${name} ${value}` : name };
  if (ENGINE_NAMES.has(name) && NUMBER.test(value)) return { key: name, line: `${name} ${value}` };
  return null;
}

function pageValue(key: string, value: unknown): string | null | undefined {
  const rule = PAGE_KEYS[key];
  if (!rule || key === SYNC_STATE_KEY) return undefined;
  if (value === null) return null;
  if (typeof value !== "string" || value.length > (PAGE_KEY_MAX[key] ?? MAX_LINE) || !rule.test(value)) return undefined;
  return value;
}

// ---- the blob --------------------------------------------------------------------------------

export interface ParsedBlob {
  engineLines: string[]; // for importConfig, sorted
  page: Record<string, string | null>; // a synced key and its value (null: remove it)
}

interface Settings {
  engine: Map<string, string>; // key -> line
  page: Map<string, string | null>;
}

function render(s: Settings): string {
  const engine = [...s.engine.entries()].sort((a, b) => (a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0)).map((e) => e[1]);
  const page = [...s.page.keys()].sort().map((k) => PAGE_PREFIX + k + "=" + JSON.stringify(s.page.get(k)));
  return [FORMAT_LINE, ...engine, ...page].join("\n") + "\n";
}

function engineOf(text: string, into: Map<string, string>) {
  // later lines win, as when the game loads the file
  for (const raw of text.slice(0, MAX_TEXT).split(/\r?\n/)) {
    const s = engineSetting(raw);
    if (s) into.set(s.key, s.line);
  }
}

// the blob of this device: exportConfig's text (user.cfg and the browser's device lines, which
// are left out here) and the page's localStorage values (getItem's, null when not set)
export function buildBlob(exportText: string, pageValues: Readonly<Record<string, string | null | undefined>>): string {
  const s: Settings = { engine: new Map(), page: new Map() };
  engineOf(exportText, s.engine);
  for (const key of SYNCED_PAGE_KEYS) {
    const raw = pageValues[key] ?? null;
    const v = pageValue(key, raw);
    // a list that does not fit (or does not read) is left out, so the account keeps its own: never sent as null
    if (v === undefined && raw !== null && isListKey(key)) continue;
    s.page.set(key, v === undefined ? null : v);
  }
  return render(s);
}

function read(text: string): Settings {
  const s: Settings = { engine: new Map(), page: new Map() };
  if (typeof text !== "string") return s;
  const lines = text.slice(0, MAX_TEXT).split(/\r?\n/);
  if (lines[0]?.trim() !== FORMAT_LINE) return s; // not a blob, or a format this page does not know
  for (const raw of lines.slice(1)) {
    const line = raw.trim();
    if (line.startsWith(PAGE_PREFIX)) {
      const m = /^(rc\.[A-Za-z0-9_.]+)=(.*)$/.exec(line.slice(PAGE_PREFIX.length));
      if (!m) continue;
      let value: unknown;
      try {
        value = JSON.parse(m[2]);
      } catch {
        continue;
      }
      const v = pageValue(m[1], value);
      if (v !== undefined) s.page.set(m[1], v);
      continue;
    }
    const e = engineSetting(line);
    if (e) s.engine.set(e.key, e.line);
  }
  return s;
}

// what a blob from the account may set here: allowlisted lines only, anything else dropped
export function parseBlob(text: string): ParsedBlob {
  const s = read(text);
  const engineLines = [...s.engine.entries()].sort((a, b) => (a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0)).map((e) => e[1]);
  const page: Record<string, string | null> = {};
  for (const k of [...s.page.keys()].sort()) page[k] = s.page.get(k) ?? null;
  return { engineLines, page };
}

// a cheap stable hash (FNV-1a, 32 bits, hex) of a blob's settings: the order of its lines and
// anything parseBlob drops do not change it
export function hashBlob(text: string): string {
  const canonical = render(read(text));
  let h = 0x811c9dc5;
  for (let i = 0; i < canonical.length; i++) {
    h ^= canonical.charCodeAt(i);
    h = Math.imul(h, 0x01000193) >>> 0;
  }
  return h.toString(16).padStart(8, "0");
}

// the page key that holds an engine setting (SHOW_FPS: hudStyle.ts applyFrameRate sets it from rc.showFps)
const ENGINE_PAGE_KEYS: ReadonlySet<string> = new Set(["rc.showFps"]);

// after an import of old settings on this device (configSync.ts keepLocal): this device's engine lines, all of them and
// only them (the import replaced the key map: none of the account's keys are added), and the account's page keys, this
// device's where the account has none and for the ones that hold an engine setting
export function keepEngineBlob(local: string, remote: string): string {
  const l = read(local);
  const r = read(remote);
  for (const [k, v] of r.page) {
    if (isListKey(k)) l.page.set(k, mergeList(k, l.page.get(k) ?? null, v));
    else if (!ENGINE_PAGE_KEYS.has(k) || !l.page.has(k)) l.page.set(k, v);
  }
  return render(l);
}

// mouse motion (SDLK_MOUSE_*): the browser never binds it (browser_user.cfg), so a blob from a browser leaves it out and
// that says nothing about the desktop's camera
const NOT_REMOVED_KEYS: ReadonlySet<number> = new Set([324, 325, 326, 327]);

// the keys this device has bound that the account's blob does not: the other device unbound them. A blob carries the
// whole key map of the device that sent it (exportConfig writes every bound key), so a key it lacks is a free key there.
// A blob with no key at all (an older account, an edited text) removes nothing
export function keysRemovedBy(local: string, remote: string): number[] {
  const l = read(local);
  const r = read(remote);
  if (![...r.engine.keys()].some((k) => k.startsWith("KEYBOARD "))) return [];
  const out: number[] = [];
  for (const k of l.engine.keys()) {
    if (!k.startsWith("KEYBOARD ") || r.engine.has(k)) continue;
    const sym = Number(k.slice(9));
    if (!NOT_REMOVED_KEYS.has(sym)) out.push(sym);
  }
  return out.sort((a, b) => a - b);
}

// the account's blob with this device's lists merged in (a sign-in on a device that has not synced with the account:
// its profiles and controls stay, configSync.ts)
export function withLocalLists(remote: string, local: string): string {
  const l = read(local);
  const r = read(remote);
  for (const [k, v] of l.page) if (isListKey(k)) r.page.set(k, mergeList(k, v, r.page.get(k) ?? null));
  return render(r);
}

// blob with from's lists in place of its own (what the account has of them: the hash an upload compares against)
export function withListsOf(blob: string, from: string): string {
  const b = read(blob);
  const f = read(from);
  for (const k of Object.keys(LIST_KEYS)) {
    if (f.page.has(k)) b.page.set(k, f.page.get(k) ?? null);
    else b.page.delete(k);
  }
  return render(b);
}

// the retry after a version conflict: every setting of both, the account's (remote) where both
// have one, this device's where only it has one
export function mergeBlobs(local: string, remote: string): string {
  const l = read(local);
  const r = read(remote);
  for (const [k, v] of r.engine) l.engine.set(k, v);
  for (const [k, v] of r.page) l.page.set(k, isListKey(k) ? mergeList(k, l.page.get(k) ?? null, v) : v);
  return render(l);
}

// ---- three ways ------------------------------------------------------------------------------

// a list key's two values with the one both came from: what only one side changed, added or removed is taken from it; an
// item both changed is this device's
function mergeList3(key: string, base: string | null, local: string | null, remote: string | null): string | null {
  if (local === base) return remote;
  if (remote === base || remote === local) return local;
  const b = new Map(listOf(base).map((x) => [x.id, JSON.stringify(x)]));
  const l = new Map(listOf(local).map((x) => [x.id, x]));
  const theirs = new Set(listOf(remote).map((x) => x.id));
  const ours = listOf(remote)
    .filter((x) => l.has(x.id) || b.get(x.id) !== JSON.stringify(x))
    .map((x) => {
      const mine = l.get(x.id);
      return mine && JSON.stringify(mine) !== b.get(x.id) ? { ...mine, ...(x.n === undefined ? {} : { n: x.n }) } : x;
    });
  const added = [...l.values()].filter((x) => !theirs.has(x.id) && b.get(x.id) !== JSON.stringify(x));
  return mergeList(key, JSON.stringify(added), JSON.stringify(ours));
}

// this device's settings and the account's, with the ones both had when they were last the same (base): a setting changed
// here since then stays, every other one is the account's
export function mergeThree(base: string, local: string, remote: string): string {
  const b = read(base);
  const l = read(local);
  const r = read(remote);
  const out: Settings = { engine: new Map(), page: new Map() };
  const keyMap = [...r.engine.keys()].some((k) => k.startsWith("KEYBOARD "));
  for (const k of new Set([...l.engine.keys(), ...r.engine.keys()])) {
    const mine = l.engine.get(k);
    const theirs = r.engine.get(k);
    const key = k.startsWith("KEYBOARD ");
    // (a setting gone here, not a key: this build does not know it, the account's stays)
    let line = mine === b.engine.get(k) || (mine === undefined && !key) ? theirs : mine;
    // the account has no line for it: a key is unbound there (keysRemovedBy), another setting is unknown to the device
    // that sent it
    if (line === undefined && theirs === undefined) {
      const unbound = key && keyMap && !NOT_REMOVED_KEYS.has(Number(k.slice(9)));
      if (!unbound) line = mine;
    }
    if (line !== undefined) out.engine.set(k, line);
  }
  for (const k of new Set([...l.page.keys(), ...r.page.keys()])) {
    const mine = l.page.get(k) ?? null;
    const theirs = r.page.has(k) ? r.page.get(k) ?? null : mine;
    const was = b.page.get(k) ?? null;
    out.page.set(k, isListKey(k) ? mergeList3(k, was, mine, theirs) : mine === was ? theirs : mine);
  }
  return render(out);
}

// this device's settings after expected was imported: as the game has them now, and expected's where they still read as
// before (the desktop page's copy of the game's settings follows a moment later)
export function afterImport(before: string, now: string, expected: string): string {
  const b = read(before);
  const n = read(now);
  const e = read(expected);
  for (const [k, v] of e.engine) {
    if (n.engine.get(k) === b.engine.get(k) && !NOT_REMOVED_KEYS.has(Number(k.slice(9)))) n.engine.set(k, v);
  }
  for (const k of [...n.engine.keys()]) {
    if (k.startsWith("KEYBOARD ") && !e.engine.has(k) && n.engine.get(k) === b.engine.get(k)) n.engine.delete(k);
  }
  return render(n);
}

// what this device and the account have in common after merged was applied here (local, afterImport): the
// account's value where merged kept another one, so that one still counts as changed here
export function sharedAfter(base: string, local: string, merged: string, remote: string): string {
  const b = read(base);
  const l = read(local);
  const m = read(merged);
  const r = read(remote);
  for (const [k, v] of r.engine) if (m.engine.get(k) !== v) l.engine.set(k, v);
  for (const k of [...l.engine.keys()]) if (!r.engine.has(k) && l.engine.get(k) !== b.engine.get(k)) l.engine.delete(k);
  for (const [k, v] of r.page) if ((m.page.get(k) ?? null) !== v) l.page.set(k, v);
  return render(l);
}
