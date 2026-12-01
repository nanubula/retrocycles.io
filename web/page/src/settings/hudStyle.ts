// The HUD style (the HUD tab's first row): MODERN, the page's own meters on every
// device (components/CycleHud.tsx: rubber left, the brakes, the speed; compact.ts useGameHud turns
// the game's gauges and its score, fastest, alive and ping off while a game runs), or CLASSIC, the
// game's own HUD (gHud.cpp) with the HUD tab's switches. A page choice, kept in localStorage
// (`rc.hudStyle`: "classic", or nothing for MODERN, the default). Picking CLASSIC turns the game's
// readouts on (CLASSIC_HUD_VALUES), so it shows the whole classic HUD whatever MODERN left.
//
// And the frame rate counter (`rc.showFps`, "1" when on; off by default): a saved user.cfg
// cannot be relied on to keep it, so the page sets SHOW_FPS from this on every load (applyFrameRate) and the
// GRAPHICS row's switch writes it here too (noteFrameRateSetting, from the Settings store).
//
// And MODERN's rubber warning glow, the screen's edges warming as rubber runs out (CycleHud.tsx):
// on by default; a switch under the HUD style turns it off for players who find it distracting
// (`rc.rubberGlow`: "off", or nothing for on). The rail's cells and colours stay.
//
// And MODERN's alive count, the teammates and the enemies still riding, beside the rail (CycleHud.tsx):
// off by default (`rc.aliveCount`: "1" while it is on).
//
// And MODERN's kill feed (GameFeed.tsx): on by default; off (`rc.killFeed`: "off", or nothing for on), its events show
// in the chat at rest, as they do with CLASSIC.
//
// And CLASSIC's kill feed, the same feed over the game's own HUD: off by default, so CLASSIC stays
// as it was (`rc.killFeedClassic`: "1" while it is on). The page draws it in the browser (GameFeed.tsx), the game on the
// desktop client (HUD_KILL_FEED_CLASSIC, src/tron/gHudFeed.cpp); below the classic clock and frame rate at the top right.
import { useSyncExternalStore } from "react";
import type { Aa } from "../aa/types";
import { isDesktop } from "../aa/host/interface";

export type HudStyle = "modern" | "classic";

const KEY = "rc.hudStyle";
const FPS_KEY = "rc.showFps";
const GLOW_KEY = "rc.rubberGlow";
const ALIVE_KEY = "rc.aliveCount";
const FEED_KEY = "rc.killFeed";
const CLASSIC_FEED_KEY = "rc.killFeedClassic";

// CLASSIC's readouts, set once when it is picked; the HUD tab's switches change them from there
export const CLASSIC_HUD_VALUES: Record<string, string> = {
  SHOW_HUD: "1",
  SHOW_SPEED: "1",
  SHOW_RUBBER: "1",
  SHOW_BRAKE: "1",
  SHOW_PING: "1",
  SHOW_SCORE: "1",
  SHOW_ALIVE: "1",
  SHOW_FASTEST: "1"
};

