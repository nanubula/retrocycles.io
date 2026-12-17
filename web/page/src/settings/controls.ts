// My controls: keys that flip a setting, cycle through steps, or switch profiles. The game only raises
// the `control` event for a key bound to CONTROL_n (API.md); what a press does is decided here. No note in the game:
// a press just changes the settings.
//
// A press picks the next step: when the values now match a step's settings (all of them; a profile
// step: that profile is on), the step after it runs, so a toggle always flips and a cycle goes on from whatever is on.
// Steps that cannot be matched (console lines only) go by the step this control last ran (per control, for the
// session). After the last step, the first.
//
// Pure: the game, the profiles and the storage come in through ControlHost (useMyControls.ts; the tests mock them).
// rc.controls (synced, sync.ts) keeps the list.
import { NEVER_ENGINE, PROFILE_PAGE_VALUES } from "./sync.ts";

export const CONTROLS_KEY = "rc.controls";
export const MAX_CONTROLS = 16; // CONTROL_1..CONTROL_16
export const MAX_STEPS = 8;
export const MAX_PROFILE_STEPS = 9; // a "cycle profiles" control: MAIN and the 8 profiles (profiles.ts MAX_PROFILES)
export const MAX_CONSOLE = 200; // characters in a step's console box
export const MAX_SETS = 8; // settings in one step
export const MAX_STEP_NAME = 16;
export const MAX_CONTROL_NAME = 24;
const MAX_TEXT = 32000; // sync.ts PAGE_KEY_MAX

export type ControlKind = "flip" | "cycle" | "profiles";

export interface Step {
  name: string;
  set: Record<string, string>; // engine names and page keys (pageSettings.ts), with their values
  console: string; // console lines (ADVANCED), one per line
  profile: string; // "" none, else a profile's id or "main" (profiles.ts MAIN)
}

export interface Control {
  id: string;
  n: number; // its action: CONTROL_<n>
  name: string;
  kind: ControlKind;
  steps: Step[];
}

export interface ControlHost {
  value(name: string): string | null; // the value now (null: unknown here)
  set(name: string, value: string): void; // through the Settings store (a profile that is on takes what it may)
  console(line: string): void; // aa.console: the player's own level
  profile(): string; // the profile on ("main" when none)
  useProfile(id: string): void;
  load(key: string): string | null;
  save(key: string, value: string | null): void;
  changed(): void;
}

const ID = /^[a-z0-9]{1,12}$/;
const ENGINE_NAME = /^[A-Z][A-Z0-9_]{0,47}$/;
const PROFILE_ID = /^[a-z0-9]{1,12}$/;
const KINDS: readonly ControlKind[] = ["flip", "cycle", "profiles"];

export function actionOf(n: number): string {
  return "CONTROL_" + n;
}

// a name a step may set: a game setting (never a login, a device or a command: sync.ts NEVER_ENGINE) or a page setting
export function settable(name: string): boolean {
  if (Object.prototype.hasOwnProperty.call(PROFILE_PAGE_VALUES, name)) return true;
  return ENGINE_NAME.test(name) && !NEVER_ENGINE.test(name) && !/^KEYBOARD|^INSTANT_CHAT_STRING/.test(name);
}

function cleanValue(name: string, v: unknown): string | null {
  if (typeof v !== "string") return null;
  if (Object.prototype.hasOwnProperty.call(PROFILE_PAGE_VALUES, name)) return PROFILE_PAGE_VALUES[name].test(v) ? v : null;
  if (v.length > 64 || /[\u0000-\u001f\u007f;]/.test(v)) return null;
  return v;
}

const cleanText = (s: unknown, max: number) => (typeof s === "string" ? s.replace(/[\u0000-\u001f\u007f]/g, "").replace(/\s+/g, " ").trim().slice(0, max) : "");

export function maxSteps(kind: ControlKind): number {
  return kind === "profiles" ? MAX_PROFILE_STEPS : MAX_STEPS;
}

