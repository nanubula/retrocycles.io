// The home menu's background as data, for App: the list of segments plays (player.ts) while the home
// screen is bare, and the attract scene stays where the list may not play (the Discord Activity, a low graphics
// quality, the MENU BACKGROUND setting on SCENE) or until its pack has loaded.
import { useCallback, useEffect, useMemo, useRef, useState, useSyncExternalStore } from "react";
import type { Aa } from "../../aa/types";
import { aaReplayEngine } from "../../platform/replay";
import { readPack, type ReplayPack } from "../../platform/replayPack";
import { platformAsset } from "../../platform/tournaments";
import { platformState, subscribePlatform } from "../../platform/session";
import type { HomeBackground } from "../../platform/homeModel";
import { ReelPlayer, type ReelLine } from "./player";
import { avoidValue, freeSpan, lensShift, type Box } from "./camera";
import { reelPaused } from "../../platform/homeModel";
import type { HomeBefore } from "../yearReady/useYearReady";

export type { ReelLine } from "./player";

// the Low tier, chosen or Auto's step (web/wasm/API.md "Graphics quality"); the desktop client has no tiers
export function lowGraphics(aa: Aa): boolean {
  const q = aa.getConfig("BROWSER_QUALITY")?.value;
  if (q === "1") return true;
  return q === "0" && Number(aa.getConfig("BROWSER_QUALITY_LEVEL")?.value ?? 2) <= 1;
}

// the page over the picture: the wordmark and the menu's lanes (the left column), and the other words on the home
// screen (the status cells, the line under the menu, the documents line), measured as they are now
const boxes = (selector: string): Box[] =>
  [...document.querySelectorAll<HTMLElement>(selector)].map((el) => el.getBoundingClientRect()).filter((r) => r.width > 0 && r.height > 0);
// where across the free part right of the menu the picture's middle (the action) sits: a little left of its middle.
// A view fits within the nearer edge's
// room each way (free), so the action stays clear of the menu
export const REEL_AIM = 0.4;
function frameNow(): { shift: string; avoid: string; free: number; aspect: number; top: number; bottom: number } {
  const w = window.innerWidth, h = window.innerHeight;
  const column = boxes(".frame > .mark, .strip > .tile, .strip-more");
  const words = boxes("#status, .home-say, .home-foot, .community-cell");
  // the panels the home screen may hold over the picture (the event's winners, a match, a challenge, the banners)
  const panels = boxes(".rewards-duel-home, .ck-banner, .hs-hint, .news-panel");
  const span = freeSpan(w, column, h, panels);
  // over the free part: the bar and the cells at the top (the event's score bar, the status cells, a banner), the
  // footer line at the foot (the documents line, the community cell)
  const [x0, x1] = span ?? [0, w];
  const over = (b: Box) => b.right > x0 && b.left < x1;
  const top = Math.max(0, ...boxes("#tour-scorebar, #status, .frame > .mark, .ck-banner, .hs-hint").filter((b) => b.top < h * 0.4 && over(b)).map((b) => b.bottom));
  const bottom = Math.min(h, ...boxes(".home-foot, .home-say, .community-cell, #home-reel").filter((b) => b.top > h * 0.6 && over(b)).map((b) => b.top));
  return {
    shift: String(lensShift(w, column, h, panels, span ? REEL_AIM : 0.5)),
    avoid: avoidValue(w, h, [...column, ...words, ...panels]),
    // what a view may fill each way from that point: the nearer edge's room, as a free part centred there
    free: span && w > 0 ? (2 * Math.min(REEL_AIM, 1 - REEL_AIM) * (span[1] - span[0])) / w : 1,
    aspect: h > 0 ? w / h : 16 / 9,
    top: h > 0 ? top / h : 0.11,
    bottom: h > 0 ? bottom / h : 1
  };
}

const still = () => typeof window !== "undefined" && window.matchMedia("(prefers-reduced-motion: reduce)").matches;

export interface HomeReel {
  line: ReelLine | null;
  veil: { on: boolean; ms: number };
  holds: boolean; // the list's replay holds the client
  free(): Promise<void>; // give the client back (before a game starts)
}