function read(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function write(key: string, value: string | null) {
  try {
    if (value === null) localStorage.removeItem(key);
    else localStorage.setItem(key, value);
  } catch {
    // blocked storage: the choice lasts for this page load
  }
}

let style: HudStyle = read(KEY) === "classic" ? "classic" : "modern";
const listeners = new Set<() => void>();

export function hudStyle(): HudStyle {
  return style;
}

export function setHudStyle(next: HudStyle): void {
  if (next === style) return;
  style = next;
  write(KEY, next === "classic" ? "classic" : null);
  for (const fn of listeners) fn();
}

// the desktop client's INTERFACE_HUD and this style say the same thing; a change on either side moves the other
export function followInterfaceHud(aa: Aa): void {
  if (!isDesktop()) return;
  const part = () => aa.getConfig("INTERFACE_HUD")?.value;
  const pull = () => {
    const wanted: HudStyle = part() === "0" ? "classic" : "modern";
    if (wanted !== style) setHudStyle(wanted);
  };
  pull();
  listeners.add(() => {
    // MODERN is the game's own drawing of this HUD (2, src/tron/gHudModern.cpp): no page over the game. A player who
    // set 1 (the page's meters) keeps it
    const now = part();
    if (style === "classic" ? now !== "0" : now === "0") aa.setConfig("INTERFACE_HUD", style === "classic" ? "0" : "2");
  });
  window.setInterval(pull, 500);
  // the game draws the glow, the alive count and the kill feed then (and CLASSIC's kill feed): it follows the page's
  // switches
  const tell = () => {
    aa.setConfig("HUD_RUBBER_GLOW", glow ? "1" : "0");
    aa.setConfig("HUD_ALIVE_COUNT", aliveShown ? "1" : "0");
    aa.setConfig("HUD_KILL_FEED", feedShown ? "1" : "0");
    aa.setConfig("HUD_KILL_FEED_CLASSIC", classicFeedShown ? "1" : "0");
  };
  tell();
  glowListeners.add(tell);
  aliveListeners.add(tell);
  feedListeners.add(tell);
  classicFeedListeners.add(tell);
}

export function useHudStyle(): HudStyle {
  return useSyncExternalStore(
    (fn) => {
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    hudStyle,
    hudStyle
  );
}

// ---- the rubber warning glow -----------------------------------------------------------------

let glow = read(GLOW_KEY) !== "off";
const glowListeners = new Set<() => void>();

export function rubberGlow(): boolean {
  return glow;
}

export function setRubberGlow(on: boolean): void {
  if (on === glow) return;
  glow = on;
  write(GLOW_KEY, on ? null : "off");
  for (const fn of glowListeners) fn();
}

export function useRubberGlow(): boolean {
  return useSyncExternalStore(
    (fn) => {
      glowListeners.add(fn);
      return () => glowListeners.delete(fn);
    },
    rubberGlow,
    rubberGlow
  );
}

// ---- the alive count -------------------------------------------------------------------------

let aliveShown = read(ALIVE_KEY) === "1";
const aliveListeners = new Set<() => void>();

export function aliveCount(): boolean {
  return aliveShown;
}

export function setAliveCount(on: boolean): void {
  if (on === aliveShown) return;
  aliveShown = on;
  write(ALIVE_KEY, on ? "1" : null);
  for (const fn of aliveListeners) fn();
}

export function useAliveCount(): boolean {
  return useSyncExternalStore(
    (fn) => {
      aliveListeners.add(fn);
      return () => aliveListeners.delete(fn);
    },
    aliveCount,
    aliveCount
  );
}

// ---- the kill feed ---------------------------------------------------------------------------

let feedShown = read(FEED_KEY) !== "off";
const feedListeners = new Set<() => void>();

export function killFeed(): boolean {
  return feedShown;
}

export function setKillFeed(on: boolean): void {
  if (on === feedShown) return;
  feedShown = on;
  write(FEED_KEY, on ? null : "off");
  for (const fn of feedListeners) fn();
}

export function useKillFeed(): boolean {
  return useSyncExternalStore(
    (fn) => {
      feedListeners.add(fn);
      return () => feedListeners.delete(fn);
    },
    killFeed,
    killFeed
  );
}

// ---- CLASSIC's kill feed -----------------------------------------------------------------------

let classicFeedShown = read(CLASSIC_FEED_KEY) === "1";
const classicFeedListeners = new Set<() => void>();

export function classicKillFeed(): boolean {
  return classicFeedShown;
}

export function setClassicKillFeed(on: boolean): void {
  if (on === classicFeedShown) return;
  classicFeedShown = on;
  write(CLASSIC_FEED_KEY, on ? "1" : null);
  for (const fn of classicFeedListeners) fn();
}

export function useClassicKillFeed(): boolean {
  return useSyncExternalStore(
    (fn) => {
      classicFeedListeners.add(fn);
      return () => classicFeedListeners.delete(fn);
    },
    classicKillFeed,
    classicKillFeed
  );
}

// the desktop client's game draws the feed with this INTERFACE_HUD: MODERN (2) while `modernOn`, its classic HUD (0)
// while `classicOn`; with the page's meters (1) the page draws it (compact.ts gameDrawsFeed)
export function gameFeedFor(interfaceHud: string | undefined, modernOn: boolean, classicOn: boolean): boolean {
  return interfaceHud === "2" ? modernOn : interfaceHud === "0" ? classicOn : false;
}

// ---- the frame rate counter ------------------------------------------------------------------

let fpsMemo: boolean | null = null; // when storage is blocked

export function frameRateShown(): boolean {
  return fpsMemo ?? read(FPS_KEY) === "1";
}

// the Settings store tells us about every value it writes: the GRAPHICS row's switch, a paste
export function noteFrameRateSetting(name: string, value: string): void {
  if (name.toUpperCase() !== "SHOW_FPS") return;
  fpsMemo = value !== "0" && value !== "";
  write(FPS_KEY, fpsMemo ? "1" : null);
}

// the counter as the player wants it: on load (useClient), and after a game on a touch device
// (compact.ts, where the menu cell takes its corner). The attract scene masks SHOW_FPS (API.md
// "The attract scene"): a write while it runs would be lost when it stops, so it is wrapped
export function applyFrameRate(aa: Aa, on = frameRateShown()): void {
  const want = on ? "1" : "0";
  const item = aa.getConfig("SHOW_FPS");
  if (!item || !item.writable) return;
  let scene = 0;
  try {
    const st = aa.getState();
    scene = st.state === "scene" ? st.sceneState || 1 : 0;
  } catch {
    scene = 0;
  }
  if (!scene && item.value === want) return;
  if (scene) aa.sceneStop();
  aa.setConfig("SHOW_FPS", want);
  if (scene) aa.scene(scene);
}
