// The announcement's steps, for App: it waits for the bare home screen, plays once on a device (scene.ts), folds into the status bar's cell and
// stays there as the way to the film. Nothing of it while a game, a sheet or another page is up, and a press on the menu ends it at once.
import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import type { Aa } from "../../aa/types";
import { isDesktop } from "../../aa/host/interface";
import { bearerHeaders } from "../../platform/client";
import { pageSiteUrl } from "../../platform/session";
import type { ReplayEngine } from "../../platform/replay";
import { pageRoot } from "../../links";
import { deviceStore, nextPhase, noteTold, ownYear, wasTold, yearAddress, yearAgain } from "./whose";
import { busyHome, freeArea } from "./area";
import type { YearScene } from "./scene";

export type YearPhase = "off" | "wait" | "show" | "fold" | "cell";
// what takes the client before the home menu's list does (useHomeReel)
export interface HomeBefore {
  start(aa: Aa, engine: ReplayEngine, veil: (on: boolean, ms: number) => void): void;
  stop(): Promise<void>;
}
export interface YearReady {
  phase: YearPhase;
  own: boolean;
  href: string; // the player's own film, else everyone's
  all: string; // everyone's film
  begun: boolean; // the number is being written (until then the menu is there as ever)
  words: boolean;
  flat: boolean; // no scene (an older or slow device, reduced motion): the page draws the number itself
  scene: () => YearScene | null;
  before: HomeBefore | null;
  close(): void;
  later(): void; // something else came up: the words were there, then the cell; else it plays again when that has gone
  folded(): void;
}

const QUIET = 1300; // ms of a bare home screen before it starts
const PATIENCE = 20000; // something else stands over the home screen that long: the cell alone, the animation at another visit
const SCENE_WAIT = 16000; // no number on the grid after that: the page draws it
const still = () => window.matchMedia("(prefers-reduced-motion: reduce)").matches;
const yearBase = () => (isDesktop() ? pageSiteUrl() : pageRoot().replace(/\/$/, ""));
const again = () => yearAgain(pageRoot(), location.search, import.meta.env.DEV);

export function useYearReady(o: {
  who: { handle: string | null; api: string | null } | null; // a player who has played before; null: a new visitor, or not known yet
  everyone: boolean; // the page knows who is here and may show the cell: a new visitor gets it too, without the announcement
  bare: boolean; // the home screen with nothing over it
  grid: boolean; // this device may play a scene on the home screen
}): YearReady {
  const [phase, setPhase] = useState<YearPhase>("off");
  const [slug, setSlug] = useState<string | null>(null);
  const [begun, setBegun] = useState(false);
  const [words, setWords] = useState(false);
  const [flat, setFlat] = useState(false);
  const scene = useRef<YearScene | null>(null), run = useRef(0);
  const veil = useRef<((on: boolean, ms: number) => void) | null>(null);
  const grid = useRef(o.grid);
  grid.current = o.grid;

  const handle = o.who?.handle ?? null, api = o.who?.api ?? null, known = !!o.who, everyone = o.everyone;
  useEffect(() => {
    const look = again();
    // (logged out: nothing of the player who was here)
    setSlug(null);
    if (!known && !look && !everyone) { setPhase("off"); return; }
    let live = true;
    void ownYear({ base: yearBase(), api, headers: bearerHeaders(), handle, store: deviceStore() }).then((own) => {
      if (!live) return;
      if (!own && !look) { setPhase("off"); return; }
      setSlug(own?.slug ?? null);
      setPhase((p) => nextPhase(p, { known, told: wasTold(deviceStore()), look }));
    });
    return () => { live = false; };
  }, [known, everyone, handle, api]);

  // it starts on a bare home screen that somebody sees: a page opened in a tab behind waits for its turn
  useEffect(() => {
    if (phase !== "wait" || !o.bare) return;
    const since = performance.now();
    let timer = 0;
    const start = () => {
      if (busyHome()) {
        if (performance.now() - since > PATIENCE) setPhase("cell");
        else timer = window.setTimeout(start, QUIET);
        return;
      }
      setWords(false);
      setBegun(false);
      setFlat(!grid.current || still());
      setPhase("show");
    };
    const arm = () => {
      window.clearTimeout(timer);
      if (document.visibilityState !== "hidden") timer = window.setTimeout(start, QUIET);
    };
    arm();
    document.addEventListener("visibilitychange", arm);
    return () => { window.clearTimeout(timer); document.removeEventListener("visibilitychange", arm); };
  }, [phase, o.bare]);
  // the number that the page draws itself: the words come with it
  useEffect(() => {
    if (phase !== "show" || !flat) return;
    setBegun(true);
    const timer = window.setTimeout(() => setWords(true), still() ? 0 : 1500);
    return () => window.clearTimeout(timer);
  }, [phase, flat]);
  // (a client that does not play it and says nothing)
  useEffect(() => {
    if (phase !== "show" || flat || words) return;
    const timer = window.setTimeout(() => setFlat(true), SCENE_WAIT);
    return () => window.clearTimeout(timer);
  }, [phase, flat, words]);
  useEffect(() => { if (words) noteTold(deviceStore()); }, [words]);
  // something came over the home screen: away with it. Not read yet: it comes again
  useEffect(() => {
    if (!o.bare) setPhase((p) => (p === "show" || p === "fold" ? (words ? "cell" : "wait") : p));
  }, [o.bare, words]);

  const before = useMemo<HomeBefore>(() => ({
    start(aa, engine, to) {
      const mine = ++run.current;
      veil.current = to;
      // (the scene's code may come after the client was asked back, for a game: then it does not start)
      void import("./scene").then(({ YearScene }) => {
        if (mine !== run.current) return;
        const s = new YearScene(aa, engine, freeArea, { veil: to, begun: () => setBegun(true), up: () => setWords(true), failed: () => setFlat(true) });
        scene.current = s;
        void s.play();
      }, () => { if (mine === run.current) setFlat(true); });
    },
    async stop() {
      run.current++;
      const s = scene.current;
      scene.current = null;
      await s?.stop();
    }
  }), []);
  const close = useCallback(() => {
    noteTold(deviceStore());
    setPhase((p) => (p === "show" ? (words ? "fold" : "cell") : p));
    if (scene.current) veil.current?.(true, 420);
  }, [words]);
  const later = useCallback(() => {
    if (words) close();
    else setPhase((p) => (p === "show" ? "wait" : p));
  }, [words, close]);
  const folded = useCallback(() => setPhase((p) => (p === "fold" ? "cell" : p)), []);
  const getScene = useCallback(() => scene.current, []);
  return { phase, own: slug !== null, href: yearAddress(yearBase(), slug), all: yearAddress(yearBase(), null), begun, words, flat, scene: getScene, before: !flat && (phase === "show" || phase === "fold") ? before : null, close, later, folded };
}
