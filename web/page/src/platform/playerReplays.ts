// Player replays: the player's games that our rooms recorded, read from the platform
// (README "Player replays"), for Recent games (components/RecentGames.tsx), and the share links.
// - Only the players of a round see it, signed in with the guest or account that played. Signed
//   out, or a platform that has replays off (every endpoint answers 404 replays_off), there are none:
//   the list then shows the device's games alone, and says nothing about it.
// - A share link plays the game for anyone with it, with the players' names but without the chat; it
//   stops working when its last round is deleted (7 days) or when its maker deletes it. The page
//   builds the link itself, under its own root (pageRoot: also in the /2/ slot): <root>replay/<token>.
// - The list and the links are read when Recent games opens, and the links again after a change.
import { useCallback, useEffect, useRef, useState, useSyncExternalStore } from "react";
import * as api from "./client";
import { PlatformError } from "./client";
import { platformState, subscribePlatform } from "./session";
import { readPack, type ReplayPack } from "./replayPack";
import { pageRoot } from "../links";
import { pageLinkBase } from "./desktopLinks";
import type { MinePickup, ReplayShare, ServerSession, ServerSessionDetail } from "./recentModel";
import { readMatch } from "./pickupModel";

export type PackTarget = { session: number } | { round: number } | { token: string };

// what Recent games reads and does with the room's copies (the platform)
export interface ServerGames {
  status: "off" | "loading" | "ready" | "failed"; // off: signed out, or replays off on the platform
  sessions: ServerSession[];
  pickup?: MinePickup[]; // the player's pickup matches (watched from the pickup pack)
  shares: ReplayShare[] | null; // null: not read
  detail(id: number): Promise<ServerSessionDetail>;
  load(target: PackTarget): Promise<ReplayPack>;
  share(what: { sessionId: number } | { roundId: number }): Promise<string>; // the new link's token
  unshare(token: string): Promise<void>;
}

// a share link's address on this page
export function shareLink(token: string): string {
  return pageLinkBase(location.origin, pageRoot()) + "replay/" + token;
}

// the token of a share link's path (/replay/<token>, also under /2/), else null
export function sharedTokenOf(path: string): string | null {
  const m = /\/replay\/([\w-]{32})\/?$/.exec(path);
  return m ? m[1] : null;
}

// is it the platform's "no such thing" (a deleted link, replays off, a round gone)
export function isGone(e: unknown): boolean {
  return e instanceof PlatformError && (e.status === 404 || e.status === 410);
}

function apiUrl(): string | null {
  const p = platformState();
  return p.mode === "platform" ? p.apiUrl : null;
}

function signedIn(): boolean {
  const p = platformState();
  return p.mode === "platform" && !!p.user;
}

// ---- the store --------------------------------------------------------------------------------

interface State {
  status: ServerGames["status"];
  sessions: ServerSession[];
  pickup: MinePickup[];
  shares: ReplayShare[] | null;
  user: string | null; // whose list it is
}

let state: State = { status: "off", sessions: [], pickup: [], shares: null, user: null };
const listeners = new Set<() => void>();
function set(next: Partial<State>) {
  state = { ...state, ...next };
  for (const fn of listeners) fn();
}

function userId(): string | null {
  const p = platformState();
  return p.mode === "platform" && p.user ? p.user.id : null;
}

// do our rooms record this player's games (the platform has replays on, the player is signed in): for the clip key
export function roomsRecord(): boolean {
  return state.status === "ready" && state.user === userId();
}

let reading: Promise<void> | null = null;

// the list and the links, read again
export function refreshServerGames(): Promise<void> {
  const url = apiUrl();
  const who = userId();
  if (!url || !who || !signedIn()) {
    set({ status: "off", sessions: [], pickup: [], shares: null, user: who });
    return Promise.resolve();
  }
  if (reading) return reading;
  if (state.user !== who) set({ status: "loading", sessions: [], pickup: [], shares: null, user: who });
  else if (state.status !== "ready") set({ status: "loading" });
  reading = (async () => {
    try {
      const [games, shares] = await Promise.all([api.getRecentGames(url), api.getReplayShares(url).catch((e) => (isGone(e) ? { shares: [] } : null))]);
      if (userId() !== who) return;
      set({ status: "ready", sessions: games.sessions ?? [], pickup: readMine(games.pickup), shares: shares ? shares.shares ?? [] : null });
    } catch (e) {
      if (userId() !== who) return;
      // replays off, or not signed in after all: no games from the rooms, and no word about it
      const off = e instanceof PlatformError && (e.status === 404 || e.status === 401 || e.status === 403);
      set({ status: off ? "off" : "failed", sessions: off ? [] : state.sessions, pickup: off ? [] : state.pickup });
    } finally {
      reading = null;
    }
  })();
  return reading;
}

// the answer's pickup matches: {match, team, won}
function readMine(list: unknown[] | null | undefined): MinePickup[] {
  const out: MinePickup[] = [];
  for (const x of Array.isArray(list) ? list : []) {
    const o = x && typeof x === "object" ? (x as Record<string, unknown>) : {};
    const m = readMatch(o.match);
    if (m) out.push({ m, team: typeof o.team === "string" ? o.team : null, won: o.won === true });
  }
  return out;
}

