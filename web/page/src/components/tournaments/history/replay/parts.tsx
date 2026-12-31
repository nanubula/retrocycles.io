// The broadcast viewer's layers over the play: the score bar at the top center, the feed of kills, bases
// and plays at the top right, the team lists on the two edges, the chat at the lower left, the timeline
// with its event marks in the dock, and the Settings panel. Each is a strip of the panel idiom (a
// near-black ground, square, flat) so the game stays the picture; the sides carry their team's colour,
// and a player's name its cycle's colour in the team (the team's colour with a little of their own).
import { useEffect, useRef, useState, type CSSProperties, type KeyboardEvent as ReactKeyboardEvent, type PointerEvent as ReactPointerEvent, type ReactNode } from "react";
import type { ChatLine } from "../../../../platform/tournamentTypes";
import type { ReplayState } from "../../../../aa/types";
import type { GraphicsSettings } from "../../../../platform/replay";
import { chatSpeaker, clockText } from "../../../../platform/history";
import { stripCodes, toRuns } from "../../../../chat/sort";
import { num, t, tx, type PlainKey } from "../../../../i18n";
import { TeamMark } from "../../parts";
import type { ReplayEvent, Side, SideLook, SeriesView, TeamLook, Who } from "./model";
import { moveEdge, type ClipWindow } from "../../../../platform/clipsModel";
import { NAME_SIZES, SCALES, type Cam, type Layer, type Prefs } from "./prefs";

// ---- the drawn marks (the icon set's grammar: 24 grid, 1.75 stroke, square caps, mitred joins) ----

export type GlyphName = "glance-left" | "glance-right" | "glance-back" | "pause" | "back" | "on" | "prev" | "next" | "kill" | "base" | "win" | "hide" | "chat" | "keys" | "full" | "unfull" | "view" | "back-arrow" | "camera" | "cut" | "hole" | "center" | "share" | "gear" | "chevron" | "chevron-back" | "check" | "clip" | "close" | "download" | "app";

const PATHS: Record<GlyphName, ReactNode> = {
  // the player's view cue (OwnViewCue): where the held glance turns the camera
  "glance-left": <path d="M14 6l-6 6 6 6" />,
  "glance-right": <path d="M10 6l6 6-6 6" />,
  "glance-back": <path d="M6 10l6 6 6-6" />,
  pause: <path d="M7 4h3.5v16H7zM13.5 4H17v16h-3.5z" fill="currentColor" stroke="none" />,
  back: <path d="M11 6L5 12l6 6M19 6l-6 6 6 6" />,
  on: <path d="M5 6l6 6-6 6M13 6l6 6-6 6" />,
  prev: <path d="M6 5v14M18 5l-9 7 9 7z" />,
  next: <path d="M18 5v14M6 5l9 7-9 7z" />,
  // a wall running into the crash
  kill: <path d="M2 12h9M13.5 6.5l7 11M20.5 6.5l-7 11" />,
  // a fortress zone: six straight pieces round a circle, as the game draws it
  base: <path d="M13.10 3.07L19.19 6.58M20.28 8.48L20.28 15.52M19.19 17.42L13.10 20.93M10.90 20.93L4.81 17.42M3.72 15.52L3.72 8.48M4.81 6.58L10.90 3.07" />,
  // a pennant on its pole: the round won
  win: <path d="M6 21V3M6 4h12l-3 4.5 3 4.5H6" />,
  // a line cut through
  cut: <path d="M3 12h6M15 12h6M17 3L7 21" />,
  // a gap in a wall, and the way through it
  hole: <path d="M3 8h6M15 8h6M12 21V11M8.5 14.5L12 11l3.5 3.5" />,
  // a run straight into the base
  center: (
    <>
      <circle cx="12" cy="8" r="5" />
      <path d="M12 22v-9" />
    </>
  ),
  hide: <path d="M3 3l18 18M10.6 5.1A10.4 10.4 0 0 1 12 5c6 0 9.5 7 9.5 7a17 17 0 0 1-2.6 3.5M6.6 6.6A16.6 16.6 0 0 0 2.5 12S6 19 12 19a9.6 9.6 0 0 0 5.4-1.6M9.9 9.9a3 3 0 0 0 4.2 4.2" />,
  chat: <path d="M4 5h16v11H9l-5 4z" />,
  keys: <path d="M3 6h18v12H3zM7 10h1M11 10h2M16 10h1M7 14h10" />,
  share: <path d="M12 15V3M7 8l5-5 5 5M5 12v8h14v-8" />,
  full: <path d="M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5" />,
  unfull: <path d="M9 4v5H4M20 9h-5V4M15 20v-5h5M4 15h5v5" />,
  view: <path d="M4 7h10M18 7h2M4 17h2M10 17h10M14 4v6M6 14v6" />,
  // a cog: eight square teeth round a ring
  gear: (
    <>
      <circle cx="12" cy="12" r="3" />
      <path d="M12 2.5v3M12 18.5v3M2.5 12h3M18.5 12h3M5.3 5.3l2.1 2.1M16.6 16.6l2.1 2.1M5.3 18.7l2.1-2.1M16.6 7.4l2.1-2.1" />
      <circle cx="12" cy="12" r="6.5" />
    </>
  ),
  chevron: <path d="M9 5l7 7-7 7" />,
  "chevron-back": <path d="M15 5l-7 7 7 7" />,
  check: <path d="M4.5 12.5l5 5 10-11" />,
  "back-arrow": <path d="M19 12H5M11 6l-6 6 6 6" />,
  // a clip: the in and out marks round a play
  clip: <path d="M8 5H5v14h3M16 5h3v14h-3M10.5 9v6l4.5-3z" />,
  close: <path d="M6 6l12 12M18 6L6 18" />,
  download: <path d="M12 3v12M7 10l5 5 5-5M5 20h14" />,
  app: <path d="M3 4h18v12H3zM12 16v4M8 20h8" />,
  camera: <path d="M3 7h12v10H3zM15 10l6-3v10l-6-3" />
};

