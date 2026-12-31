// The replay viewer's settings (the Settings panel), kept in this browser for the next replay; without
// storage, for the visit only. The HUD layer is also a row of the Settings sheet (REPLAYS), which saves here too.
// - Layers: what lies over the play (the score bar, the feed, the team lists, the chat, the timeline's
//   marks, the team names in the stands, the game's own HUD).
// - Names: the archive's merged players ("merged", the default) or the names as the recording has them.
// - The camera the viewer opens on (camSet: chosen in the Settings; not chosen, a game that is not sumo or fortress opens
//   on FOLLOW, openingCam), the size of the layers (the HUD scale, for a stream or a big screen) and of
//   the name labels over the cycles, or the game's own labels instead (white, fading as FADEOUT_NAME_DELAY says).
import { useSyncExternalStore } from "react";

export type Layer = "bug" | "feed" | "lists" | "chat" | "marks" | "tags" | "arena" | "hud";
export type NameMode = "merged" | "recording";
// view: a player's own view; chosen for this replay only, never the camera a replay opens on
export type Cam = "auto" | "follow" | "orbit" | "free" | "wide" | "split" | "view";
export const SCALES = [0.85, 1, 1.2, 1.4] as const;
// the name labels over the cycles: their capitals' height in pixels of a 1080-line picture
export const NAME_SIZES = [16, 22, 30] as const;

export interface Prefs {
  layers: Record<Layer, boolean>;
  names: NameMode;
  cam: Cam;
  camSet: boolean; // the viewer chose the camera at the start
  scale: number;
  namePx: number;
  gameNames: boolean; // the game's own name labels, not the viewer's
  hideFollowed: boolean; // no name over the cycle the camera rides
}

const KEY = "rc.replayView";
const LAYERS: Record<Layer, boolean> = { bug: true, feed: true, lists: true, chat: true, marks: true, tags: true, arena: true, hud: false };
const CAMS: Cam[] = ["auto", "follow", "orbit", "free", "wide", "split"];

function defaults(): Prefs {
  return { layers: { ...LAYERS }, names: "merged", cam: "auto", camSet: false, scale: 1, namePx: 22, gameNames: false, hideFollowed: false };
}

export function loadPrefs(): Prefs {
  const out = defaults();
  try {
    const raw = window.localStorage.getItem(KEY);
    if (!raw) return out;
    const o = JSON.parse(raw) as Record<string, unknown>;
    // the first form kept the layers flat ("floor" the arena's names)
    const layers = (o.layers && typeof o.layers === "object" ? o.layers : o) as Record<string, unknown>;
    for (const k of Object.keys(LAYERS) as Layer[]) {
      const v = layers[k] ?? (k === "arena" ? layers.floor : undefined);
      if (typeof v === "boolean") out.layers[k] = v;
    }
    if (o.names === "merged" || o.names === "recording") out.names = o.names;
    if (typeof o.cam === "string" && (CAMS as string[]).includes(o.cam)) out.cam = o.cam as Cam;
    // before camSet, the value was kept with any other change: a camera that is not the default was chosen
    out.camSet = typeof o.camSet === "boolean" ? o.camSet : out.cam !== "auto";
    if (typeof o.scale === "number" && (SCALES as readonly number[]).includes(o.scale)) out.scale = o.scale;
    if (typeof o.namePx === "number" && (NAME_SIZES as readonly number[]).includes(o.namePx)) out.namePx = o.namePx;
    if (typeof o.gameNames === "boolean") out.gameNames = o.gameNames;
    if (typeof o.hideFollowed === "boolean") out.hideFollowed = o.hideFollowed;
  } catch {
    // bad storage: the defaults
  }
  return out;
}

export function savePrefs(p: Prefs) {
  try {
    window.localStorage.setItem(KEY, JSON.stringify(p));
  } catch {
    // no storage: the choice lasts the visit
  }
  for (const fn of listeners) fn();
}

// fn on each save on this page (the Settings sheet's row and the open viewer stay the same)
const listeners = new Set<() => void>();
export function onPrefs(fn: () => void): () => void {
  listeners.add(fn);
  return () => void listeners.delete(fn);
}

// the game's HUD over a replay (the HUD layer; Settings, REPLAYS: "show the HUD"): the followed cycle's rubber, brakes
// and speed. Off by default: the viewer's own layers say who rides and what happens
export function replayHud(): boolean {
  return loadPrefs().layers.hud;
}

// replayHud, read again when it changes (this page; another tab's change on its next read)
export function useReplayHud(): boolean {
  return useSyncExternalStore(onPrefs, replayHud);
}

export function setReplayHud(on: boolean) {
  const p = loadPrefs();
  if (p.layers.hud !== on) savePrefs({ ...p, layers: { ...p.layers, hud: on } });
}

// the camera a replay opens on: the viewer's choice; without one, AUTO for a tournament's match and for sumo and
// fortress, FOLLOW for every other game (the auto camera is for team play on zones)
export function openingCam(p: Pick<Prefs, "cam" | "camSet">, tournament: boolean, kind: "sumo" | "fortress" | "other"): Cam {
  if (p.camSet || tournament || kind !== "other") return p.cam;
  return "follow";
}