async function refreshShares() {
  const url = apiUrl();
  if (!url) return;
  try {
    const answer = await api.getReplayShares(url);
    set({ shares: answer.shares ?? [] });
  } catch {
    // the list stays as it was
  }
}

const live: Omit<ServerGames, "status" | "sessions" | "shares"> = {
  detail: (id) => {
    const url = apiUrl();
    return url ? api.getRecentGame(url, id) : Promise.reject(new PlatformError("no platform", 0));
  },
  load: async (target) => {
    const url = apiUrl();
    if (!url) throw new PlatformError("no platform", 404);
    const bytes = "token" in target ? await api.getSharedReplay(url, target.token) : "session" in target ? await api.getRecentGamePack(url, target.session) : await api.getRoundPack(url, target.round);
    return readPack(bytes);
  },
  share: async (what) => {
    const url = apiUrl();
    if (!url) throw new PlatformError("no platform", 0);
    const made = await api.shareReplay(url, what);
    await refreshShares();
    return made.token;
  },
  unshare: async (token) => {
    const url = apiUrl();
    if (!url) throw new PlatformError("no platform", 0);
    try {
      await api.deleteReplayShare(url, token);
    } catch (e) {
      if (!isGone(e)) throw e; // gone already: the same end
    }
    set({ shares: (state.shares ?? []).filter((s) => s.token !== token) });
  }
};

// a round's view file of a loaded pack: only for a round whose info names views this viewer may load
// (rounds[].views); with token, through the share link. null: none, or the platform said no
// `device`: the view file this device keeps of the round (its file's bytes), when the platform gives none (a saved copy whose
// view the platform did not keep)
export function roundViews(pack: Promise<ReplayPack>, token?: string, device?: (bytes: ArrayBuffer) => Promise<ArrayBuffer | null>) {
  return async (fileUrl: string): Promise<ArrayBuffer | null> => {
    const url = apiUrl();
    const p = await pack.catch(() => null);
    const file = fileUrl.slice(fileUrl.lastIndexOf("/") + 1);
    const r = p?.played?.find((x) => x.file === file);
    if (!r) return null;
    let got: ArrayBuffer | null = null;
    if (url && r.id && r.views?.length)
      try {
        got = await (token ? api.getSharedRoundViews(url, token, r.id) : api.getRoundViews(url, r.id));
      } catch {
        got = null;
      }
    const bytes = p?.rounds.get(file);
    return got ?? (device && bytes ? device(bytes).catch(() => null) : null);
  };
}

// a share link's pack, with no list and no sign-in (the share view)
export function loadShared(token: string): Promise<ReplayPack> {
  return live.load({ token });
}

// The room's copies while `open` (Recent games is up): read when it opens and when the player changes
export function useServerGames(open: boolean): ServerGames {
  const snap = useSyncExternalStore(
    (fn) => {
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    () => state
  );
  const platform = useSyncExternalStore(subscribePlatform, platformState);
  const who = platform.mode === "platform" && platform.user ? platform.user.id : null;
  useEffect(() => {
    if (open) void refreshServerGames();
  }, [open, who]);
  return { status: snap.user === who ? snap.status : who ? "loading" : "off", sessions: snap.user === who ? snap.sessions : [], pickup: snap.user === who ? snap.pickup : [], shares: snap.user === who ? snap.shares : null, ...live };
}

export type SessionDetails = Map<number, ServerSessionDetail | "failed">;

// the rounds of the sessions asked for, each read once while the page is up (again when the session has grown, or when
// it did not load and is asked for anew)
export function useSessionDetails(games: ServerGames, want: ServerSession[]): SessionDetails {
  const [got, setGot] = useState<SessionDetails>(() => new Map());
  const asked = useRef(new Map<number, number>()); // the rounds it had when asked
  const read = useCallback((n: number) => games.detail(n), [games.detail]); // eslint-disable-line react-hooks/exhaustive-deps
  const key = want.map((s) => s.id + ":" + s.rounds).join();
  useEffect(() => {
    const ids = new Set(want.map((s) => s.id));
    setGot((x) => ([...x].some(([id, v]) => v === "failed" && !ids.has(id)) ? new Map([...x].filter(([id, v]) => v !== "failed" || ids.has(id))) : x));
    for (const s of want) {
      if (asked.current.get(s.id) === s.rounds) continue;
      asked.current.set(s.id, s.rounds);
      // an answer to an older ask (the session grew meanwhile) changes nothing: the newer one comes
      const current = () => asked.current.get(s.id) === s.rounds;
      read(s.id).then(
        (v) => current() && setGot((x) => new Map(x).set(s.id, v)),
        () => {
          if (!current()) return;
          asked.current.delete(s.id);
          setGot((x) => new Map(x).set(s.id, "failed"));
        }
      );
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [key, read]);
  return got;
}