export function Glyph({ name, className }: { name: GlyphName; className?: string }) {
  return (
    <svg className={"rp-glyph" + (className ? " " + className : "")} viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" strokeWidth={1.75} strokeLinecap="square" strokeLinejoin="miter">
      {PATHS[name]}
    </svg>
  );
}

// a player as the viewer shows them: the chosen name, the cycle's colour in the team
export type Look = (who: Who) => { name: string; colour: string };

// ---- the score bar ------------------------------------------------------------------------------

// two halves that meet at the screen's center, each as wide as it needs: the team's colour at the outer
// edge, its mark, its name, the games it won as lit bars, its points in this game next to the center
export function ScoreBug({ sides, score, series, label }: { sides: Record<Side, SideLook>; score: Record<Side, number | null>; series: SeriesView | null; label: string }) {
  const half = (s: Side) => {
    const look = sides[s];
    return (
      <div className={"rp-bug-side is-" + s} style={{ "--side": look.colour } as CSSProperties}>
        <span className="rp-bug-edge" aria-hidden="true" />
        {/* a team with no mark of its own (a pickup match's, a player's own games): no empty square */}
        {look.team?.tag && <TeamMark team={look.team} size="m" />}
        <span className="rp-bug-name" data-tip={look.name}>
          <span className="rp-bug-full">{look.name}</span>
          <span className="rp-bug-tag" aria-hidden="true">{look.tag || look.name}</span>
        </span>
        {series && series.need > 1 && (
          <span className="rp-pips" aria-hidden="true">
            {Array.from({ length: series.need }, (_, i) => (
              <span key={i} className={"rp-pip" + (i < series.wins[s] ? " is-won" : "")} />
            ))}
          </span>
        )}
        <span className="rp-bug-score">{score[s] === null ? "–" : num(score[s] as number)}</span>
      </div>
    );
  };
  const say =
    sides.a.name + " " + (score.a ?? 0) + ", " + sides.b.name + " " + (score.b ?? 0) + (series && series.need > 1 ? ". " + t("hist.rp.series", { a: series.wins.a, b: series.wins.b }) : "");
  return (
    <div className="rp-bug" role="group" aria-label={say}>
      <div className="rp-bug-row">
        {half("a")}
        {half("b")}
      </div>
      {label && (
        <div className="rp-bug-sub" aria-hidden="true">
          {label}
        </div>
      )}
    </div>
  );
}

// three teams or more (team sumo, sumobar, a free for all): one cell a team, four at most (leadingTeams; the lists
// have every team), each with the team's colour at its left edge, its name and its points; the round's label under them
export function TeamsBug({ teams, label, nameOf }: { teams: TeamLook[]; label: string; nameOf(p: ReplayState["players"][number]): { name: string; colour: string } }) {
  // a team of one player (sumobar) is named as its player, as in the lists
  const shown = (x: TeamLook) => (x.players.length === 1 ? nameOf(x.players[0]).name : null);
  const say = teams.map((x) => (shown(x) ?? x.name) + " " + x.score).join(", ");
  return (
    <div className="rp-bug is-many" role="group" aria-label={say}>
      <div className="rp-tb-grid" style={{ "--per": teams.length } as CSSProperties}>
        {teams.map((x) => (
          <div key={x.id} className="rp-tb" style={{ "--side": x.colour } as CSSProperties}>
            <span className="rp-bug-edge" aria-hidden="true" />
            <span className="rp-tb-name" data-tip={x.name}>
              <span className="rp-tb-full">{shown(x) ?? x.name}</span>
              <span className="rp-tb-short" aria-hidden="true">
                {shown(x) ?? x.short}
              </span>
            </span>
            <span className="rp-tb-score">{num(x.score)}</span>
          </div>
        ))}
      </div>
      {label && (
        <div className="rp-bug-sub" aria-hidden="true">
          {label}
        </div>
      )}
    </div>
  );
}

// ---- the feed of kills, bases and plays -----------------------------------------------------------

const FEED_HOLD = 7; // seconds a line stays
const FEED_MAX = 5;

function Name({ who, look }: { who: Who | null | undefined; look: Look }) {
  if (!who) return null;
  const l = look(who);
  return (
    <span className="rp-fd-name" style={{ color: l.colour }}>
      {l.name}
    </span>
  );
}

const PLAY: Partial<Record<ReplayEvent["kind"], { glyph: GlyphName }>> = {
  cut: { glyph: "cut" },
  hole: { glyph: "hole" },
  center: { glyph: "center" }
};

// one side of a feed line: a player, or teams (a side's, or each team's own when there are no sides)
export type FeedRole = { player: Who } | { teams: { name: string; colour: string }[] };

// a feed line, the same for every kind: who, a verb in the past tense, what (a player or a team), the points
export interface FeedLine {
  key: "hist.rp.fd.kill" | "hist.rp.fd.crash" | "hist.rp.fd.holeFor" | "hist.rp.fd.hole" | "hist.rp.fd.cut" | "hist.rp.fd.center" | "hist.rp.fd.centerMiss" | "hist.rp.fd.conquer" | "hist.rp.fd.conquerAny" | "hist.rp.fd.win";
  who: FeedRole | null;
  whom: FeedRole | null;
  points: number | null;
}

