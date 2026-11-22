// The game feed (the HUD style MODERN, beside CycleHud): the room's events (kills, crashes, bases,
// zones, rounds: chat/sort.ts kind "event") apart from the chat, at the top right, the way the
// replay viewer shows them (tournaments/history/replay/parts.tsx Feed): one strip a line, the
// newest on top, each gone FEED_MS after it came, the last second fading. The chat overlay at rest
// leaves these lines out while the feed is up (App.tsx); its open panel keeps them (ALL, EVENTS).
// Names in the colours of their sides (hudSides.ts: the team's colour, or the rider's own alone on
// a team); a line where a rider of the player's own team went down (the player too) stands on a
// dark red strip in a red line, so a lost teammate is seen without reading the names (no square of the rider's colour
// before it). Takes no pointer, no focus.
import { useEffect, useState } from "react";
import type { Aa, AaPlayer, AaTeam } from "../aa/types";
import type { ChatEntry } from "../chat/sort";
import { isEvent } from "../chat/sort";
import { Points, readable, Runs } from "./ChatOverlay";
import { colourOf, downSide, hex15, sidesOf, type Sides } from "./hudSides";
import { isDesktop } from "../aa/host/interface";

export const FEED_MS = 8000;
const FEED_MAX = 5;
const FEED_MAX_COMPACT = 3;

function FeedLine({ e, sides, teams }: { e: ChatEntry; sides: Sides; teams: AaTeam[] }) {
  const parts = e.parts ?? [{ text: e.text }];
  const both = e.victimPoints !== undefined;
  const first = parts.findIndex((p) => p.name);
  const last = parts.length - 1 - [...parts].reverse().findIndex((p) => p.name);
  const colour = (text: string): string | null => {
    const p = sides.byName.get(text);
    if (p) return readable(colourOf(sides, p));
    const tm = teams.find((x) => x.name === text);
    return tm ? readable(hex15(tm.color)) : null;
  };
  return (
    <>
      {parts.map((p, i) => {
        const c = p.name ? colour(p.text) : null;
        return (
          <span key={i}>
            {p.name ? (
              <b className="feed-who" style={c ? { color: c } : undefined}>
                {c ? p.text : <Runs runs={p.name} />}
              </b>
            ) : (
              <span className="feed-verb">{p.text}</span>
            )}
            {both && i === first && e.points !== undefined && <Points n={e.points} />}
            {both && i === last && i !== first && <Points n={e.victimPoints!} />}
          </span>
        );
      })}
      {!both && e.points !== undefined && <Points n={e.points} />}
    </>
  );
}

export function GameFeed({ aa, entries, players, compact = false, touch = false }: { aa: Aa; entries: ChatEntry[]; players: AaPlayer[]; compact?: boolean; touch?: boolean }) {
  const [now, setNow] = useState(() => performance.now());
  const events = entries.filter(isEvent);
  const newest = events.length ? events[events.length - 1].at : 0;
  const shown = events.filter((e) => now - e.at < FEED_MS).slice(compact ? -FEED_MAX_COMPACT : -FEED_MAX).reverse();

  // a tick while lines are up, for the fade
  const live = shown.length > 0 || performance.now() - newest < FEED_MS;
  useEffect(() => {
    if (!live) return;
    setNow(performance.now());
    const timer = window.setInterval(() => setNow(performance.now()), 250);
    return () => window.clearInterval(timer);
  }, [live, newest]);

  if (!shown.length) return null;
  // the teams change with the players (the "players" event, at most every half second)
  let teams: AaTeam[] = [];
  try {
    teams = aa.getTeams?.() ?? [];
  } catch {
    teams = [];
  }
  const sides = sidesOf(players, teams);
  // the desktop client draws the frame rate in the corner right of the first line (hud.css .feed.has-fps)
  let fps = false;
  try {
    fps = isDesktop() && aa.getConfig("SHOW_FPS")?.value === "1";
  } catch {
    fps = false;
  }

  return (
    <ol className={"feed" + (touch ? " is-touch" : "") + (fps ? " has-fps" : "")} id="game-feed" aria-hidden="true">
      {shown.map((e) => {
        const down = downSide(e, sides);
        const age = Math.min(1, Math.max(0, (now - e.at - (FEED_MS - 1000)) / 1000));
        const named = !!e.parts?.some((p) => p.name);
        return (
          <li key={e.id} className={"feed-line" + (down ? " is-" + down + (down === "me" ? " is-ally" : "") : "") + (named ? "" : " is-note")} style={{ opacity: 1 - age }}>
            <FeedLine e={e} sides={sides} teams={teams} />
          </li>
        );
      })}
    </ol>
  );
}
