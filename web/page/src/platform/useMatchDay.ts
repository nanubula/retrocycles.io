// Match day: the events this player plays in, followed (matchDay.ts createFollow) while
// `on`, over the platform's source. `session` restarts it (a sign-in, a sign-out:
// another caller, another list). App turns it on only while the lane's event is in check-in, about to
// start or live, so a visitor on an ordinary day asks nothing.
import { useEffect, useRef, useState } from "react";
import { createFollow, type Follow } from "./matchDay";
import type { TourSource } from "./tournaments";
import type { TournamentDetail } from "./tournamentTypes";

export function useMatchDay(on: boolean, source: TourSource | null, session: string | null): { events: TournamentDetail[]; refresh(): void } {
  const [events, setEvents] = useState<TournamentDetail[]>([]);
  const follow = useRef<Follow | null>(null);
  useEffect(() => {
    if (!on || !source) {
      setEvents([]);
      return;
    }
    // another caller (a sign-out, another account): the last one's events go at once, not when (if ever) the new
    // follow finds a list to say
    setEvents([]);
    const f = createFollow({
      mine: () => source.mine(),
      event: (slug) => source.event(slug),
      watch: (slug, onChanged, onMatch) => source.watch(slug, onChanged, onMatch),
      setTimer: (fn, ms) => window.setTimeout(fn, ms),
      clearTimer: (id) => window.clearTimeout(id),
      onUpdate: setEvents
    });
    follow.current = f;
    f.start();
    return () => {
      f.stop();
      follow.current = null;
    };
  }, [on, source, session]);
  return { events, refresh: () => follow.current?.refresh() };
}
