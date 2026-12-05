// Games are played in the home screen's arena, the attract scene's stadium (API.md "The attract
// scene"), instead of the stock rim and floor. It is the default; a player can still pick the
// classic arena (Settings, GRAPHICS). While a session runs (a room, the local game or a replay) the client gets the
// scene's look as game settings: the low rim and no sky the stadium needs, the scene's floor
// detail, floor reflection and short explosion rays. Back at the home screen the player's own
// values return and are saved again, because every session end saves user.cfg with whatever
// was in force, and user.cfg is shared with the main page (same origin).
//
// Two choices on the Settings sheet's GRAPHICS tab (settings/schema.ts), kept here in
// localStorage because the game saves neither: the arena (STADIUM: 1 stadium, the default; 0
// classic, the player's own look untouched) and the arena lights' level (STADIUM_INTENSITY, 0 off to 1.5, 1 the
// look; the floor's reflection of them, STADIUM_REFLECT, follows it; they light the home screen's stadium too).
//
// A page that goes away during a session cannot put the player's values back: a quit in a game (the game saves
// user.cfg before it closes the page), the desktop client's page closed in a game (DESKTOP_CLOSE_PAGE_IN_GAME). The
// game then saved the look as the player's own (the high rim came back off after a restart). So the player's values
// are kept in localStorage while the look is in force, and the next page load out of a session puts them back.
import type { Aa, AaState } from "./aa/types";

// games use the stadium arena unless the player picks the classic one
export const ARENA_TEST = true;

const IN_SESSION = new Set(["connecting", "syncing", "playing", "fetching", "local", "replay"]);
const KEY_ARENA = "rc.arena"; // "stadium" | "classic"
const KEY_LIGHTS = "rc.arenaLights"; // "on" (1) | "off" (0) | another level ("0.6")
const KEY_OWN = "rc.arenaOwn"; // the player's values while the look is in force (JSON), else not set
const REFLECT_ON = 0.5; // STADIUM_REFLECT's default, at the lights' level 1
const LIGHTS_MAX = 1.5;

// the arena lights' level: the stored choice, else 1 (the look)
function lightsLevel(): number {
  const v = read(KEY_LIGHTS);
  if (v === null || v === "on") return 1;
  if (v === "off") return 0;
  const n = Number(v);
  return Number.isFinite(n) ? Math.min(Math.max(n, 0), LIGHTS_MAX) : 1;
}

const short = (n: number) => String(Math.round(n * 1000) / 1000);

// the lights' level into the game, with the floor's reflection of them
function setLights(aa: Pick<Aa, "setConfig">, level: number) {
  aa.setConfig("STADIUM_INTENSITY", short(level));
  aa.setConfig("STADIUM_REFLECT", short(REFLECT_ON * level));
}
// the items the attract scene keeps its own values of while it runs (settings/store.ts SCENE_MASKED): a value set
// during the scene is lost when it stops, so they are set with the scene stopped
const SCENE_KEEPS = new Set(["UPPER_SKY", "LOWER_SKY"]);

// [game setting, the scene setting it takes its value from, or a fixed value]. Not the floor:
// games keep the player's FLOOR_DETAIL and the tiers' FLOOR_REFLECT (no trail mirror in play)
const LOOK: Array<[string, string]> = [
  ["HIGH_RIM", "=0"],
  ["UPPER_SKY", "=0"],
  ["LOWER_SKY", "=0"],
  ["EXPLOSION_RAY_LENGTH", "SCENE_EXPLOSION_RAYS"]
];

