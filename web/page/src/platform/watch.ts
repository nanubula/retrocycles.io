// WATCH on a tournament match: a spectator's connect with no account and no login, to the match's room or to one
// of its relays (the platform chooses). Pure, no imports but the analytics' words (tests/watch.test.ts): quickplay.ts asks
// the platform, App.tsx connects.
import type { PlainKey } from "../i18n";

// a relay that failed is asked around this many times by itself (the platform names another relay, else the room); a watch
// that went well for a while starts the count again
export const RELAY_TRIES = 3;
export const RELAY_WELL_MS = 60000;

// why the platform gave no place to watch: wait and ask again (full, unavailable), or no use (no_room, not_found)
export type WatchRefusal = "full" | "unavailable" | "no_room" | "not_found";

export function watchRefusal(status: number, code: string | null): WatchRefusal | null {
  if (code === "watch_full" || code === "relay_full" || code === "room_full" || code === "full") return "full";
  if (code === "no_room" || status === 409) return "no_room";
  if (code === "not_found" || status === 404) return "not_found";
  if (status === 0 || status === 429 || status >= 500) return "unavailable";
  return null;
}

// the client's word for a room with no place left ("login denied (The server is full.)")
export function isFullReason(reason: string): boolean {
  return /too many players|\bfull\b/i.test(reason);
}

// the client itself ended the session (its own quit, an engine exception), not the server and not the network
export function isClientExit(reason: string): boolean {
  return /^(quit\b|exception\b|unknown exception|handshake not started)/i.test(reason);
}

// the server put this viewer out ("connection aborted (You have been kicked ...)"): no way around it by itself
export function isPutOut(reason: string): boolean {
  return /kicked|banned|spamming|stay away|only come back/i.test(reason);
}

// the plain words for a join of a tournament match that ended by itself; `shown`: the game was on screen
export function joinFailText(reason: string, watching: boolean, shown: boolean): PlainKey {
  if (watching) return isFullReason(reason) ? "tour.watch.full" : shown ? "tour.watch.lost" : "tour.watch.failed";
  return shown ? "tour.ym.err.lost" : "tour.ym.err.notIn";
}

// what AUTO_LOGIN_1 (the game's own login to servers, the classic menus) was before a watch turned it off: kept outside the
// page too, so that a tab closed while it watched does not lose it
const AUTO_LOGIN_KEY = "rc.watch.autoLogin";

export function keepAutoLogin(value: string | null): void {
  try {
    if (value === null) localStorage.removeItem(AUTO_LOGIN_KEY);
    else localStorage.setItem(AUTO_LOGIN_KEY, value);
  } catch {
    // blocked storage: this page load still puts it back
  }
}

export function keptAutoLogin(): string | null {
  try {
    return localStorage.getItem(AUTO_LOGIN_KEY);
  } catch {
    return null;
  }
}