// "Pip killed Wren +2", "KST conquered DLT's base +4", "KST won the round +6", "Marlo holed for Kestrel", "Wren crashed"
export function feedLine(e: ReplayEvent, sides: Record<Side, SideLook>): FeedLine {
  const points = e.points !== undefined ? e.points : null;
  const player = (w: Who | null | undefined): FeedRole | null => (w ? { player: w } : null);
  if (e.kind === "conquest" || e.kind === "win") {
    const by = e.team ? sides[e.team] : null;
    // teams without a side (three teams or more): each in its colour
    const who: FeedRole = { teams: by ? [{ name: by.name, colour: by.colour }] : e.teams ?? [{ name: "?", colour: "" }] };
    if (e.kind === "win") return { key: "hist.rp.fd.win", who, whom: null, points };
    const lost = e.lost && e.lost !== e.team ? sides[e.lost] : null;
    return lost ? { key: "hist.rp.fd.conquer", who, whom: { teams: [{ name: lost.name, colour: lost.colour }] }, points } : { key: "hist.rp.fd.conquerAny", who, whom: null, points };
  }
  if (e.kind === "cut") return { key: "hist.rp.fd.cut", who: player(e.actor), whom: player(e.target), points };
  if (e.kind === "hole") {
    // a hole for the teammate who went through it, else a hole of no use
    const through = e.by && e.by.id !== e.actor?.id ? e.by : null;
    return through ? { key: "hist.rp.fd.holeFor", who: player(e.actor), whom: player(through), points } : { key: "hist.rp.fd.hole", who: player(e.actor), whom: null, points };
  }
  if (e.kind === "center") return { key: e.ok === false ? "hist.rp.fd.centerMiss" : "hist.rp.fd.center", who: player(e.actor), whom: null, points };
  // a crash of one's own (a suicide, a teammate's wall, a wall or the rim): the points of a teamkill are the
  // killer's, so the line that names the one who crashed shows none
  if (!e.actor || e.kind === "suicide" || e.kind === "teamkill" || e.kind === "death") return { key: "hist.rp.fd.crash", who: player(e.target), whom: null, points: null };
  return { key: "hist.rp.fd.kill", who: player(e.actor), whom: player(e.target), points };
}

// the points as the line ends with them: "+4"; a loss with its own sign
export const feedPoints = (n: number) => (n < 0 ? num(n) : t("hist.rp.fd.plus", { n: num(n) }));

// a feed line as text (the timeline's marks)
export function feedText(l: FeedLine, look: Look): string {
  const text = (r: FeedRole | null) => (!r ? "" : "player" in r ? look(r.player).name : r.teams.map((x) => x.name).join(", "));
  return t(l.key, { who: text(l.who), whom: text(l.whom) }) + (l.points !== null ? " " + feedPoints(l.points) : "");
}

function Role({ role, look }: { role: FeedRole | null; look: Look }) {
  if (!role) return null;
  if ("player" in role) return <Name who={role.player} look={look} />;
  return (
    <>
      {role.teams.map((x, i) => (
        <span key={i} className="rp-fd-team" style={{ color: x.colour || undefined }}>
          {(i ? ", " : "") + x.name}
        </span>
      ))}
    </>
  );
}

export function Feed({ events, now, sides, look }: { events: ReplayEvent[]; now: number; sides: Record<Side, SideLook>; look: Look }) {
  const shown = events.filter((e) => e.t <= now + 1e-3 && now - e.t < FEED_HOLD).slice(-FEED_MAX).reverse();
  return (
    <ol className="rp-feed" aria-label={t("hist.rp.feedFull")}>
      {shown.map((e) => {
        const age = now - e.t;
        const style = { "--age": String(Math.min(1, Math.max(0, (age - (FEED_HOLD - 1)) / 1))) } as CSSProperties;
        const l = feedLine(e, sides);
        const kind = e.kind === "conquest" ? "base" : PLAY[e.kind] ? "play is-" + e.kind : e.kind;
        return (
          <li key={e.key} className={"rp-fd is-" + kind + (e.ok === false ? " is-miss" : "")} style={style}>
            <span className="rp-fd-say">{tx(l.key, { who: <Role role={l.who} look={look} />, whom: <Role role={l.whom} look={look} /> })}</span>
            {l.points !== null && <span className="rp-fd-pts">{feedPoints(l.points)}</span>}
          </li>
        );
      })}
    </ol>
  );
}

// ---- a side's list ------------------------------------------------------------------------------

// each line from the screen's edge in: the points, the cycle's colour, the name (and the camera on it)
export function Roster({
  look,
  players,
  follow,
  onFollow,
  nameOf,
  head
}: {
  look: SideLook;
  players: ReplayState["players"];
  follow: number | null;
  onFollow(id: number): void;
  nameOf(p: ReplayState["players"][number]): { name: string; colour: string };
  head?: { name: string; score: number }; // three teams or more: the team's name and points over its list
}) {
  // how many of the list ride now (the replay's own alive state: seeks, the next round, a respawn)
  const alive = players.filter((p) => p.alive).length;
  return (
    <section className={"rp-roster is-" + look.side} style={{ "--side": look.colour } as CSSProperties} aria-label={look.name}>
      {head && (
        <p className="rp-rs-team" aria-hidden="true">
          <span className="rp-rs-team-name">{head.name}</span>
          <span className="rp-rs-team-score">{num(head.score)}</span>
        </p>
      )}
      {players.length > 0 && (
        <p className={"rp-rs-alive" + (alive === 0 ? " is-none" : "")} aria-label={t("hist.rp.aliveSay", { n: alive, all: players.length })}>
          <span className="rp-rs-alive-word" aria-hidden="true">
            {t("hist.rp.alive")}
          </span>
          <span className="rp-rs-alive-n" aria-hidden="true">
            {num(alive)}
            <span className="rp-rs-alive-all">/{num(players.length)}</span>
          </span>
        </p>
      )}
      <ol>
        {players.map((p) => {
          const shown = nameOf(p);
          return (
            <li key={p.id}>
              <button type="button" className={"rp-rs" + (p.alive ? "" : " is-out") + (follow === p.id ? " is-cam" : "")} disabled={!p.alive} aria-pressed={follow === p.id} onClick={() => onFollow(p.id)}>
                <span className="rp-rs-score">{num(p.score)}</span>
                <span className="rp-swatch" style={{ background: shown.colour }} aria-hidden="true" />
                <span className="rp-rs-name">{shown.name}</span>
                {follow === p.id && <Glyph name="camera" className="rp-rs-cam" />}
                <span className="vh">{!p.alive ? ", " + t("hist.rp.out") : follow === p.id ? ", " + t("hist.rp.onCam") : ""}</span>
              </button>
            </li>
          );
        })}
      </ol>
    </section>
  );
}

