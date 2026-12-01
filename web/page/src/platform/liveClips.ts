// The clip key in a game: a press marks a draft clip of the last seconds (Settings, SECONDS KEPT)
// in the round that plays, kept on this device in localStorage (rc.clipDrafts; the rules in clipsModel.ts). Replays,
// Clips lists the drafts; one opens in the viewer on its round with the CLIP panel on its window (RecentGames.tsx).
// - The key is the page's before the game's: a capture listener on the window, added when this module loads (before
//   the client adds its own), takes the clip key while the game has the keys (not in the page's own panels or a text
//   field) and the game never sees it (the instant chat the game binds to F8 does not go out).
// - App.tsx says what a press does (setLiveClipHandler): only while a game plays, and only where the game is recorded.
//   The browser may never see a key another program takes for the whole system (Alt+F10 with NVIDIA ShadowPlay).
// - On the desktop client the game window has the keys in a game: the game takes the key for the page while a handler
//   is set (aa/host/interface.ts hostClipKey) and says each press; the rest of the time the key is the game's. With the
//   key goes what the game keeps of the game (heldModel.ts ClipGame): with the page closed in a game, a press is a mark
//   the game makes, and the page makes its draft when it is back (heldGame.ts). It goes again when it changes.
import { useSyncExternalStore } from "react";
import { isCombo } from "./clipKey";
import { clipKey, onClipPrefs } from "./clipPrefs";
import { hostClipKey, isDesktop, onHostClip } from "../aa/host/interface";
import { DRAFT_MAX, readDrafts, type ClipDraft } from "./clipsModel";
import type { ClipGame } from "./heldModel";

export type { ClipDraft } from "./clipsModel";

const KEY = "rc.clipDrafts";
const listeners = new Set<() => void>();
let version = 0;
let memo: ClipDraft[] | null = null; // when storage is blocked: for this page load

function load(): ClipDraft[] {
  try {
    const text = window.localStorage.getItem(KEY);
    return readDrafts(text ? JSON.parse(text) : [], Date.now());
  } catch {
    return memo ?? [];
  }
}

function store(list: ClipDraft[]) {
  memo = list;
  try {
    if (list.length) window.localStorage.setItem(KEY, JSON.stringify(list));
    else window.localStorage.removeItem(KEY);
  } catch {
    // blocked storage: memo holds them
  }
  version++;
  for (const fn of listeners) fn();
}

export function drafts(): ClipDraft[] {
  return load();
}

export function addDraft(d: ClipDraft) {
  store([d, ...load().filter((x) => x.id !== d.id)].slice(0, DRAFT_MAX));
}

export function removeDraft(id: string) {
  store(load().filter((x) => x.id !== id));
}

let cache: { version: number; list: ClipDraft[] } | null = null;

// the drafts, read again when they change (this page; another tab's on its next read)
export function useDrafts(): ClipDraft[] {
  useSyncExternalStore(
    (fn) => {
      listeners.add(fn);
      const storage = (e: StorageEvent) => {
        if (e.key === KEY) {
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
  if (!cache || cache.version !== version) cache = { version, list: load() };
  return cache.list;
}

// ---- the key in a game ----------------------------------------------------------------------------

type Handler = () => boolean; // true: the press was taken
let handler: Handler | null = null;
let gameOf: (() => ClipGame) | null = null;
let keyGiven: string | null = null;
let gameTimer = 0;

// the desktop game takes the key while there is a handler, and only then
function giveKey() {
  const key = handler ? clipKey() : "";
  const game = handler && key && gameOf ? gameOf() : null;
  const given = JSON.stringify([key, game]);
  if (given === keyGiven) return;
  keyGiven = given;
  hostClipKey(key, game);
}

// game: what the game keeps of the game for a press with the page closed; read again each second while there is a
// handler (the recording or the room's may change), and sent when it changed
export function setLiveClipHandler(fn: Handler | null, game?: () => ClipGame) {
  handler = fn;
  gameOf = fn ? (game ?? null) : null;
  if (!isDesktop()) return;
  giveKey();
  window.clearInterval(gameTimer);
  gameTimer = handler && gameOf ? window.setInterval(giveKey, 1000) : 0;
}

if (isDesktop()) {
  onHostClip(() => void handler?.());
  onClipPrefs(giveKey);
}

function pageHasKeys(target: EventTarget | null): boolean {
  if (!(target instanceof Element)) return false;
  if (target.closest('[data-aa-keys="page"]')) return true;
  const tag = target.tagName;
  return tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || (target as HTMLElement).isContentEditable;
}

if (typeof window !== "undefined")
  window.addEventListener(
    "keydown",
    (e) => {
      if (!handler || pageHasKeys(e.target) || !isCombo(e, clipKey())) return;
      // a held key repeats: one press, one clip
      if (e.repeat || handler()) {
        e.preventDefault();
        e.stopImmediatePropagation();
      }
    },
    true
  );