// a console line a step may run: none that names a password, a login, the account's or the device's own settings or a
// remote file (sync.ts NEVER_ENGINE: the account refuses a blob with a password, and a synced control must not reach
// them on another device), in any of its ;-parts. INCLUDE and SINCLUDE of the player's own files stay (cam1.cfg)
export function consoleLineOk(line: string): boolean {
  return line.split(";").every((part) => {
    const name = (part.trim().split(/\s+/)[0] ?? "").toUpperCase();
    return !name || name === "INCLUDE" || name === "SINCLUDE" || !NEVER_ENGINE.test(name);
  });
}

// a step's console box: lines that consoleLineOk, 200 characters
export function cleanConsole(s: unknown): string {
  if (typeof s !== "string") return "";
  const lines = s
    .replace(/\r/g, "")
    .split("\n")
    .map((l) => l.replace(/[\u0000-\u001f\u007f]/g, "").trim())
    .filter((l) => l && consoleLineOk(l));
  return lines.join("\n").slice(0, MAX_CONSOLE);
}

export function cleanStep(raw: unknown): Step | null {
  const s = raw as Partial<Step> | null;
  if (!s || typeof s !== "object") return null;
  const set: Record<string, string> = {};
  if (s.set && typeof s.set === "object") {
    for (const [k, v] of Object.entries(s.set)) {
      if (Object.keys(set).length >= MAX_SETS) break;
      const c = settable(k) ? cleanValue(k, v) : null;
      if (c !== null) set[k] = c;
    }
  }
  const profile = typeof s.profile === "string" && PROFILE_ID.test(s.profile) ? s.profile : "";
  return { name: cleanText(s.name, MAX_STEP_NAME), set, console: cleanConsole(s.console), profile };
}

// rc.controls, read as controls can be made of: anything else dropped
export function parseControls(text: string | null): Control[] {
  if (!text || text.length > MAX_TEXT) return [];
  let data: unknown;
  try {
    data = JSON.parse(text);
  } catch {
    return [];
  }
  if (!Array.isArray(data)) return [];
  const out: Control[] = [];
  for (const raw of data) {
    if (out.length >= MAX_CONTROLS) break;
    const c = raw as Partial<Control> | null;
    if (!c || typeof c.id !== "string" || !ID.test(c.id) || out.some((x) => x.id === c.id)) continue;
    const n = Number(c.n);
    if (!Number.isInteger(n) || n < 1 || n > MAX_CONTROLS || out.some((x) => x.n === n)) continue;
    const kind = KINDS.includes(c.kind as ControlKind) ? (c.kind as ControlKind) : "cycle";
    const steps = (Array.isArray(c.steps) ? c.steps : []).slice(0, maxSteps(kind)).map(cleanStep).filter((s): s is Step => !!s);
    out.push({ id: c.id, n, name: cleanText(c.name, MAX_CONTROL_NAME), kind, steps });
  }
  return out;
}

// the list as rc.controls keeps it: the controls that fit in its size, in order
export function serializeControls(list: readonly Control[]): string {
  let kept = list.slice(0, MAX_CONTROLS);
  let text = JSON.stringify(kept);
  while (text.length > MAX_TEXT && kept.length) {
    kept = kept.slice(0, -1);
    text = JSON.stringify(kept);
  }
  return text;
}

// two setting values the same: as numbers when both are ("90" and "90.0"), else as text
export function sameValue(a: string | null, b: string): boolean {
  if (a === null) return false;
  const x = a.replace(/\\(.)/g, "$1").trim();
  const y = b.replace(/\\(.)/g, "$1").trim();
  if (x !== "" && y !== "" && Number.isFinite(Number(x)) && Number.isFinite(Number(y))) return Math.abs(Number(x) - Number(y)) < 1e-6;
  return x === y;
}

export function stepMatches(step: Step, host: Pick<ControlHost, "value" | "profile">): boolean {
  const names = Object.keys(step.set);
  if (!names.length && !step.profile) return false; // console lines only: never matched
  if (step.profile && step.profile !== host.profile()) return false;
  return names.every((k) => sameValue(host.value(k), step.set[k]));
}