// three teams or more: the teams of one edge stacked, each its own list under its colour; teams of one
// player each (sumobar) in one list, each line in its player's colour
export function TeamRosters({ side, teams, follow, onFollow, nameOf }: { side: Side; teams: TeamLook[]; follow: number | null; onFollow(id: number): void; nameOf(p: ReplayState["players"][number]): { name: string; colour: string } }) {
  if (!teams.length) return null;
  const singles = teams.every((x) => x.players.length <= 1);
  if (singles) {
    // one list; each line the team's points, as the score bar shows them
    const look: SideLook = { side, team: null, name: t("hist.rp.players"), tag: "", colour: "var(--ink-quiet)" };
    const players = teams.flatMap((x) => x.players.map((p) => ({ ...p, score: x.score })));
    return (
      <div className={"rp-rosters is-" + side}>
        <Roster look={look} players={players} follow={follow} onFollow={onFollow} nameOf={nameOf} />
      </div>
    );
  }
  return (
    <div className={"rp-rosters is-" + side}>
      {teams.map((x) => (
        <Roster key={x.id} look={{ side, team: null, name: x.name, tag: "", colour: x.colour }} head={{ name: x.short, score: x.score }} players={x.players} follow={follow} onFollow={onFollow} nameOf={nameOf} />
      ))}
    </div>
  );
}

// ---- the chat -----------------------------------------------------------------------------------

// a colour code's colour, lifted when it would not read on the night ground
function readable(color: string | null): string | undefined {
  if (!color) return undefined;
  const n = parseInt(color.slice(1), 16);
  const lum = (0.2126 * ((n >> 16) & 255) + 0.7152 * ((n >> 8) & 255) + 0.0722 * (n & 255)) / 255;
  return lum < 0.28 ? undefined : color;
}

const TICKER_HOLD = 12; // seconds a closed chat's line stays

export function ChatBox({
  lines,
  speaker,
  state,
  open,
  serial,
  gameTime,
  roundLabel,
  onOpen
}: {
  lines: ChatLine[];
  // the name to show and its side's (or shade's) colour; cycle: the speaker's cycle colour, for a name without codes
  speaker(l: ChatLine, name: string): { name: string; colour: string | null; cycle?: string | null };
  state: "loading" | "ready" | "failed" | "none";
  open: boolean;
  serial: number;
  gameTime: number;
  roundLabel(serial: number): string;
  onOpen(open: boolean): void;
}) {
  const box = useRef<HTMLOListElement>(null);
  const pinned = useRef(true);
  useEffect(() => {
    const el = box.current;
    if (el && pinned.current) el.scrollTop = el.scrollHeight;
  }, [lines.length, open]);
  // closed: the last lines of this round said in the last seconds, over the play
  const shown = open ? lines : lines.filter((l) => l.round === serial && gameTime - l.t < TICKER_HOLD).slice(-5);
  const quiet = state !== "ready" ? (state === "loading" ? t("hist.rv.chatLoading") : state === "failed" ? t("hist.rv.chatFailed") : t("hist.rv.chatNone")) : !lines.length ? t("hist.rv.chatEmpty") : null;
  return (
    <section className={"rp-chat" + (open ? " is-open" : "")} aria-label={t("hist.rv.chat")}>
      {open && (
        <div className="rp-chat-head">
          <h2 className="rp-chat-title">{t("hist.rv.chat")}</h2>
          <button type="button" className="rp-icon-btn is-small" onClick={() => onOpen(false)} aria-label={t("hist.rp.chatClose")} aria-keyshortcuts="C">
            <Glyph name="chat" />
          </button>
        </div>
      )}
      {open && quiet && <p className="rp-quiet">{quiet}</p>}
      <ol
        className="rp-lines"
        ref={box}
        onScroll={(ev) => {
          const el = ev.currentTarget;
          pinned.current = el.scrollHeight - el.scrollTop - el.clientHeight < 24;
        }}
      >
        {shown.map((l, i) => {
          const { name, words } = chatSpeaker(l);
          const team = l.kind === "chat" && (l.scope === 1 || l.scope === 2);
          const key = l.session + ":" + l.clock + ":" + l.text.length + ":" + l.round;
          const head = open && i > 0 && shown[i - 1].round !== l.round ? <li key={key + ":h"} className="rp-ln-round">{roundLabel(l.round)}</li> : null;
          const age = gameTime - l.t;
          const who = name !== null ? speaker(l, stripCodes(name)) : null;
          // no side's colour: the name in its own colour codes, as the game's chat shows it (a device's line keeps them)
          const coded = who && !who.colour && name !== null && name !== stripCodes(name) && who.name === stripCodes(name) ? toRuns(name) : null;
          const nameColour = who ? who.colour ?? who.cycle ?? null : null;
          return [
            head,
            <li
              key={key}
              className={"rp-ln is-" + (l.kind === "chat" ? "chat" : "console") + (team ? " is-team" : "")}
              style={!open ? ({ "--fade": String(Math.max(0, Math.min(1, (age - (TICKER_HOLD - 1.5)) / 1.5))) } as CSSProperties) : undefined}
            >
              {open && <span className="rp-ln-t">{clockText(Math.max(0, l.t))}</span>}
              <span className="rp-ln-text">
                {who && (
                  <span className="rp-ln-name" style={!coded && nameColour ? { color: nameColour } : undefined}>
                    {coded
                      ? coded.map((r, k) => (
                          <span key={k} style={readable(r.color) ? { color: readable(r.color) } : undefined}>
                            {r.text}
                          </span>
                        ))
                      : who.name}
                  </span>
                )}
                {team && <span className="rp-ln-team">{t("hist.rv.team")}</span>}
                {toRuns(words).map((r, k) => (
                  <span key={k} style={l.kind === "chat" && readable(r.color) ? { color: readable(r.color) } : undefined}>
                    {r.text}
                  </span>
                ))}
              </span>
            </li>
          ];
        })}
      </ol>
      {!open && (
        <button type="button" className="rp-chat-open" onClick={() => onOpen(true)} aria-label={t("hist.rp.chatOpen")} aria-keyshortcuts="C">
          <Glyph name="chat" />
          <span className="rp-chat-open-word">{t("hist.rv.chat")}</span>
          <span className="rp-kc">C</span>
        </button>
      )}
    </section>
  );
}