export function useHomeReel(o: {
  aa: Aa | null;
  ready: boolean; // the client is ready
  bg: HomeBackground;
  allowed: boolean; // the list may play on this page (not the Activity, not the setting's SCENE)
  active: boolean; // the home screen is bare
  paused: boolean; // the page is hidden (reelPaused)
  began(): void; // the list's replay took the client
  before?: HomeBefore | null; // what plays once before the list, on the same client (the year review's announcement)
}): HomeReel {
  const [line, setLine] = useState<ReelLine | null>(null);
  const [veil, setVeil] = useState({ on: false, ms: 0 });
  const [holds, setHolds] = useState(false);
  const [failed, setFailed] = useState<string | null>(null); // the list's id that could not play (or "low")
  const began = useRef(o.began);
  began.current = o.began;

  const made = useMemo(() => {
    if (!o.aa || !o.ready) return null;
    const engine = aaReplayEngine(o.aa, {
      began: () => {
        setHolds(true);
        began.current();
      }
    });
    if (!engine) return null;
    const player = new ReelPlayer(o.aa, engine, { line: setLine, veil: (on, ms) => setVeil({ on, ms }), failed: () => setFailed((f) => f ?? "list"), frame: frameNow }, still);
    return { aa: o.aa, engine, player };
  }, [o.aa, o.ready]);
  const player = made?.player ?? null;
  const first = useRef<HomeBefore | null>(null); // holds the client now
  const leaving = useRef<Promise<void>>(Promise.resolve()); // its stop, which a game that starts waits for as well
  const dismiss = useCallback((): Promise<void> | null => {
    const was = first.current;
    first.current = null;
    return was ? (leaving.current = was.stop()) : null;
  }, []);

  // the pack, fetched once the list is wanted
  const segments = o.bg.kind === "segments" ? o.bg : null;
  const wanted = !!player && !!segments && o.allowed && failed === null;
  const [pack, setPack] = useState<{ url: string; pack: ReplayPack } | null>(null);
  const packUrl = segments?.pack ?? null;
  // a root-relative pack is the platform's (platformAsset): on the desktop client it is fetched from the platform's
  // address, known once the platform answered. The list kept from the last start plays before that, and its pack fetched
  // then went to the page's own origin and failed: no list for that page load
  const platformMode = useSyncExternalStore(subscribePlatform, () => platformState().mode);
  const waitPlatform = !!packUrl && packUrl.startsWith("/") && platformMode === "loading";
  useEffect(() => {
    if (!wanted || !packUrl || pack?.url === packUrl || waitPlatform) return;
    let live = true;
    void fetch(platformAsset(packUrl), { credentials: "omit" })
      .then((r) => (r.ok ? r.arrayBuffer() : Promise.reject(new Error("HTTP " + r.status))))
      .then(readPack)
      .then(
        (p) => live && setPack({ url: packUrl, pack: p }),
        (e) => {
          console.info("home background: no pack (" + String(e) + ")");
          if (live) setFailed("pack");
        }
      );
    return () => {
      live = false;
    };
  }, [wanted, packUrl, pack?.url, waitPlatform]);

  // a new list (another id) may play again
  useEffect(() => setFailed((f) => (f === "low" ? f : null)), [segments?.id]);

  const free = useCallback(async () => {
    if (!player) return;
    const was = dismiss();
    await (was ?? leaving.current);
    await player.stop();
    setHolds(false);
    // (what played before the list left the picture dark)
    if (was) setVeil({ on: false, ms: 500 });
  }, [player, dismiss]);

  const ready = wanted && !!segments && pack?.url === segments.pack;
  const before = o.active ? o.before ?? null : null;
  const play = ready && o.active && !before;
  useEffect(() => {
    if (!player || !made) return;
    let live = true;
    if (before) {
      if (first.current !== before)
        void Promise.all([player.stop(), leaving.current]).then(() => {
          if (!live) return;
          first.current = before;
          before.start(made.aa, made.engine, (on, ms) => setVeil({ on, ms }));
        });
    } else if (play && segments && pack) {
      // also when an earlier run of this effect sent it away and it is still closing its replay
      const was = dismiss();
      void (was ?? leaving.current).then(() => live && player.start(segments, pack.pack));
    } else void free();
    return () => {
      live = false;
    };
  }, [player, made, before, play, segments, pack, free, dismiss]);

  useEffect(() => player?.pause(o.paused), [player, o.paused]);

  // Auto stepped down to Low while the list played: the device keeps the scene
  useEffect(() => {
    if (!play || !o.aa) return;
    const aa = o.aa;
    const t = window.setInterval(() => lowGraphics(aa) && setFailed("low"), 2000);
    return () => window.clearInterval(t);
  }, [play, o.aa]);

  useEffect(() => () => void player?.stop(), [player]);

  return { line, veil, holds, free };
}

// the list pauses while the page is hidden (reelPaused: a hidden tab, a minimized window); a window without the focus
// plays on
export function usePagePaused(): boolean {
  const read = () => reelPaused(document.visibilityState);
  const [paused, setPaused] = useState(read);
  useEffect(() => {
    const update = () => setPaused(read());
    document.addEventListener("visibilitychange", update);
    return () => document.removeEventListener("visibilitychange", update);
  }, []);
  return paused;
}
