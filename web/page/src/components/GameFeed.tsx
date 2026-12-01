// The game feed (the HUD style MODERN, beside CycleHud): the room's events (kills, crashes, bases,
// zones, rounds: chat/sort.ts kind "event") apart from the chat, at the top right, the way the
// replay viewer shows them (tournaments/history/replay/parts.tsx Feed): one line an event, the
// newest on top, no bar behind it (the words carry a dark outline, hud.css), each gone FEED_MS after it came, fading at the end. The chat overlay at rest
// leaves these lines out while the feed is up (App.tsx); its open panel keeps them (ALL, EVENTS).
// Names in the colours of their sides (hudSides.ts: the team's colour, or the rider's own alone on
// a team); a line where a teammate went down has red words, so a lost teammate is seen without
// reading the names (no square of the rider's colour before it). The player's own death is a plain line:
// they know it. Settings > HUD turns the feed off (hudStyle.ts useKillFeed); with CLASSIC it shows
// while its own switch is on (useClassicKillFeed, off by default). Takes no pointer, no focus.
//
// It shares the main thread with the game: it renders when a line comes, when one goes, and with the players; the fade is
// the style sheet's animation (hud.css feed-out), and the teams are asked for only with those renders.
import { memo, useEffect, useState, type ReactNode } from "react";
import type { Aa, AaPlayer, AaTeam } from "../aa/types";
import { isEvent, type ChatEntry } from "../chat/sort";
import { useHeard, type ChatStore } from "../chat/store";
import { Points, readable, Runs } from "./ChatOverlay";
import { colourOf, downSide, hex15, sidesOf, type Sides } from "./hudSides";
import { isDesktop } from "../aa/host/interface";
import { shownRuns, shownText, useShownNames } from "../platform/nicknames";

export const FEED_MS = 8000;
const FEED_MAX = 5;
const FEED_MAX_COMPACT = 3;

function FeedLine({ e, sides, teams }: { e: ChatEntry; sides: Sides; teams: AaTeam[] }) {
  const parts = e.parts ?? [{ text: e.text }];
  const both = e.victimPoints !== undefined;
  const first = parts.findIndex((p) => p.name);
  const last = parts.length - 1 - [...parts].reverse().findIndex((p) => p.name);
  // the names as they show (platform/nicknames.ts); the colours by the names the room uses
  const names = useShownNames();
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
                {c ? shownText(p.text, names) : <Runs runs={shownRuns(p.name, names)} />}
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

// one line; its fade (hud.css feed-out) starts when the line is FEED_MS - FADE_MS old, counted from when it came up (a line that
// comes back with the feed, after the menu, is older)
const FADE_MS = 400;

function FeedStrip({ e, ally, children }: { e: ChatEntry; ally: boolean; children: ReactNode }) {
  const [delay] = useState(() => Math.round(FEED_MS - FADE_MS - (performance.now() - e.at)));
  const named = !!e.parts?.some((p) => p.name);
  return (
    <li className={"feed-line" + (ally ? " is-ally" : "") + (named ? "" : " is-note")} style={{ animationDelay: "0ms, " + delay + "ms" }}>
      {children}
    </li>
  );
}

interface GameFeedProps {
  aa: Aa;
  chat: ChatStore;
  mutes: ReadonlySet<string>;
  mutedIds: ReadonlySet<number>;
  players: AaPlayer[];
  compact?: boolean;
  touch?: boolean;
}

export const GameFeed = memo(function GameFeed({ aa, chat, mutes, mutedIds, players, compact = false, touch = false }: GameFeedProps) {
  const heard = useHeard(chat, mutes, mutedIds);
  const [, setGone] = useState(0);
  const now = performance.now();
  const events = heard.filter(isEvent);
  const shown = events.filter((e) => now - e.at < FEED_MS).slice(compact ? -FEED_MAX_COMPACT : -FEED_MAX).reverse();

  // the next line to go takes a render then
  const oldest = shown.length ? shown[shown.length - 1].id : 0;
  const goesAt = shown.length ? shown[shown.length - 1].at + FEED_MS : 0;
  useEffect(() => {
    if (!oldest) return;
    const timer = window.setTimeout(() => setGone((n) => n + 1), Math.max(0, goesAt - performance.now()) + 20);
    return () => window.clearTimeout(timer);
  }, [oldest, goesAt]);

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
      {shown.map((e) => (
        <FeedStrip key={e.id} e={e} ally={downSide(e, sides) === "ally"}>
          <FeedLine e={e} sides={sides} teams={teams} />
        </FeedStrip>
      ))}
    </ol>
  );
});