// ---- the timeline -------------------------------------------------------------------------------

export function Timeline({
  length,
  time,
  events,
  marks,
  sides,
  partial,
  look,
  onSeek,
  onDrag,
  clip
}: {
  length: number;
  time: number;
  events: ReplayEvent[];
  marks: boolean;
  sides: Record<Side, SideLook>;
  partial: boolean;
  look: Look;
  onSeek(t: number): void;
  onDrag(t: number | null): void;
  // a clip's window on the track: with `onWindow` its two handles move it (the CLIP panel)
  clip?: { win: ClipWindow; onWindow?(w: ClipWindow, edge: "from" | "to"): void } | null;
}) {
  const bar = useRef<HTMLDivElement>(null);
  const handle = useRef<"from" | "to" | null>(null);
  const dragging = useRef(false);
  const at = (clientX: number) => {
    const box = bar.current?.getBoundingClientRect();
    if (!box || !length) return 0;
    return Math.max(0, Math.min(length, ((clientX - box.left) / box.width) * length));
  };
  const down = (ev: ReactPointerEvent<HTMLDivElement>) => {
    if (!length || ev.button !== 0) return;
    ev.currentTarget.setPointerCapture(ev.pointerId);
    dragging.current = true;
    const to = at(ev.clientX);
    onDrag(to);
    onSeek(to);
  };
  const move = (ev: ReactPointerEvent<HTMLDivElement>) => {
    const box = bar.current?.getBoundingClientRect();
    if (box) bar.current?.style.setProperty("--hover", String(Math.max(0, Math.min(1, (ev.clientX - box.left) / box.width))));
    if (!dragging.current) return;
    const to = at(ev.clientX);
    onDrag(to);
    onSeek(to);
  };
  const up = (ev: ReactPointerEvent<HTMLDivElement>) => {
    if (!dragging.current) return;
    dragging.current = false;
    onSeek(at(ev.clientX));
    onDrag(null);
  };
  const key = (ev: ReactKeyboardEvent<HTMLDivElement>) => {
    if (ev.key === "PageUp") onSeek(Math.min(length, time + 30));
    else if (ev.key === "PageDown") onSeek(Math.max(0, time - 30));
    else return;
    ev.preventDefault();
    ev.stopPropagation();
  };
  const pct = (x: number) => (length ? Math.max(0, Math.min(100, (x / length) * 100)) : 0) + "%";
  // the clip's handles: dragged, or moved with the arrow keys (0.1 s; Shift: 1 s)
  const edit = clip?.onWindow;
  const edgeDown = (edge: "from" | "to") => (ev: ReactPointerEvent<HTMLButtonElement>) => {
    if (ev.button !== 0) return;
    ev.stopPropagation();
    ev.currentTarget.setPointerCapture(ev.pointerId);
    handle.current = edge;
  };
  const edgeMove = (ev: ReactPointerEvent<HTMLButtonElement>) => {
    if (!clip || !edit || !handle.current) return;
    edit(moveEdge(clip.win, handle.current, at(ev.clientX), length), handle.current);
  };
  const edgeUp = () => void (handle.current = null);
  const edgeKey = (edge: "from" | "to") => (ev: ReactKeyboardEvent<HTMLButtonElement>) => {
    if (!clip || !edit) return;
    const by = ev.shiftKey ? 1 : 0.1;
    const d = ev.key === "ArrowLeft" || ev.key === "ArrowDown" ? -by : ev.key === "ArrowRight" || ev.key === "ArrowUp" ? by : 0;
    if (!d) return;
    ev.preventDefault();
    ev.stopPropagation();
    edit(moveEdge(clip.win, edge, clip.win[edge] + d, length), edge);
  };
  const sideColour = (s: Side | null) => (s ? sides[s].colour : "var(--ink-rest)");
  // no side (three teams or more): the killer's own colour as the lists show it; a death without a killer the victim's
  const whoColour = (w: Who | null | undefined) => (w ? look(w).colour : "var(--ink-rest)");
  return (
    <div className={"rp-line" + (partial ? " is-part" : "")}>
      {marks && (
        <ol className="rp-marks" aria-label={t("hist.rp.feedFull")}>
          {events.filter((e) => e.kind !== "win").map((e) => {
            const base = e.kind === "conquest";
            const play = PLAY[e.kind];
            // a kill takes the killer's side, a play its team's; a death without a killer is quiet
            const side = base ? e.team : play ? e.team ?? e.actor?.side ?? null : e.actor?.side ?? null;
            const what = feedText(feedLine(e, sides), look);
            // several teams' points at one moment: the mark in a band of each team's colour
            const bands = base && !side && e.teams && e.teams.length > 1 ? "linear-gradient(90deg, " + e.teams.map((x, i, all) => x.colour + " " + (i * 100) / all.length + "% " + ((i + 1) * 100) / all.length + "%").join(", ") + ")" : null;
            const cls = base ? " is-base" : play ? " is-play is-" + e.kind + (e.ok === false ? " is-miss" : "") : e.kind === "kill" ? " is-kill" : " is-death";
            return (
              <li key={e.key} className={"rp-mark" + cls + (bands ? " is-bands" : "") + (e.t <= time ? " is-past" : "")} style={{ left: pct(e.t), ...(bands ? { "--bands": bands } : {}), "--side": side ? sideColour(side) : base ? e.teams?.[0]?.colour ?? "var(--ink-rest)" : play || e.kind === "kill" ? whoColour(e.actor) : whoColour(e.target) } as CSSProperties}>
                <button type="button" tabIndex={-1} aria-label={t("hist.rp.markAt", { time: clockText(e.t), what })} data-tip={clockText(e.t) + "  " + what} onClick={() => onSeek(Math.max(0, e.t - (base || e.kind === "cut" ? 5 : 4)))}>
                  {base && <Glyph name="base" />}
                  {play && <Glyph name={play.glyph} />}
                </button>
              </li>
            );
          })}
        </ol>
      )}
      <div
        className="rp-track-hit"
        ref={bar}
        role="slider"
        tabIndex={0}
        aria-label={t("hist.rv.timeline")}
        aria-valuemin={0}
        aria-valuemax={Math.round(length)}
        aria-valuenow={Math.round(time)}
        aria-valuetext={t("hist.rv.at", { now: clockText(time), len: clockText(length) })}
        onPointerDown={down}
        onPointerMove={move}
        onPointerUp={up}
        onPointerCancel={() => {
          dragging.current = false;
          onDrag(null);
        }}
        onKeyDown={key}
      >
        <span className="rp-track" />
        <span className="rp-track-done" style={{ width: pct(time) }} />
        <span className="rp-track-hover" aria-hidden="true" />
        <span className="rp-thumb" style={{ left: pct(time) }} />
      </div>
      {clip && length > 0 && (
        <div className={"rp-clipwin" + (edit ? " is-edit" : "")} style={{ left: pct(clip.win.from), width: "calc(" + pct(clip.win.to) + " - " + pct(clip.win.from) + ")" }} aria-hidden={!edit || undefined}>
          {edit &&
            (["from", "to"] as const).map((edge) => (
              <button
                key={edge}
                type="button"
                className={"rp-clipwin-h is-" + edge}
                role="slider"
                aria-label={edge === "from" ? t("clip.start") : t("clip.end")}
                aria-valuemin={0}
                aria-valuemax={Math.round(length)}
                aria-valuenow={Math.round(clip.win[edge])}
                aria-valuetext={clockText(clip.win[edge])}
                onPointerDown={edgeDown(edge)}
                onPointerMove={edgeMove}
                onPointerUp={edgeUp}
                onPointerCancel={edgeUp}
                onKeyDown={edgeKey(edge)}
              />
            ))}
        </div>
      )}
    </div>
  );
}

