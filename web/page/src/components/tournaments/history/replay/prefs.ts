// The replay viewer's settings (the Settings panel), kept in this browser for the next replay; without
// storage, for the visit only.
// - Layers: what lies over the play (the score bar, the feed, the team lists, the chat, the timeline's
//   marks, the team names in the stands, the game's own HUD).
// - Names: the archive's merged players ("merged", the default) or the names as the recording has them.
// - The camera the viewer opens on, the size of the layers (the HUD scale, for a stream or a big screen) and of
//   the name labels over the cycles, or the game's own labels instead (white, fading as FADEOUT_NAME_DELAY says).
export type Layer = "bug" | "feed" | "lists" | "chat" | "marks" | "tags" | "arena" | "hud";
export type NameMode = "merged" | "recording";
export type Cam = "auto" | "follow" | "orbit" | "free" | "wide" | "split";
export const SCALES = [0.85, 1, 1.2, 1.4] as const;
// the name labels over the cycles: their capitals' height in pixels of a 1080-line picture
export const NAME_SIZES = [16, 22, 30] as const;

export interface Prefs {
  layers: Record<Layer, boolean>;
  names: NameMode;
  cam: Cam;
  scale: number;
  namePx: number;
  gameNames: boolean; // the game's own name labels, not the viewer's
}

const KEY = "rc.replayView";
const LAYERS: Record<Layer, boolean> = { bug: true, feed: true, lists: true, chat: true, marks: true, tags: true, arena: true, hud: false };
const CAMS: Cam[] = ["auto", "follow", "orbit", "free", "wide", "split"];

function defaults(): Prefs {
  return { layers: { ...LAYERS }, names: "merged", cam: "auto", scale: 1, namePx: 22, gameNames: false };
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
    if (typeof o.scale === "number" && (SCALES as readonly number[]).includes(o.scale)) out.scale = o.scale;
    if (typeof o.namePx === "number" && (NAME_SIZES as readonly number[]).includes(o.namePx)) out.namePx = o.namePx;
    if (typeof o.gameNames === "boolean") out.gameNames = o.gameNames;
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
}
