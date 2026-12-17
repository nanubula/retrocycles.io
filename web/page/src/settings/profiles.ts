// Settings profiles: named sets of changes over the main settings. A profile holds only what was
// changed while it was on; everything else follows MAIN, so a later change to MAIN reaches every profile that did not
// set its own value. Keys are never in a profile, nor the name, the colour or the account.
//
// While a profile is on, its engine values are live and held (aa.holdConfig(name, "profile"), API.md): user.cfg,
// exportConfig and so the account's blob keep the MAIN values, and a game start keeps the hold. MAIN's value of an engine
// setting is the game's saved one when the setting is held already (a replay's look, the attract scene, a profile from
// before the page loaded again), never the live one; and a profile ends its holds with restore (the game puts MAIN back
// when the last hold ends, whatever order the holds end in). Its page values (the HUD
// tab's page switches, pageSettings.ts) are live in localStorage; their MAIN values are kept here and in MAIN_KEY, so the
// account sync sends MAIN (useConfigSync.ts) and a reload puts them back before the profile is applied again.
//
// Pure: the game and the page's storage come in through ProfileHost (useMyControls.ts wires the real ones; the tests mock
// them). profiles.list() is what rc.profiles keeps (synced, sync.ts); the profile that is on is this device's (rc.profile).
import { ENGINE_NAMES, PROFILE_PAGE_VALUES } from "./sync.ts";

export const PROFILES_KEY = "rc.profiles";
export const ACTIVE_KEY = "rc.profile";
export const MAIN_KEY = "rc.profileMain";
export const MAIN = "main"; // the main settings' id (a control's step and the menu say "use MAIN")
export const MAX_PROFILES = 8; // besides MAIN
export const MAX_NAME = 20;

export interface Profile {
  id: string;
  name: string;
  modes: string[]; // the game modes that turn it on (not used yet)
  values: Record<string, string>; // engine names and page keys, the profile's values
}

export interface ProfileHost {
  // the player's own value now (engine: the attract scene's masked items as the player has them; page: pageSettings.ts),
  // null for a name this client does not know
  value(name: string): string | null;
  // MAIN's value of an engine setting while it is held (getConfig's `saved`), null when not held
  saved(name: string): string | null;
  // engine values: hold (kind "profile"), set, then end the holds in restore with their values back (the value given
  // is MAIN's as the page knows it, for a game that cannot restore), as one change
  setEngine(set: Array<[string, string]>, hold: string[], restore: Array<[string, string]>): void;
  restoreAll(): void; // every profile hold ends, its values back (holds from before the page loaded again)
  setPage(key: string, value: string): void; // a page setting through its setter
  load(key: string): string | null; // localStorage
  save(key: string, value: string | null): void;
  changed(): void; // the profiles or the values changed: the sheet renders again, the account sync looks
}

const NUMBER = /^-?\d{1,10}(\.\d{1,10})?$/;
const ID = /^[a-z0-9]{1,12}$/;
const MODE = /^[a-z0-9-]{1,24}$/;

// identity rows stay MAIN
const NOT_IN_PROFILE = /^COLOR_[RGB]_1$/;

export function isPageName(name: string): boolean {
  return Object.prototype.hasOwnProperty.call(PROFILE_PAGE_VALUES, name);
}

// may a profile hold this setting: the account's engine settings and the page's HUD switches
export function profileable(name: string): boolean {
  return (ENGINE_NAMES.has(name) && !NOT_IN_PROFILE.test(name)) || isPageName(name);
}

function valueOk(name: string, value: unknown): value is string {
  if (typeof value !== "string") return false;
  if (isPageName(name)) return PROFILE_PAGE_VALUES[name].test(value);
  return NUMBER.test(value);
}

export function cleanName(name: string): string {
  return name.replace(/[\u0000-\u001f\u007f]/g, "").replace(/\s+/g, " ").trim().slice(0, MAX_NAME);
}

// rc.profiles, read as a list a profile can be made of: anything else dropped
export function parseProfiles(text: string | null): Profile[] {
  if (!text) return [];
  let data: unknown;
  try {
    data = JSON.parse(text);
  } catch {
    return [];
  }
  if (!Array.isArray(data)) return [];
  const out: Profile[] = [];
  for (const raw of data) {
    if (out.length >= MAX_PROFILES) break;
    const p = raw as Partial<Profile> | null;
    if (!p || typeof p.id !== "string" || !ID.test(p.id) || p.id === MAIN || out.some((x) => x.id === p.id)) continue;
    const name = typeof p.name === "string" ? cleanName(p.name) : "";
    if (!name) continue;
    const modes = Array.isArray(p.modes) ? p.modes.filter((m): m is string => typeof m === "string" && MODE.test(m)).slice(0, 16) : [];
    const values: Record<string, string> = {};
    if (p.values && typeof p.values === "object") {
      for (const [k, v] of Object.entries(p.values)) if (profileable(k) && valueOk(k, v)) values[k] = v;
    }
    out.push({ id: p.id, name, modes, values });
  }
  return out;
}