// the index of the step a press runs; last: the step this control ran last in this session
export function nextStep(c: Control, host: Pick<ControlHost, "value" | "profile">, last?: number): number {
  const count = c.steps.length;
  if (!count) return -1;
  const known = last !== undefined && last >= 0 && last < count;
  // the step run last, when it still matches (two steps can match the same values)
  if (known && stepMatches(c.steps[last], host)) return (last + 1) % count;
  const at = c.steps.findIndex((s) => stepMatches(s, host));
  if (at >= 0) return (at + 1) % count;
  return known ? (last + 1) % count : 0;
}

// a step's work: the profile first (the settings after it go where Settings edits go then), the settings, the lines
export function runStep(step: Step, host: ControlHost): void {
  if (step.profile && step.profile !== host.profile()) host.useProfile(step.profile);
  for (const [k, v] of Object.entries(step.set)) host.set(k, v);
  for (const line of step.console.split("\n")) if (line.trim() && consoleLineOk(line.trim())) host.console(line.trim());
}

export interface Controls {
  list(): readonly Control[];
  get(id: string): Control | null;
  // a new control (null at MAX_CONTROLS): the lowest free CONTROL_n
  add(kind: ControlKind, name: string, steps: Step[]): Control | null;
  update(id: string, patch: Partial<Pick<Control, "name" | "steps">>): void;
  remove(id: string): Control | null;
  press(n: number): number; // the step run, -1 none
  reload(): void;
  version(): number;
  subscribe(fn: () => void): () => void;
}

export function createControls(host: ControlHost, newId: () => string = () => Math.random().toString(36).slice(2, 10) || "c"): Controls {
  let list = parseControls(host.load(CONTROLS_KEY));
  const last = new Map<string, number>();
  let version = 0;
  const listeners = new Set<() => void>();
  const changed = () => {
    // what is kept is what fits (serializeControls)
    const text = list.length ? serializeControls(list) : null;
    if (text) list = parseControls(text);
    host.save(CONTROLS_KEY, text);
    version++;
    for (const fn of listeners) fn();
    host.changed();
  };
  const cleanSteps = (kind: ControlKind, steps: Step[]) => steps.slice(0, maxSteps(kind)).map(cleanStep).filter((s): s is Step => !!s);

  return {
    list: () => list,
    get: (id) => list.find((c) => c.id === id) ?? null,
    add(kind, name, steps) {
      if (list.length >= MAX_CONTROLS) return null;
      let n = 1;
      while (list.some((c) => c.n === n)) n++;
      let id = newId();
      while (!ID.test(id) || list.some((c) => c.id === id)) id = newId() + String(n);
      const c: Control = { id, n, name: cleanText(name, MAX_CONTROL_NAME), kind, steps: cleanSteps(kind, steps) };
      list = [...list, c];
      changed();
      return c;
    },
    update(id, patch) {
      const c = list.find((x) => x.id === id);
      if (!c) return;
      const next: Control = { ...c, name: patch.name !== undefined ? cleanText(patch.name, MAX_CONTROL_NAME) : c.name, steps: patch.steps ? cleanSteps(c.kind, patch.steps) : c.steps };
      list = list.map((x) => (x.id === id ? next : x));
      if (patch.steps) last.delete(id);
      changed();
    },
    remove(id) {
      const c = list.find((x) => x.id === id) ?? null;
      if (!c) return null;
      list = list.filter((x) => x.id !== id);
      last.delete(id);
      changed();
      return c;
    },
    press(n) {
      const c = list.find((x) => x.n === n);
      if (!c) return -1;
      const at = nextStep(c, host, last.get(c.id));
      if (at < 0) return -1;
      last.set(c.id, at);
      runStep(c.steps[at], host);
      return at;
    },
    reload() {
      list = parseControls(host.load(CONTROLS_KEY));
      last.clear();
      version++;
      for (const fn of listeners) fn();
    },
    version: () => version,
    subscribe(fn) {
      listeners.add(fn);
      return () => listeners.delete(fn);
    }
  };
}

// ---- the page's one instance (useMyControls.ts) ------------------------------------------------

let current: Controls | null = null;
const currentListeners = new Set<() => void>();

export function setControls(c: Controls | null): void {
  current = c;
  for (const fn of currentListeners) fn();
}

export function controls(): Controls | null {
  return current;
}

export function onControlsSet(fn: () => void): () => void {
  currentListeners.add(fn);
  return () => currentListeners.delete(fn);
}
