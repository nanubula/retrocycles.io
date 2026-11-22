// The desktop client with no network connection (src/tron/gDesktopNet.h): the page shows what works on this computer (Training, the
// settings, the Console) and the rest as not available, with one line. The game watches the connection and says when it changes
// (the host's _net); the page then leaves the offline state by itself, and a platform that gave no answer at the start is asked
// again. In the browser none of this runs: it is never offline here.
import { useSyncExternalStore } from "react";
import { hostNetCheck, isDesktop, onHostNet, type HostNetStatus } from "./aa/host/interface";
import type { Mode } from "./modes";

// the modes that need no server: Training only (the local game)
export function worksOffline(mode: Mode): boolean {
  return mode === "local";
}

// the next try for a platform that gave no answer while the game says it is online (a LAN with no internet, a captive portal,
// the platform down): quickly at first, then once a minute
export function platformRetryMs(tries: number): number {
  return tries < 3 ? 10_000 : 60_000;
}

// offline: the host said so. Unknown (before the first word, the browser): online
export function isOffline(status: HostNetStatus | null): boolean {
  return !!status && status.online === false;
}

let status: HostNetStatus | null = null;
const listeners = new Set<() => void>();
let watching = false;
const backOnline = new Set<() => void>();

// called each time the connection comes back (platform/usePlatformRetry.ts asks the platform again)
export function onBackOnline(fn: () => void): () => void {
  watch();
  backOnline.add(fn);
  return () => backOnline.delete(fn);
}

function watch(): void {
  if (watching || !isDesktop()) return;
  watching = true;
  onHostNet((next) => {
    const was = isOffline(status);
    status = next;
    if (was && !isOffline(next)) for (const fn of backOnline) fn();
    for (const fn of listeners) fn();
    netAnswer(!isOffline(next));
  });
}

// the store's subscription (useOffline, and the tests)
export function subscribeOffline(fn: () => void): () => void {
  watch();
  listeners.add(fn);
  return () => listeners.delete(fn);
}

export function offlineNow(): boolean {
  return isOffline(status);
}

// for rendering: true while the desktop client has no network connection
export function useOffline(): boolean {
  return useSyncExternalStore(subscribeOffline, offlineNow, () => false);
}

// ---- the player's own check: a click or Enter on a row that needs the network ----
// The row says "Checking..." while the game looks (src/tron/gDesktopNet.h answers each asked check with _net, also when nothing
// changed). Online: the page leaves the offline state by itself. Still offline, or no answer within CHECK_LIMIT_MS: the row says
// "Still no internet connection." for STILL_MS, then it is dimmed as before. A check that runs takes no second one: more clicks do
// nothing until it ends.

export type CheckPhase = "idle" | "checking" | "still";
export interface ConnectionCheck {
  phase: CheckPhase;
  // the row the player chose (its words change; the other rows keep theirs)
  mode: Mode | null;
}

// "Checking..." stays at least this long, so that it can be read; the game answers in about a millisecond
export const CHECK_MIN_MS = 600;
// the time limit: the game did not answer (a network game runs, an older game): "Checking..." ends all the same
export const CHECK_LIMIT_MS = 4000;
// how long "Still no internet connection." stays
export const STILL_MS = 4000;

const IDLE: ConnectionCheck = { phase: "idle", mode: null };
let check: ConnectionCheck = IDLE;
let checkStarted = 0;
let checkTimer: ReturnType<typeof setTimeout> | null = null;
const checkListeners = new Set<() => void>();

function setCheck(next: ConnectionCheck, after: (() => void) | null, ms: number): void {
  if (checkTimer !== null) clearTimeout(checkTimer);
  checkTimer = after ? setTimeout(after, ms) : null;
  check = next;
  for (const fn of checkListeners) fn();
}

function stillOffline(): void {
  setCheck({ phase: "still", mode: check.mode }, () => setCheck(IDLE, null, 0), STILL_MS);
}

// the game's _net while a check runs: the answer
function netAnswer(online: boolean): void {
  if (online) {
    // back online: the rows are as always again, nothing more to say
    if (check.phase !== "idle") setCheck(IDLE, null, 0);
    return;
  }
  if (check.phase !== "checking") return;
  const left = CHECK_MIN_MS - (Date.now() - checkStarted);
  if (left > 0) setCheck(check, stillOffline, left);
  else stillOffline();
}

// the player chose something that needs the network: the game looks again at once (it may be back). True: a check started.
export function checkConnection(mode: Mode | null = null): boolean {
  if (!isDesktop()) return false;
  watch();
  if (check.phase === "checking") return false;
  checkStarted = Date.now();
  setCheck({ phase: "checking", mode }, stillOffline, CHECK_LIMIT_MS);
  hostNetCheck();
  return true;
}

export function subscribeCheck(fn: () => void): () => void {
  checkListeners.add(fn);
  return () => checkListeners.delete(fn);
}

export function checkNow(): ConnectionCheck {
  return check;
}

// for rendering: the player's check and its result
export function useConnectionCheck(): ConnectionCheck {
  return useSyncExternalStore(subscribeCheck, checkNow, checkNow);
}

// the words of an unavailable row (i18n keys): its own check's state, else the hint while it has the focus (hover, keys),
// else none
export function unavailableHint(c: ConnectionCheck, mode: Mode, focused: boolean): "home.offline.checking" | "home.offline.still" | "home.offline.check" | null {
  if (c.mode === mode && c.phase === "checking") return "home.offline.checking";
  if (c.mode === mode && c.phase === "still") return "home.offline.still";
  return focused ? "home.offline.check" : null;
}
