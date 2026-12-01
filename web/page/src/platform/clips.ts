// Clips: the player's clips, their links and the tronstats clips, read from the
// platform (clipsModel.ts holds the rules and reads the answers), for the Replays page's CLIPS section,
// the viewer's CLIP panel (components/tournaments/history/Replay.tsx) and a clip's link (/clip/<token>).
// - While the platform has clips off, every endpoint answers 404: the page then shows no clip word at
//   all (status "off"). Signed out with clips on: 401, status "signedOut" (CLIP asks the player to sign in).
// - The list is read when Replays opens and again after a change; the tronstats clips with it (the
//   platform keeps them 10 minutes a player). Nothing about linking shows to a player who is not linked.
// - The page builds a clip's link itself, under its own root (also in the /2/ slot): <root>clip/<token>.
import { useCallback, useEffect, useRef, useState } from "react";
import * as api from "./client";
import { PlatformError } from "./client";
import { platformSession, platformState } from "./session";
import { readPack, type ReplayPack } from "./replayPack";
import { pageRoot } from "../links";
import { pageLinkBase } from "./desktopLinks";
import { clipUrlOf } from "./desktopLinksModel";
import { clipSaved } from "./shareEvents";
import { clipBody, readClip, readClipInfo, readClips, readTronstats, type ClipCamera, type ClipInfo, type ClipOrigin, type ClipWindow, type MyClip, type TronstatsClips } from "./clipsModel";

export interface SavedClip {
  id: string;
  token: string;
}

// what the page reads and does with clips (the platform)
export interface ClipsApi {
  live: boolean;
  mine(): Promise<MyClip[]>;
  tronstats(): Promise<TronstatsClips>;
  save(origin: ClipOrigin, w: ClipWindow, camera: ClipCamera, title: string): Promise<SavedClip>;
  rename(id: string, title: string): Promise<void>;
  remove(id: string): Promise<void>;
  info(token: string): Promise<ClipInfo>;
  pack(token: string, version: string | null): Promise<ReplayPack>;
  round(token: string): Promise<ReplayPack>; // the clip's whole round
  // the clip's player's own view, where info().views names it; null: none for this viewer. Absent: no views
  views?(token: string): Promise<ArrayBuffer | null>;
  keep(what: { sessionId: number } | { roundId: number }): Promise<void>;
  unkeep(roundId: number): Promise<void>;
  record(what: { session: number } | { round: number }): Promise<ArrayBuffer>; // a session's or a round's .rcgp
}

// a clip's link on this page (the site's on the desktop client and in the Discord Activity, desktopLinks.ts), with its
// campaign and number when the clip's id is known (desktopLinksModel.ts clipUrlOf)
export function clipLink(token: string, id: string | null | undefined): string {
  return clipUrlOf(pageLinkBase(location.origin, pageRoot()), token, id);
}

// the token of a clip link's path (/clip/<token>, also under /2/), else null
export function clipTokenOf(path: string): string | null {
  const m = /\/clip\/([\w-]{8,64})\/?$/.exec(path);
  return m ? m[1] : null;
}

const statusOf = (e: unknown) => (e instanceof PlatformError ? e.status : 0);
export const isOff = (e: unknown) => statusOf(e) === 404;
export const needsSignIn = (e: unknown) => statusOf(e) === 401 || statusOf(e) === 403;
export const isKeptFull = (e: unknown) => e instanceof PlatformError && e.status === 429 && e.code === "kept_full";

// the platform's address; while the page still asks which platform it has (Replays opened at once), the answer is
// waited for: a 404 then hid these lists for the whole page load
async function apiUrl(): Promise<string> {
  let p = platformState();
  if (p.mode === "loading") p = await platformSession();
  // no platform (community mode): as off
  if (p.mode !== "platform") throw new PlatformError("no platform", 404);
  return p.apiUrl;
}

function savedOf(v: unknown): SavedClip {
  const o = v && typeof v === "object" ? (v as Record<string, unknown>) : {};
  const id = typeof o.id === "string" || typeof o.id === "number" ? String(o.id) : null;
  const token = typeof o.token === "string" ? o.token : null;
  if (!id || !token) throw new PlatformError("no clip in the answer", 500);
  return { id, token };
}