// ---- the settings ---------------------------------------------------------------------------------

const LAYER_WORDS: [Layer, PlainKey][] = [
  ["bug", "hist.rp.layer.bug"],
  ["feed", "hist.rp.layer.feed"],
  ["lists", "hist.rp.layer.lists"],
  ["chat", "hist.rp.layer.chat"],
  ["marks", "hist.rp.layer.marks"],
  ["tags", "hist.rp.layer.tags"],
  ["arena", "hist.rp.layer.arena"],
  ["hud", "hist.rp.layer.hud"]
];

function Choice<T extends string | number>({ label, value, options, onPick, grid }: { label: string; value: T; options: { v: T; word: string; say?: string }[]; onPick(v: T): void; grid?: boolean }) {
  return (
    <div className={"rp-seg" + (grid ? " is-grid" : "")} role="radiogroup" aria-label={label}>
      {options.map((o) => (
        <button key={String(o.v)} type="button" role="radio" aria-checked={value === o.v} className={"rp-seg-btn" + (value === o.v ? " is-on" : "")} data-tip={o.say} onClick={() => onPick(o.v)}>
          {o.word}
        </button>
      ))}
    </div>
  );
}

const QUALITIES: { v: string; word: PlainKey }[] = [
  { v: "0", word: "settings.opt.auto" },
  { v: "1", word: "settings.opt.low" },
  { v: "2", word: "settings.opt.medium" },
  { v: "3", word: "settings.opt.high" },
  { v: "4", word: "settings.opt.ultra" }
];
const MIRRORS: { v: string; word: PlainKey }[] = [
  { v: "0", word: "settings.opt.off" },
  { v: "1", word: "settings.opt.objects" },
  { v: "2", word: "settings.opt.walls" },
  { v: "10", word: "settings.opt.everything" }
];

// ---- Settings: a menu of rows, each with its value, each opening its page (the way a video player's settings
// menu goes, so it stays short as it grows); a page's first row goes back. Camera and speed are here, not on the
// bar (their keys stay: 1 to 6, - and =)