function read(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function write(key: string, value: string) {
  try {
    localStorage.setItem(key, value);
  } catch {
    // private mode or blocked storage: the choice lasts until the reload
  }
}

function readOwn(): Record<string, string> | null {
  const text = read(KEY_OWN);
  if (!text) return null;
  try {
    const data = JSON.parse(text) as unknown;
    if (!data || typeof data !== "object") return null;
    const out: Record<string, string> = {};
    for (const [name] of LOOK) {
      const v = (data as Record<string, unknown>)[name];
      if (typeof v === "string" && v.length <= 64) out[name] = v;
    }
    return Object.keys(out).length ? out : null;
  } catch {
    return null;
  }
}

function writeOwn(own: Record<string, string> | null) {
  try {
    if (own && Object.keys(own).length) localStorage.setItem(KEY_OWN, JSON.stringify(own));
    else localStorage.removeItem(KEY_OWN);
  } catch {
    // blocked storage: as before, a page that goes away in a session leaves the look saved
  }
}

function sessionNow(aa: Aa): boolean {
  try {
    return IN_SESSION.has(aa.getState().state);
  } catch {
    return false;
  }
}

// the player's values back into the game, and saved
function putBack(aa: Aa, values: Record<string, string>) {
  let k = 0;
  if (Object.keys(values).some((name) => SCENE_KEEPS.has(name))) {
    try {
      const st = aa.getState();
      k = st.state === "scene" ? st.sceneState || 1 : 0;
    } catch {
      k = 0;
    }
  }
  if (k) aa.sceneStop();
  for (const [name, v] of Object.entries(values)) aa.setConfig(name, v);
  if (k) aa.scene(k);
  aa.saveConfig();
}

// the arena choices into the game (the game saves neither); `fallback`: the arena while the player chose none
function applyChoices(aa: Aa, fallback: "stadium" | "classic") {
  aa.setConfig("STADIUM", (read(KEY_ARENA) ?? fallback) === "classic" ? "0" : "1");
  setLights(aa, lightsLevel());
}

// the look of a session this page did not see end (see the top): the player's values back. Not during a session: the
// page came back in a game, and its restore() puts them back at the end
function leftOver(aa: Aa): Record<string, string> | null {
  const own = readOwn();
  if (!own || sessionNow(aa)) return own;
  putBack(aa, own);
  writeOwn(null);
  return null;
}

// The desktop client's COMPETITIVE tier has no stadium game (aa/useClient.ts competitiveDesktop): its arena is the
// classic one. That arena is kept as the player's choice unless they made one, so the stadium does not come by itself
// when they leave the tier (it did after a restart, with the default stadium). A choice made here is kept too
export function installCompetitiveArena(aa: Aa): () => void {
  leftOver(aa);
  if (read(KEY_ARENA) === null) write(KEY_ARENA, "classic");
  applyChoices(aa, "classic");
  return () => {};
}

// the running build's hooks (installArenaTest), for the Settings store's noteArena
let current: { aa: Aa; stadium(): boolean; apply(): void; restore(): void; inSession(): boolean; player(name: string, value: string): void } | null = null;

export function installArenaTest(aa: Aa): () => void {
  // the player's values, each read the first time the look sets it: at the start of a session (the scene has stopped
  // by then, so getConfig answers with them, not with the scene's), HIGH_RIM before a game or a replay starts (rimNow).
  // A page that came back during a session takes the ones the page before it kept
  let own: Record<string, string> | null = leftOver(aa);
  let applied = own !== null; // any of the look is set: restore() puts the player's values back
  let whole = false; // all of it

  applyChoices(aa, "stadium");

  const stadium = () => aa.getConfig("STADIUM")?.value !== "0";
  const inSession = () => sessionNow(aa);

  const value = (from: string): string | null => {
    if (from.startsWith("=")) return from.slice(1);
    return aa.getConfig(from)?.value ?? null;
  };

  // the player's value of a setting, read the first time the look sets it, and kept (see the top)
  const take = (name: string): boolean => {
    own ??= {};
    if (!(name in own)) {
      const item = aa.getConfig(name);
      if (item) {
        own[name] = item.value;
        writeOwn(own);
      }
    }
    return name in own;
  };

  const apply = () => {
    if (!stadium()) return;
    for (const [name, from] of LOOK) {
      const v = value(from);
      if (take(name) && v !== null) aa.setConfig(name, v);
    }
    applied = true;
    whole = true;
  };

  // a game or a replay about to start: the low rim before its first round is built. A rim wall takes HIGH_RIM when the
  // round's arena is built (eWallRim), and the desktop client's `local` and `replay` states come to the page after
  // that: the first round of Training and of a replay had the high rim over the stands, their later rounds the low one. The
  // rest comes with the state, once the home background has stopped (it holds the skies)
  const rimNow = () => {
    if (!stadium() || !take("HIGH_RIM")) return;
    aa.setConfig("HIGH_RIM", "0");
    applied = true;
  };

  const restore = () => {
    if (!applied || !own) return;
    applied = false;
    whole = false;
    for (const [name, v] of Object.entries(own)) aa.setConfig(name, v);
    aa.saveConfig();
    writeOwn(null);
  };
  // a page that goes away: the values back as well as it can, but kept for the next load. The desktop client saved
  // user.cfg before it closed the page, and a game may still run (the page closed in a game)
  const leaving = () => {
    if (!applied || !own) return;
    const kept = own;
    restore();
    writeOwn(kept);
  };

  // the player set one of the look's settings themselves (the Settings sheet) while the look is in force: that value
  // is theirs, and the end of the session keeps it
  const player = (name: string, value: string) => {
    if (!applied || !own || !(name in own)) return;
    own[name] = value;
    writeOwn(own);
  };

  const off = aa.on("state", (s: AaState) => {
    if (IN_SESSION.has(s.state)) {
      if (!whole) apply();
    } else restore();
  });
  // the rounds of a session: again, in case anything set them back meanwhile
  const offRound = aa.on("round", (e: { state: string }) => {
    if (e.state === "started" && applied) apply();
  });
  // every way into a session calls one of these (Training, a room from Quick Play, the server browser or Direct
  // Connect, a replay): the rim goes first, so the client has it before it builds the first arena (the desktop host
  // keeps the calls in order). A refused call puts the player's values back
  const into = ["connect", "startLocal", "replayLoad"] as const;
  const calls = aa as unknown as Record<string, ((...args: unknown[]) => boolean) | undefined>;
  const plain = new Map<string, (...args: unknown[]) => boolean>();
  for (const name of into) {
    const call = calls[name];
    if (typeof call !== "function") continue;
    plain.set(name, call);
    calls[name] = (...args: unknown[]) => {
      const starts = !inSession();
      if (starts) rimNow();
      const taken = call.apply(aa, args);
      if (starts && !taken && !inSession()) restore();
      return taken;
    };
  }
  // a closed tab: the player's values first (the leave's disconnect ends the session after this)
  window.addEventListener("pagehide", leaving);
  current = { aa, stadium, apply, restore, inSession, player };
  console.info("arena: games use the home screen's arena (STADIUM)");
  return () => {
    for (const [name, call] of plain) calls[name] = call;
    off();
    offRound();
    window.removeEventListener("pagehide", leaving);
    current = null;
  };
}

// the player chose an arena (or the COMPETITIVE tier's classic one was kept for them)
export function arenaChosen(): boolean {
  return read(KEY_ARENA) !== null;
}

// the Settings store tells us about every value it writes: the arena choices are remembered (also in the desktop
// client's COMPETITIVE tier, which has no stadium game), and a change of arena during a game takes effect at once
export function noteArena(name: string, value: string): void {
  if (!ARENA_TEST) return;
  const n = name.toUpperCase();
  if (n === "STADIUM") {
    write(KEY_ARENA, value === "0" ? "classic" : "stadium");
    if (current?.inSession()) {
      if (current.stadium()) current.apply();
      else current.restore();
    }
  } else if (n === "STADIUM_INTENSITY") {
    const n = Number(value);
    const level = Number.isFinite(n) ? Math.min(Math.max(n, 0), LIGHTS_MAX) : 1;
    write(KEY_LIGHTS, level === 0 ? "off" : level === 1 ? "on" : short(level));
    current?.aa.setConfig("STADIUM_REFLECT", short(REFLECT_ON * level));
  } else current?.player(n, value);
}