export const LIVE_CLIPS: ClipsApi = {
  live: true,
  mine: async () => readClips(await api.getMyClips(await apiUrl())),
  tronstats: async () => readTronstats(await api.getTronstatsClips(await apiUrl())),
  save: async (origin, w, camera, title) => {
    const body = clipBody(origin, w, camera, title);
    let saved: SavedClip;
    if (origin.kind !== "device") saved = savedOf(await api.postClip(await apiUrl(), body));
    else {
      const bytes = await origin.bytes();
      if (!bytes) throw new PlatformError("the round is gone", 410);
      const view = (await origin.view?.().catch(() => null)) ?? null;
      saved = savedOf(await api.postDeviceClip(await apiUrl(), body, bytes, view));
    }
    clipSaved(w.to - w.from);
    return saved;
  },
  rename: async (id, title) => {
    await api.patchClip(await apiUrl(), id, { title });
  },
  remove: async (id) => {
    try {
      await api.deleteClip(await apiUrl(), id);
    } catch (e) {
      if (statusOf(e) !== 404 && statusOf(e) !== 410) throw e; // gone already: the same end
    }
  },
  info: async (token) => {
    const info = readClipInfo(await api.getClipByToken(await apiUrl(), token));
    if (!info) throw new PlatformError("not a clip", 404);
    return info;
  },
  pack: async (token, version) => readPack(await api.getClipPack(await apiUrl(), token, version)),
  round: async (token) => readPack(await api.getClipRound(await apiUrl(), token)),
  views: async (token) => api.getClipViews(await apiUrl(), token).catch(() => null),
  keep: async (what) => {
    await api.postKept(await apiUrl(), what);
  },
  unkeep: async (roundId) => {
    try {
      await api.deleteKept(await apiUrl(), roundId);
    } catch (e) {
      if (statusOf(e) !== 404) throw e;
    }
  },
  record: async (what) => ("session" in what ? api.getRecentGamePack(await apiUrl(), what.session) : api.getRoundPack(await apiUrl(), what.round))
};

export type ClipsStatus = "off" | "loading" | "signedOut" | "ready" | "failed";

export interface ClipsState {
  status: ClipsStatus;
  clips: MyClip[];
  tronstats: TronstatsClips | null; // null: not read, or not answered
  refresh(): void;
  // the list changed here: the clip in it at once (the platform's list follows)
  changed(change: { saved?: MyClip; renamed?: { id: string; title: string }; removed?: string }): void;
}

// a clip just saved, as the list shows it until it is read again
export function clipOfSave(saved: SavedClip, rest: Omit<MyClip, "id" | "token" | "url" | "createdAt">): MyClip {
  return readClip({ ...rest, id: saved.id, token: saved.token, url: "/clip/" + saved.token, createdAt: Math.floor(Date.now() / 1000) }) as MyClip;
}

// the player's clips while `active` (Replays is up), read again when `who` (the player) changes
export function useClips(source: ClipsApi, active: boolean, who: string | null): ClipsState {
  const [status, setStatus] = useState<ClipsStatus>("loading");
  const [clips, setClips] = useState<MyClip[]>([]);
  const [tronstats, setTronstats] = useState<TronstatsClips | null>(null);
  const [tries, setTries] = useState(0);
  const off = useRef(false); // 404 once: off for the page load
  useEffect(() => {
    if (!active) return;
    if (off.current && source.live) {
      setStatus("off");
      return;
    }
    let gone = false;
    source.mine().then(
      (list) => {
        if (gone) return;
        setClips(list);
        setStatus("ready");
        source.tronstats().then(
          (x) => !gone && setTronstats(x),
          () => !gone && setTronstats(null)
        );
      },
      (e: unknown) => {
        if (gone) return;
        if (isOff(e)) off.current = true;
        setClips([]);
        setTronstats(null);
        setStatus(isOff(e) ? "off" : needsSignIn(e) ? "signedOut" : "failed");
      }
    );
    return () => {
      gone = true;
    };
  }, [source, active, who, tries]);
  const refresh = useCallback(() => setTries((n) => n + 1), []);
  const changed = useCallback<ClipsState["changed"]>((c) => {
    setClips((list) => {
      let next = list;
      if (c.saved) next = [c.saved, ...next.filter((x) => x.id !== c.saved!.id)];
      if (c.renamed) next = next.map((x) => (x.id === c.renamed!.id ? { ...x, title: c.renamed!.title } : x));
      if (c.removed) next = next.filter((x) => x.id !== c.removed);
      return next;
    });
  }, []);
  return { status, clips, tronstats, refresh, changed };
}

// a file the player downloads (a record, a video)
export function saveFile(data: Blob, name: string): void {
  const url = URL.createObjectURL(data);
  const a = document.createElement("a");
  a.href = url;
  a.download = name;
  document.body.appendChild(a);
  a.click();
  a.remove();
  window.setTimeout(() => URL.revokeObjectURL(url), 30000);
}