const MAX_TEXT = 32000; // sync.ts PAGE_KEY_MAX

// the list as rc.profiles keeps it: the profiles that fit in its size, in order
export function serializeProfiles(list: readonly Profile[]): string {
  let kept = list.slice(0, MAX_PROFILES).map((p) => ({ id: p.id, name: p.name, modes: p.modes, values: p.values }));
  let text = JSON.stringify(kept);
  while (text.length > MAX_TEXT && kept.length) {
    kept = kept.slice(0, -1);
    text = JSON.stringify(kept);
  }
  return text;
}

export interface Profiles {
  list(): readonly Profile[];
  active(): Profile | null;
  activeId(): string; // MAIN when none
  use(id: string): void;
  create(name: string): Profile | null; // null at MAX_PROFILES or without a name; it is turned on
  rename(id: string, name: string): void;
  remove(id: string): void;
  setModes(id: string, modes: string[]): void;
  // a Settings edit while a profile is on: true when the profile took it (the caller still sets the value live)
  route(name: string, value: string): boolean;
  sets(name: string): boolean; // the profile that is on sets it
  value(name: string): string | undefined; // the profile's value of a name it sets
  mainValue(name: string): string | undefined; // MAIN's value of a name the profile that is on sets
  reset(name: string): void; // the row follows MAIN again
  init(): void; // at the start: MAIN's page values back, then the profile that was on
  around<T>(fn: () => T): T; // MAIN live while fn runs (an import of the account's settings)
  reload(): void; // rc.profiles changed (the account's)
  version(): number;
  subscribe(fn: () => void): () => void;
}