export type SettingsPage = "main" | "camera" | "speed" | "layers" | "names" | "size" | "graphics" | "keys";

function MenuHead({ title, onBack }: { title: string; onBack(): void }) {
  return (
    <button type="button" className="rp-mhead" onClick={onBack} aria-label={t("hist.rp.set.back") + ": " + title}>
      <Glyph name="chevron-back" />
      <span>{title}</span>
    </button>
  );
}

function MenuRow({ label, value, onOpen }: { label: string; value?: string; onOpen(): void }) {
  return (
    <button type="button" className="rp-mrow" onClick={onOpen}>
      <span className="rp-mrow-l">{label}</span>
      {value !== undefined && <span className="rp-mrow-v">{value}</span>}
      <Glyph name="chevron" className="rp-mrow-go" />
    </button>
  );
}

function MenuPick<T extends string | number>({ label, value, options, onPick }: { label: string; value: T; options: { v: T; word: string; say?: string }[]; onPick(v: T): void }) {
  return (
    <div role="radiogroup" aria-label={label} className="rp-mgroup">
      {options.map((o) => (
        <button key={String(o.v)} type="button" role="radio" aria-checked={value === o.v} className={"rp-mopt" + (value === o.v ? " is-on" : "")} data-tip={o.say} onClick={() => onPick(o.v)}>
          <span className="rp-mopt-mark" aria-hidden="true">
            {value === o.v && <Glyph name="check" />}
          </span>
          <span>{o.word}</span>
        </button>
      ))}
    </div>
  );
}

function MenuSwitch({ label, on, onFlip }: { label: string; on: boolean; onFlip(on: boolean): void }) {
  return (
    <label className="rp-mtog">
      <span className="rp-mtog-l">{label}</span>
      <input type="checkbox" role="switch" checked={on} onChange={(ev) => onFlip(ev.target.checked)} />
      <span className="rp-switch" aria-hidden="true" />
    </label>
  );
}

// the game settings' option words start lower case; a menu row starts with a capital
const capital = (w: string) => w.charAt(0).toUpperCase() + w.slice(1);

function qualityWord(q: string | null): string {
  if (q === null) return "";
  const known = QUALITIES.find((x) => x.v === q);
  return capital(t(known ? known.word : "settings.opt.custom"));
}

function Graphics({ graphics }: { graphics: GraphicsSettings }) {
  const [, redraw] = useState(0);
  const put = (name: string, value: string) => {
    graphics.set(name, value);
    redraw((n) => n + 1);
  };
  const quality = graphics.get("BROWSER_QUALITY");
  const mirror = graphics.get("FLOOR_MIRROR");
  const bloom = graphics.get("BROWSER_BLOOM");
  const qualities = quality === "-1" ? [...QUALITIES, { v: "-1", word: "settings.opt.custom" as PlainKey }] : QUALITIES;
  return (
    <>
      {quality !== null && (
        <>
          <p className="rp-msub">{t("hist.rp.set.quality")}</p>
          <MenuPick label={t("hist.rp.set.quality")} value={quality} options={qualities.map((q) => ({ v: q.v, word: capital(t(q.word)) }))} onPick={(v) => put("BROWSER_QUALITY", v)} />
        </>
      )}
      {mirror !== null && (
        <>
          <p className="rp-msub">{t("hist.rp.set.mirror")}</p>
          <div className="rp-mbody">
            <Choice label={t("hist.rp.set.mirror")} value={MIRRORS.some((m) => m.v === mirror) ? mirror : "10"} options={MIRRORS.map((m) => ({ v: m.v, word: t(m.word) }))} onPick={(v) => put("FLOOR_MIRROR", v)} grid />
          </div>
        </>
      )}
      {bloom !== null && (
        <MenuSwitch
          label={t("hist.rp.set.bloom")}
          on={bloom === "1"}
          onFlip={(on) => {
            // bloom is the quality tier's until changed: then the quality is Custom, as the Settings sheet does it
            if (quality !== null && quality !== "-1") graphics.set("BROWSER_QUALITY", "-1");
            put("BROWSER_BLOOM", on ? "1" : "0");
          }}
        />
      )}
      <p className="rp-msay">{t("hist.rp.set.graphicsSay")}</p>
      {graphics.openAll && (
        <button type="button" className="rp-mrow is-link" onClick={graphics.openAll}>
          <span className="rp-mrow-l">{t("hist.rp.set.allGraphics")}</span>
          <Glyph name="chevron" className="rp-mrow-go" />
        </button>
      )}
    </>
  );
}

