// What the desktop client held while its page was closed in a game: its rounds into Recent games, its clip marks into
// drafts (the rules in heldModel.ts). The ids taken are kept in localStorage (rc.heldTaken), so a hand-over that runs
// twice keeps each round and each draft once. The browser has no closed page: none of this runs there.
import { useEffect } from "react";
import { hostHeldAsk, hostHeldTaken, isDesktop, onHostHeldMarks } from "../aa/host/interface";
import { addDraft } from "./liveClips";
import { takeHeld } from "./heldModel";

const KEY = "rc.heldTaken";
let memo: string[] = []; // when storage is blocked: for this page load

export function heldSeen(): string[] {
  try {
    const v = JSON.parse(window.localStorage.getItem(KEY) ?? "[]");
    return Array.isArray(v) ? v.filter((x): x is string => typeof x === "string") : [];
  } catch {
    return memo;
  }
}

function remember(ids: string[]) {
  memo = ids;
  try {
    window.localStorage.setItem(KEY, JSON.stringify(ids));
  } catch {
    // blocked storage: memo holds them
  }
}

// App's part: once the page listens (its recorder too, useLocalRecorder before this), it asks the game for what it held;
// the rounds come as recordRound events (aa/host/desktop.ts), then the marks
export function useHeldGame(ready: boolean, strip: (name: string) => string) {
  useEffect(() => {
    if (!ready || !isDesktop()) return;
    onHostHeldMarks((msg) => {
      const { drafts, taken, seen } = takeHeld(msg, heldSeen(), strip);
      for (const d of drafts) addDraft(d);
      remember(seen);
      if (taken.length) hostHeldTaken(taken);
    });
    hostHeldAsk();
    return () => onHostHeldMarks(null);
  }, [ready, strip]);
}