export function createProfiles(host: ProfileHost, newId: () => string = () => Math.random().toString(36).slice(2, 10) || "p"): Profiles {
  let list = parseProfiles(host.load(PROFILES_KEY));
  let activeId = MAIN;
  // MAIN's values of the names the profile that is on sets, as they were when it took them
  const main = new Map<string, string>();
  let version = 0;
  const listeners = new Set<() => void>();

  const notify = () => {
    version++;
    for (const fn of listeners) fn();
    host.changed();
  };
  const saveList = () => {
    // what is kept is what fits (serializeProfiles)
    const text = list.length ? serializeProfiles(list) : null;
    const kept = text ? (JSON.parse(text) as unknown[]).length : 0;
    if (kept < list.length) list = list.slice(0, kept);
    host.save(PROFILES_KEY, text);
  };
  const saveMainPage = () => {
    const page: Record<string, string> = {};
    for (const [k, v] of main) if (isPageName(k)) page[k] = v;
    host.save(MAIN_KEY, Object.keys(page).length ? JSON.stringify(page) : null);
  };
  const find = (id: string) => list.find((p) => p.id === id) ?? null;
  // MAIN's value now: an engine setting held already has it saved (the live value is the holder's)
  const mainNow = (name: string): string | null => {
    const now = host.value(name);
    if (now === null || isPageName(name)) return now;
    return host.saved(name) ?? now;
  };

  // the profile's values live (engine ones held), MAIN's kept
  function apply(p: Profile) {
    const set: Array<[string, string]> = [];
    const hold: string[] = [];
    for (const [name, v] of Object.entries(p.values)) {
      if (!profileable(name)) continue;
      const now = mainNow(name);
      if (now === null) continue;
      main.set(name, now);
      if (isPageName(name)) host.setPage(name, v);
      else {
        hold.push(name);
        set.push([name, v]);
      }
    }
    if (hold.length) host.setEngine(set, hold, []);
    activeId = p.id;
    saveMainPage();
  }

  // MAIN's values live again, the holds ended (with restore: the game's saved values back)
  function leave() {
    const restore: Array<[string, string]> = [];
    for (const [name, v] of main) {
      if (isPageName(name)) host.setPage(name, v);
      else restore.push([name, v]);
    }
    if (restore.length) host.setEngine([], [], restore);
    main.clear();
    activeId = MAIN;
    saveMainPage();
  }

  function use(id: string) {
    const next = id === MAIN ? null : find(id);
    if ((next?.id ?? MAIN) === activeId) return;
    leave();
    if (next) apply(next);
    host.save(ACTIVE_KEY, next ? next.id : null);
    notify();
  }

  const api: Profiles = {
    list: () => list,
    active: () => (activeId === MAIN ? null : find(activeId)),
    activeId: () => activeId,
    use,
    create(name) {
      const clean = cleanName(name);
      if (list.length >= MAX_PROFILES || !clean) return null;
      let id = newId();
      while (!ID.test(id) || id === MAIN || find(id)) id = newId() + String(list.length);
      const p: Profile = { id, name: clean, modes: [], values: {} };
      list = [...list, p];
      saveList();
      use(p.id);
      return p;
    },
    rename(id, name) {
      const clean = cleanName(name);
      const p = find(id);
      if (!p || !clean || clean === p.name) return;
      list = list.map((x) => (x.id === id ? { ...x, name: clean } : x));
      saveList();
      notify();
    },
    remove(id) {
      if (!find(id)) return;
      if (activeId === id) use(MAIN);
      list = list.filter((p) => p.id !== id);
      saveList();
      notify();
    },
    setModes(id, modes) {
      if (!find(id)) return;
      const clean = modes.filter((m) => MODE.test(m)).slice(0, 16);
      list = list.map((x) => (x.id === id ? { ...x, modes: clean } : x));
      saveList();
      notify();
    },
    route(name, value) {
      const p = api.active();
      if (!p || !profileable(name) || !valueOk(name, value)) return false;
      if (!main.has(name)) {
        const now = mainNow(name);
        if (now === null) return false;
        main.set(name, now);
        if (!isPageName(name)) host.setEngine([], [name], []);
        else saveMainPage();
      }
      const values = { ...p.values, [name]: value };
      list = list.map((x) => (x.id === p.id ? { ...x, values } : x));
      saveList();
      notify();
      return true;
    },
    sets: (name) => !!api.active() && Object.prototype.hasOwnProperty.call(api.active()!.values, name),
    value: (name) => (api.sets(name) ? api.active()!.values[name] : undefined),
    mainValue: (name) => (api.sets(name) ? main.get(name) : undefined),
    reset(name) {
      const p = api.active();
      if (!p || !Object.prototype.hasOwnProperty.call(p.values, name)) return;
      const values = { ...p.values };
      delete values[name];
      list = list.map((x) => (x.id === p.id ? { ...x, values } : x));
      const was = main.get(name);
      main.delete(name);
      if (was !== undefined) {
        if (isPageName(name)) host.setPage(name, was);
        else host.setEngine([], [], [[name, was]]);
      }
      saveMainPage();
      saveList();
      notify();
    },
    init() {
      // the game's profile holds from before (the desktop page loads again while the game runs on) end first, their
      // values back: MAIN live, read as MAIN below. A game that started with this page has none
      host.restoreAll();
      // the page values a profile had live when the page went away are MAIN's again first
      let page: unknown = null;
      try {
        page = JSON.parse(host.load(MAIN_KEY) ?? "null");
      } catch {
        page = null;
      }
      if (page && typeof page === "object") {
        for (const [k, v] of Object.entries(page as Record<string, unknown>)) if (isPageName(k) && valueOk(k, v)) host.setPage(k, v);
      }
      host.save(MAIN_KEY, null);
      main.clear();
      activeId = MAIN;
      const id = host.load(ACTIVE_KEY);
      const p = id ? find(id) : null;
      if (p) apply(p);
      else if (id) host.save(ACTIVE_KEY, null);
      notify();
    },
    around(fn) {
      const id = activeId;
      if (id === MAIN) return fn();
      leave();
      try {
        return fn();
      } finally {
        const p = find(id);
        if (p) apply(p);
      }
    },
    reload() {
      const id = activeId;
      leave();
      list = parseProfiles(host.load(PROFILES_KEY));
      const p = find(id);
      if (p) apply(p);
      else host.save(ACTIVE_KEY, null);
      notify();
    },
    version: () => version,
    subscribe(fn) {
      listeners.add(fn);
      return () => listeners.delete(fn);
    }
  };
  return api;
}

// ---- the page's one instance (useMyControls.ts makes it once the game is ready) ----------------

let current: Profiles | null = null;
const currentListeners = new Set<() => void>();

export function setProfiles(p: Profiles | null): void {
  current = p;
  for (const fn of currentListeners) fn();
}

export function profiles(): Profiles | null {
  return current;
}

export function onProfilesSet(fn: () => void): () => void {
  currentListeners.add(fn);
  return () => currentListeners.delete(fn);
}

// store.ts: a Settings edit goes to the profile that is on when it may (true: the profile took it)
export function routeSetting(name: string, value: string): boolean {
  return current ? current.route(isPageName(name) ? name : name.toUpperCase(), value) : false;
}