export function Settings({
  prefs,
  onChange,
  graphics,
  cam,
  cams,
  onCam,
  speed,
  speeds,
  onSpeed,
  keys,
  ownCam,
  onOwnCam,
  start = "main"
}: {
  prefs: Prefs;
  onChange(next: Prefs): void;
  graphics?: GraphicsSettings | null;
  cam: Cam;
  cams: { v: Cam; word: string; say?: string }[];
  onCam(c: Cam): void;
  speed: number;
  speeds: readonly number[];
  onSpeed(x: number): void;
  keys: [string, PlainKey][];
  // "Use my own camera" (Settings, REPLAYS): the camera on a cycle with the viewer's own camera settings; absent where
  // the client cannot (an older bundle)
  ownCam?: boolean;
  onOwnCam?(on: boolean): void;
  start?: SettingsPage;
}) {
  const [page, setPage] = useState<SettingsPage>(start);
  const set = (patch: Partial<Prefs>) => onChange({ ...prefs, ...patch });
  const home = () => setPage("main");
  const speedWord = (x: number) => (x === 1 ? t("hist.rp.set.normal") : num(Math.round(x * 100) / 100) + "×");
  const layersOn = LAYER_WORDS.filter(([l]) => prefs.layers[l]).length;
  const namesWord = prefs.gameNames ? t("hist.rp.set.namesGame") : prefs.names === "recording" ? t("hist.rp.set.namesRecorded") : t("hist.rp.set.namesMerged");
  const camWord = (cams.find((c) => c.v === cam)?.word ?? "").replace(/^\d+\s+/, "");
  return (
    <div className={"rp-menu" + (page === "keys" ? " is-keys" : "")} role="group" aria-label={t("hist.rp.settings")}>
      {page === "main" && (
        <>
          <MenuRow label={t("hist.rp.set.camNow")} value={camWord} onOpen={() => setPage("camera")} />
          <MenuRow label={t("hist.rv.speed")} value={speedWord(speed)} onOpen={() => setPage("speed")} />
          <MenuRow label={t("hist.rp.set.layers")} value={t("hist.rp.set.onOf", { n: layersOn, m: LAYER_WORDS.length })} onOpen={() => setPage("layers")} />
          <MenuRow label={t("hist.rp.set.names")} value={namesWord} onOpen={() => setPage("names")} />
          <MenuRow label={t("hist.rp.set.size")} value={Math.round(prefs.scale * 100) + "%"} onOpen={() => setPage("size")} />
          {graphics && <MenuRow label={t("hist.rp.set.graphics")} value={qualityWord(graphics.get("BROWSER_QUALITY"))} onOpen={() => setPage("graphics")} />}
          <MenuRow label={t("hist.rp.keys")} value="?" onOpen={() => setPage("keys")} />
        </>
      )}
      {page === "camera" && (
        <>
          <MenuHead title={t("hist.rp.set.camNow")} onBack={home} />
          <MenuPick label={t("hist.rp.set.camNow")} value={cam} options={cams} onPick={onCam} />
          {ownCam !== undefined && onOwnCam && (
            <>
              <MenuSwitch label={t("hist.rp.set.ownCam")} on={ownCam} onFlip={onOwnCam} />
              <p className="rp-msay">{t("hist.rp.set.ownCamSay")}</p>
            </>
          )}
          <p className="rp-msub">{t("hist.rp.set.cam")}</p>
          <div className="rp-mbody">
            <Choice label={t("hist.rp.set.cam")} value={prefs.cam} options={cams.filter((c) => c.v !== "view")} onPick={(c) => set({ cam: c, camSet: true })} grid />
          </div>
        </>
      )}
      {page === "speed" && (
        <>
          <MenuHead title={t("hist.rv.speed")} onBack={home} />
          <MenuPick label={t("hist.rv.speed")} value={speed} options={speeds.map((x) => ({ v: x, word: speedWord(x) }))} onPick={onSpeed} />
        </>
      )}
      {page === "layers" && (
        <>
          <MenuHead title={t("hist.rp.set.layers")} onBack={home} />
          {LAYER_WORDS.map(([layer, label]) => (
            <MenuSwitch key={layer} label={t(label)} on={prefs.layers[layer]} onFlip={(on) => set({ layers: { ...prefs.layers, [layer]: on } })} />
          ))}
        </>
      )}
      {page === "names" && (
        <>
          <MenuHead title={t("hist.rp.set.names")} onBack={home} />
          <MenuSwitch label={t("hist.rp.set.recorded")} on={prefs.names === "recording"} onFlip={(on) => set({ names: on ? "recording" : "merged" })} />
          <MenuSwitch label={t("hist.rp.layer.tags")} on={prefs.layers.tags} onFlip={(on) => set({ layers: { ...prefs.layers, tags: on } })} />
          {prefs.layers.tags && <MenuSwitch label={t("hist.rp.set.hideFollowed")} on={prefs.hideFollowed} onFlip={(on) => set({ hideFollowed: on })} />}
          {prefs.layers.tags && <MenuSwitch label={t("hist.rp.set.gameNames")} on={prefs.gameNames} onFlip={(on) => set({ gameNames: on })} />}
          {prefs.layers.tags && !prefs.gameNames && (
            <>
              <p className="rp-msub">{t("hist.rp.set.tagSize")}</p>
              <div className="rp-mbody">
                <Choice
                  label={t("hist.rp.set.tagSize")}
                  value={prefs.namePx}
                  options={NAME_SIZES.map((v, i) => ({ v: v as number, word: t(i === 0 ? "hist.rp.set.small" : i === 1 ? "hist.rp.set.medium" : "hist.rp.set.large") }))}
                  onPick={(namePx) => set({ namePx })}
                />
              </div>
            </>
          )}
        </>
      )}
      {page === "size" && (
        <>
          <MenuHead title={t("hist.rp.set.size")} onBack={home} />
          <MenuPick label={t("hist.rp.set.size")} value={prefs.scale} options={SCALES.map((v) => ({ v: v as number, word: Math.round(v * 100) + "%" }))} onPick={(scale) => set({ scale })} />
        </>
      )}
      {page === "graphics" && graphics && (
        <>
          <MenuHead title={t("hist.rp.set.graphics")} onBack={home} />
          <Graphics graphics={graphics} />
        </>
      )}
      {page === "keys" && (
        <>
          <MenuHead title={t("hist.rp.keys")} onBack={home} />
          <dl className="rp-keys">
            {keys.map(([k, label]) => (
              <div key={k}>
                <dt>
                  {k.split(/\s{2}|\s(?=\S)/).filter(Boolean).map((x, i) => (
                    <span key={i} className="rp-kc">
                      {x}
                    </span>
                  ))}
                </dt>
                <dd>{t(label)}</dd>
              </div>
            ))}
          </dl>
        </>
      )}
    </div>
  );
}
