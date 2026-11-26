// Pickup matches: the public list of pickup matches, read from the platform with no
// sign-in (pickupModel.ts holds the rules and the platform's answers), for the Replays page's PICKUP
// MATCHES section (components/PickupMatches.tsx).
// - The first page is read when Replays opens (its answer also says whether the section shows: 404 is
//   off, for the rest of the page load), again for each filter, and again on a return after a minute.
// - The next page is read on LOAD MORE, or when the list's end comes into view.
// - A match's rounds are read once per page load; its pack when WATCH plays it (the browser may keep
//   it: a pack does not change).
import { useCallback, useEffect, useReducer, useRef, useState } from "react";
import * as api from "./client";
import { PlatformError } from "./client";
import { pageRoot } from "../links";
import { pageLinkBase } from "./desktopLinks";
import { platformSession, platformState } from "./session";
import { readPack, type ReplayPack } from "./replayPack";
import { EMPTY_LIST, errorOf, filterKey, pickupQuery, pickupReducer, readDetail, readPage, type PickupDetail, type PickupError, type PickupFilter, type PickupList, type PickupMatch, type PickupPage, pickupMomentQuery } from "./pickupModel";

// where the section reads from: the platform
export interface PickupSource {
  live: boolean;
  list(filter: PickupFilter, before: string | null): Promise<PickupPage>;
  detail(match: Pick<PickupMatch, "id"> & Partial<PickupMatch>): Promise<PickupDetail>;
  pack(match: Pick<PickupMatch, "id" | "pack">): Promise<ReplayPack>;
}

// the platform's address; while the page still asks which platform it has (Replays opened at once), the answer is
// waited for: a 404 then hid these lists for the whole page load
async function apiUrl(): Promise<string> {
  let p = platformState();
  if (p.mode === "loading") p = await platformSession();
  // no platform (community mode): as off
  if (p.mode !== "platform") throw new PlatformError("no platform", 404);
  return p.apiUrl;
}

export const LIVE_PICKUP: PickupSource = {
  live: true,
  list: async (filter, before) => readPage(await api.getPickupMatches(await apiUrl(), pickupQuery(filter, before))),
  detail: async (match) => {
    const d = readDetail(await api.getPickupMatch(await apiUrl(), match.id), match.teams ? (match as PickupMatch) : null);
    if (!d) throw new PlatformError("not a pickup match", 404);
    return d;
  },
  pack: async (m) => readPack(await api.getPickupPack(await apiUrl(), m.id, m.pack))
};

// a match's link on this page (the site's on the desktop client, desktopLinks.ts); at: a moment of it (the viewer's
// round, from 0, and its second)
export function pickupLink(id: string, at?: { round: number; t: number }): string {
  return pageLinkBase(location.origin, pageRoot()) + "pickup/" + id + (at ? pickupMomentQuery(at.round, at.t) : "");
}

const statusOf = (e: unknown) => (e instanceof PlatformError ? e.status : 0);
const retryOf = (e: unknown) => (e instanceof PlatformError ? e.retryAfter : null);

// ---- the list ---------------------------------------------------------------------------------

const FRESH_MS = 60_000;

// kept for the page load: the last list (a return to the page shows it at once) and the platform's off
let kept: { list: PickupList; at: number; source: PickupSource } | null = null;
let offForLoad = false;

export interface PickupListHandle {
  list: PickupList;
  more(): void; // the next page
  retry(): void; // the failed read again (the first page, or the next)
}

// The list for `filter` while `active` (Replays is open)
export function usePickupList(source: PickupSource, active: boolean, filter: PickupFilter): PickupListHandle {
  const key = filterKey(filter);
  const [list, dispatch] = useReducer(pickupReducer, undefined, () => (kept && kept.source === source && kept.list.key === key ? kept.list : EMPTY_LIST));
  const now = useRef(list);
  now.current = list;
  const want = useRef(filter);
  want.current = filter;
  useEffect(() => {
    if (list.status === "ready") kept = { list, at: kept?.list.key === list.key && kept.source === source ? kept.at : Date.now(), source };
  }, [list, source]);

  const read = useCallback(
    (append: boolean) => {
      const cur = now.current;
      if (append && (!cur.next || cur.more === "loading" || cur.key !== key)) return;
      const before = append ? cur.next : null;
      dispatch(append ? { type: "more", key } : { type: "start", key });
      source.list(want.current, before).then(
        (page) => {
          if (!append) kept = null; // the new first page: fresh from now
          dispatch({ type: "page", key, page, append });
        },
        (e: unknown) => {
          const error: PickupError = errorOf(statusOf(e));
          if (error === "off" && source.live) offForLoad = true;
          dispatch({ type: "fail", key, error, retryAfter: retryOf(e), append });
        }
      );
    },
    [source, key]
  );

  useEffect(() => {
    if (!active) return;
    if (offForLoad && source.live) {
      dispatch({ type: "start", key });
      dispatch({ type: "fail", key, error: "off", retryAfter: null, append: false });
      return;
    }
    const cur = now.current;
    if (cur.key === key && cur.status === "ready" && kept && kept.source === source && kept.list.key === key && Date.now() - kept.at < FRESH_MS) return;
    read(false);
  }, [active, key, source, read]);

  const more = useCallback(() => read(true), [read]);
  const retry = useCallback(() => read(now.current.status === "ready"), [read]);
  return { list, more, retry };
}

// ---- one match --------------------------------------------------------------------------------

const details = new Map<string, PickupDetail>();

export type DetailState = PickupDetail | "failed" | "limited" | "gone" | null;

// a match's rounds, read once per page load; `tries` reads a failed one again
export function usePickupDetail(source: PickupSource, match: PickupMatch | null): { detail: DetailState; retry(): void } {
  const [got, setGot] = useState<{ id: string; v: DetailState } | null>(null);
  const [tries, setTries] = useState(0);
  useEffect(() => {
    if (!match) return;
    const cached = source.live ? details.get(match.id) : undefined;
    if (cached) {
      setGot({ id: match.id, v: cached });
      return;
    }
    let gone = false;
    setGot({ id: match.id, v: null });
    source.detail(match).then(
      (v) => {
        if (source.live) details.set(match.id, v);
        if (!gone) setGot({ id: match.id, v });
      },
      (e: unknown) => {
        if (gone) return;
        const s = statusOf(e);
        setGot({ id: match.id, v: s === 404 || s === 410 ? "gone" : s === 429 ? "limited" : "failed" });
      }
    );
    return () => {
      gone = true;
    };
  }, [match, source, tries]);
  const retry = useCallback(() => setTries((n) => n + 1), []);
  return { detail: match && got && got.id === match.id ? got.v : null, retry };
}
