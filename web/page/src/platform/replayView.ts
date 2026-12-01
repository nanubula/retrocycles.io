// "Show my view in replays": an account setting on the platform, default off. On, other viewers of the
// player's rounds and clips may load the player's own view (their camera, glances and camera changes); the player
// always sees their own, staff always see it for fair play. Settings, REPLAYS, reads it from GET /v1/me/account once
// the sheet is open and the player is signed in, and sets it with PUT /v1/me/replay-view.
import { useEffect, useSyncExternalStore } from "react";
import * as api from "./client";
import { platformState, subscribePlatform } from "./session";

type Known = { user: string; on: boolean } | null;

let known: Known = null;
let asking: string | null = null;
const listeners = new Set<() => void>();

function set(next: Known) {
  known = next;
  for (const l of listeners) l();
}

// a full account only: the setting belongs to an account, and a guest session is not one (the row is not shown to guests)
function signedIn(): { apiUrl: string; user: string } | null {
  const p = platformState();
  return p.mode === "platform" && p.user && !p.user.isGuest ? { apiUrl: p.apiUrl, user: p.user.id } : null;
}

function subscribe(fn: () => void) {
  listeners.add(fn);
  const off = subscribePlatform(fn);
  return () => {
    listeners.delete(fn);
    off();
  };
}

// the setting of the player signed in now: null while it is not known (signed out, not read yet, an older platform)
function now(): boolean | null {
  const s = signedIn();
  return s && known?.user === s.user ? known.on : null;
}

export function useReplayViewSetting(open: boolean): boolean | null {
  useEffect(() => {
    const s = signedIn();
    if (!open || !s || known?.user === s.user || asking === s.user) return;
    asking = s.user;
    api.getAccount(s.apiUrl).then(
      (a) => {
        asking = null;
        if (typeof a.showViewInReplays === "boolean") set({ user: s.user, on: a.showViewInReplays });
      },
      (e: unknown) => {
        asking = null;
        console.info("replay view setting: " + String(e instanceof Error ? e.message : e));
      }
    );
  }, [open]);
  return useSyncExternalStore(subscribe, now, now);
}

export async function setReplayViewSetting(on: boolean): Promise<void> {
  const s = signedIn();
  if (!s) return;
  await api.setReplayView(s.apiUrl, on);
  set({ user: s.user, on });
}
