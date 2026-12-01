// The clip settings: page settings of this device in localStorage, as the
// recording's (localGames.ts): the clip key (rc.clipKey, clipKey.ts), the seconds before the key a clip keeps in a game
// (rc.clipBefore) and the video's resolution and size limit (rc.clipRes, rc.clipLimit; the BEST or SMALL of rc.clipVideo
// before them reads as 1440p under 100 MB or 720p under 10 MB), and "Use my own camera" (rc.replayOwnCam: replays
// that follow a cycle show it with this player's camera settings, and a FOLLOW clip they make keeps a copy). Each is
// absent while it has its default.
import { useSyncExternalStore } from "react";
import { CLIP_KEY_DEFAULT, comboText, parseCombo } from "./clipKey";
import { VIDEO_DEFAULT, isVideoLimit, isVideoRes, legacyVideo, type VideoChoice } from "./clipsModel";

export const CLIP_KEY_KEY = "rc.clipKey";
export const BEFORE_KEY = "rc.clipBefore";
export const RES_KEY = "rc.clipRes";
export const LIMIT_KEY = "rc.clipLimit";
const OLD_SIZE_KEY = "rc.clipVideo";
export const OWN_CAM_KEY = "rc.replayOwnCam";

export const BEFORE_DEFAULT = 20;
export const BEFORE_MIN = 5;
export const BEFORE_MAX = 60;

const memo = new Map<string, string | null>(); // when storage is blocked: for this page load
const listeners = new Set<() => void>();
let version = 0;

function readKey(key: string): string | null {
  try {
    return window.localStorage.getItem(key);
  } catch {
    return memo.get(key) ?? null;
  }
}

function writeKey(key: string, value: string | null) {
  memo.set(key, value);
  try {
    if (value === null) window.localStorage.removeItem(key);
    else window.localStorage.setItem(key, value);
  } catch {
    // blocked storage: memo holds it
  }
  version++;
  for (const fn of listeners) fn();
}

export function clipKey(): string {
  const c = parseCombo(readKey(CLIP_KEY_KEY));
  return c ? comboText(c) : CLIP_KEY_DEFAULT;
}

export function setClipKey(key: string | null) {
  const c = parseCombo(key);
  writeKey(CLIP_KEY_KEY, c && comboText(c) !== CLIP_KEY_DEFAULT ? comboText(c) : null);
}

export function clipBefore(): number {
  const n = Number(readKey(BEFORE_KEY));
  return Number.isInteger(n) && n >= BEFORE_MIN && n <= BEFORE_MAX ? n : BEFORE_DEFAULT;
}

export function setClipBefore(n: number) {
  const v = Math.round(Math.max(BEFORE_MIN, Math.min(BEFORE_MAX, n)));
  writeKey(BEFORE_KEY, v === BEFORE_DEFAULT ? null : String(v));
}

export function clipVideo(): VideoChoice {
  const old = legacyVideo(readKey(OLD_SIZE_KEY)) ?? VIDEO_DEFAULT;
  const res = readKey(RES_KEY);
  const limit = readKey(LIMIT_KEY);
  return { res: isVideoRes(res) ? res : old.res, limit: isVideoLimit(limit) ? limit : old.limit };
}

export function setClipVideo(c: VideoChoice) {
  writeKey(OLD_SIZE_KEY, null);
  writeKey(RES_KEY, c.res === VIDEO_DEFAULT.res ? null : c.res);
  writeKey(LIMIT_KEY, c.limit === VIDEO_DEFAULT.limit ? null : c.limit);
}

export function ownCamera(): boolean {
  return readKey(OWN_CAM_KEY) === "1";
}

export function setOwnCamera(on: boolean) {
  writeKey(OWN_CAM_KEY, on ? "1" : null);
}

export interface ClipPrefs {
  key: string;
  before: number;
  video: VideoChoice;
  ownCam: boolean;
}

// fn on each change of a setting on this page
export function onClipPrefs(fn: () => void): () => void {
  listeners.add(fn);
  return () => listeners.delete(fn);
}

// the settings, read again when one changes (this page; another tab's change on its next read)
export function useClipPrefs(): ClipPrefs {
  useSyncExternalStore(
    (fn) => {
      listeners.add(fn);
      const storage = (e: StorageEvent) => {
        if (e.key === CLIP_KEY_KEY || e.key === BEFORE_KEY || e.key === RES_KEY || e.key === LIMIT_KEY || e.key === OLD_SIZE_KEY || e.key === OWN_CAM_KEY) {
          version++;
          fn();
        }
      };
      window.addEventListener("storage", storage);
      return () => {
        listeners.delete(fn);
        window.removeEventListener("storage", storage);
      };
    },
    () => version
  );
  return { key: clipKey(), before: clipBefore(), video: clipVideo(), ownCam: ownCamera() };
}
