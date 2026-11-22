// The home screen's winners message (winners.ts): the newest finished event in
// its 72 hour window, read once for its roster and its final, unless this browser saw it before
// (rc.winnersSeen). The page marks it seen once it shows (seen()); it stays for the rest of the
// load until CLOSE.
import { useCallback, useEffect, useState } from "react";
import type { TournamentDetail, TournamentList } from "./tournamentTypes";
import type { TourSource } from "./tournaments";
import { SEEN_KEY, markSeen, parseSeen, winnersCandidate, winnersOf, type Winners } from "./winners";

function readSeen(): string[] {
  try {
    return parseSeen(localStorage.getItem(SEEN_KEY));
  } catch {
    return [];
  }
}

export interface WinnersState {
  winners: Winners | null;
  seen(): void; // it showed: not again on this browser
  close(): void; // CLOSE: gone for this load
}

export function useWinners(list: TournamentList | undefined, source: TourSource | null): WinnersState {
  // what was seen when the page loaded: the one shown in this load stays until closed
  const [seenAtLoad] = useState(readSeen);
  const [closed, setClosed] = useState<string | null>(null);
  const [event, setEvent] = useState<TournamentDetail | null>(null);
  const now = Math.floor(Date.now() / 1000);
  const slug = source ? winnersCandidate(list, now, seenAtLoad) : null;
  useEffect(() => {
    setEvent(null);
    if (!slug || !source) return;
    let gone = false;
    source.event(slug).then(
      (e) => {
        if (!gone) setEvent(e);
      },
      () => {
        /* no message: it is not worth a retry */
      }
    );
    return () => {
      gone = true;
    };
  }, [slug, source]);
  const winners = event && event.slug === slug && closed !== slug ? winnersOf(event, now) : null;
  const shown = winners?.slug ?? null;
  const seen = useCallback(() => {
    if (!shown) return;
    try {
      localStorage.setItem(SEEN_KEY, JSON.stringify(markSeen(readSeen(), shown)));
    } catch {
      /* private mode: it may show again */
    }
  }, [shown]);
  const close = useCallback(() => setClosed(shown), [shown]);
  return { winners, seen, close };
}
