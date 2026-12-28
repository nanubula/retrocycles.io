// The event's hero: at the left a cyan rule and the spaced kicker,
// the name in white and its number in cyan, very large, the date and time in the visitor's own
// time zone with a countdown, and the acts by state; at the right the key art, bleeding to the
// edge and fading into the ground. A finished event's hero is its champion: the team's mark and
// name across the width in gold, the final's score, the roster.
// The key art is the organiser's upload: a busy in-game moment of the series' last event,
// with player names in it. It is shaded where the text stands over it (is-shot), and cropped to its
// middle (the play is there, not at the edges).
import type { ReactNode } from "react";
import type { Match, TournamentDetail, TournamentSummary } from "../../platform/tournamentTypes";
import { countdown, localDate, localTime, platformAsset, scoreText, utcTime } from "../../platform/tournaments";
import { Icon } from "../Icons";
import { EventName, LiveMark, StateChip, TeamMark, modeWord } from "./parts";
import { t } from "../../i18n";
import { finalMatchOf } from "../../platform/tournamentRules";
import { isSolo } from "../../platform/solo";
import { EventDay } from "./history/EventHistory";

// the art while an event has none of its own: the attract scene's opening frame (public/poster),
// the game's own render
export const FALLBACK_ART = "/poster/scene.webp";

// the platform sends a 1v1 event's kicker in English; its format has a word in every language
function kickerOf(e: TournamentSummary): string {
  return isSolo(e) && e.format?.kind === "single_elimination" ? t("s1.fact.single") : e.kicker;
}

// the event's art (a root-relative upload is the platform API's), else the fallback
export function artOf(e: Pick<TournamentSummary, "keyArtUrl" | "thumbUrl">, thumb = false): string {
  const url = thumb ? e.thumbUrl ?? e.keyArtUrl : e.keyArtUrl;
  return url ? platformAsset(url) : FALLBACK_ART;
}

// the same as a CSS background-image value
export function artCss(e: Pick<TournamentSummary, "keyArtUrl" | "thumbUrl">, thumb = false): string {
  return 'url("' + artOf(e, thumb).replace(/["\\\n]/g, (c) => encodeURIComponent(c)) + '")';
}

interface HeroProps {
  e: TournamentSummary | TournamentDetail;
  now: number;
  acts: ReactNode;
  status?: ReactNode; // a line under the acts: "Your team is checked in."
  quietLive?: boolean; // live in the red word: the screen's live tag is elsewhere (the hub's LIVE NOW card)
  // a live event's page: the match to watch takes the hero (a live event opened on its date)
  live?: LiveNowProps | null;
  due?: boolean; // check-in is open and this visitor has not checked in: the deadline leads, amber in its last 15 minutes
  // a players event's draft under way: its state leads the hero in place of check-in ("Pick 8 of 15")
  draft?: { live: boolean; line: string } | null;
}

export interface LiveNowProps {
  match: Match;
  label: string; // "Round 3", "Final"
}

export function Hero({ e, now, acts, status, quietLive, live, due, draft = null }: HeroProps) {
  const champion = e.state === "finished" && e.champion ? e.champion : null;
  const onNow = !champion && e.state === "live" && live ? live : null;
  return (
    <section className={"tn-hero" + (champion ? " is-champion" : "") + (onNow ? " is-live" : "")} aria-labelledby="tn-hero-title">
      <div className={"tn-art" + (e.keyArtUrl ? " is-shot" : "")} style={{ backgroundImage: artCss(e) }} aria-hidden="true" />
      <div className="tn-hero-text">{champion ? <Champion e={e} /> : onNow ? <LiveNow e={e} live={onNow} /> : <Upcoming e={e} now={now} quietLive={quietLive} due={due} draft={draft} />}</div>
      <div className="tn-acts">{acts}</div>
      {status && (
        <p className="tn-hero-status" role="status">
          {status}
        </p>
      )}
    </section>
  );
}

// A live event: the two teams and the running score are the headline, the event's name the line over them,
// and the screen's one red tag stands here. The date is gone: it is now.
function LiveNow({ e, live }: { e: TournamentSummary; live: LiveNowProps }) {
  const m = live.match;
  const g = m.games.length ? m.games[m.games.length - 1] : null;
  const side = (team: Match["a"], other: boolean) => (
    <span className={"tn-duel-side" + (other ? " is-b" : "")}>
      <TeamMark team={team} size="xl" />
      <span className="tn-duel-name">{team?.name ?? ""}</span>
    </span>
  );
  return (
    <>
      <p className="tn-kicker">
        <span className="tn-rule" aria-hidden="true" />
        <span className="tn-kicker-text">
          <EventName e={e} />
        </span>
        <LiveMark tag />
      </p>
      <h1 className="tn-duel" id="tn-hero-title">
        {side(m.a, false)}
        <span className="tn-duel-score">{g ? scoreText(g.scoreA, g.scoreB) : t("tour.ym.versus")}</span>
        {side(m.b, true)}
      </h1>
      <p className="tn-when is-small">
        <span className="tn-when-item">{live.label}</span>
        <span className="tn-when-sep" aria-hidden="true" />
        <span className="tn-when-item">{t("tour.hero.firstTo", { n: m.scoreLimit })}</span>
        {m.bestOf > 1 && (
          <>
            <span className="tn-when-sep" aria-hidden="true" />
            <span className="tn-when-item">{t("tour.hero.series", { a: m.seriesA, b: m.seriesB })}</span>
          </>
        )}
      </p>
    </>
  );
}

function Upcoming({ e, now, quietLive, due, draft = null }: { e: TournamentSummary; now: number; quietLive?: boolean; due?: boolean; draft?: HeroProps["draft"] }) {
  if (draft)
    return (
      <>
        <p className="tn-kicker">
          <span className="tn-rule" aria-hidden="true" />
          <span className="tn-kicker-text">{kickerOf(e)}</span>
          {draft.live ? <LiveMark tag text={t("f4a.chip.draftLive")} /> : <span className="tn-chip">{t("f4a.chip.draftPaused")}</span>}
        </p>
        <h1 className="tn-title" id="tn-hero-title">
          <EventName e={e} />
        </h1>
        <p className="tn-when">
          <span className="tn-when-item">
            <Icon name="clock" className="tn-when-icon" />
            {localTime(e.startsAt)}
            <span className="tn-when-utc">{utcTime(e.startsAt)}</span>
          </span>
          <span className="tn-when-sep" aria-hidden="true" />
          <span className="tn-when-item tn-when-left">
            <span className="tn-when-key">{t("f4a.cell.draft")}</span>
            <span className="tn-when-count">{draft.line}</span>
          </span>
        </p>
      </>
    );
  const closing = e.state === "check_in";
  const left = e.state === "live" || e.state === "finished" || e.state === "cancelled" ? null : countdown(closing ? e.checkInClosesAt : e.startsAt, now);
  // the deadline of a visitor who still has to check in: it leads the line, and is amber in its last 15 minutes
  if (due && closing && left) {
    const urgent = e.checkInClosesAt * 1000 - now <= 15 * 60000;
    return (
      <>
        <p className="tn-kicker">
          <span className="tn-rule" aria-hidden="true" />
          <span className="tn-kicker-text">{kickerOf(e)}</span>
          <StateChip state={e.state} startsAt={e.startsAt} />
        </p>
        <h1 className="tn-title" id="tn-hero-title">
          <EventName e={e} />
        </h1>
        <p className={"tn-deadline" + (urgent ? " is-urgent" : "")} role="timer">
          <span className="tn-when-key">{urgent ? t("tour.hero.checkInNow") : t("tour.hero.checkInCloses")}</span>
          <span className="tn-deadline-count">{left}</span>
          <span className="tn-deadline-start">
            {t("tour.hero.startsAt", { time: localTime(e.startsAt) })}
            <span className="tn-when-utc">{utcTime(e.startsAt)}</span>
          </span>
        </p>
      </>
    );
  }
  return (
    <>
      <p className="tn-kicker">
        <span className="tn-rule" aria-hidden="true" />
        <span className="tn-kicker-text">{kickerOf(e)}</span>
        <StateChip state={e.state} quiet={quietLive} startsAt={e.startsAt} />
      </p>
      <h1 className="tn-title" id="tn-hero-title">
        <EventName e={e} />
      </h1>
      <p className="tn-when">
        <span className="tn-when-item">
          <Icon name="calendar" className="tn-when-icon" />
          {localDate(e.startsAt)}
        </span>
        <span className="tn-when-sep" aria-hidden="true" />
        <span className="tn-when-item">
          <Icon name="clock" className="tn-when-icon" />
          {localTime(e.startsAt)}
          <span className="tn-when-utc">{utcTime(e.startsAt)}</span>
        </span>
        {left && (
          <>
            <span className="tn-when-sep" aria-hidden="true" />
            <span className="tn-when-item tn-when-left">
              <span className="tn-when-key">{closing ? t("tour.hero.checkInCloses") : t("tour.hero.startsIn")}</span>
              <span className="tn-when-count">{left}</span>
            </span>
          </>
        )}
      </p>
    </>
  );
}

function Champion({ e }: { e: TournamentSummary | TournamentDetail }) {
  const c = e.champion!;
  const detail = "teams" in e ? e : null;
  const team = detail?.teams.find((x) => x.id === c.id) ?? null;
  const last = detail ? finalMatchOf(detail) : null;
  const fin = last && last.state === "done" && last.winner ? last : null;
  const other = fin ? (fin.winner === "a" ? fin.b : fin.a) : null;
  const series = fin ? (fin.winner === "a" ? [fin.seriesA, fin.seriesB] : [fin.seriesB, fin.seriesA]) : null;
  // each game of the final, the champion's score first (a game they lost dimmed)
  const games = fin ? fin.games.filter((g) => g.state === "done").map((g) => (fin.winner === "a" ? [g.scoreA, g.scoreB] : [g.scoreB, g.scoreA])) : [];
  return (
    <>
      <p className="tn-kicker">
        <span className="tn-rule is-gold" aria-hidden="true" />
        <Icon name="crown" className="tn-crown" />
        <span className="tn-kicker-text">{t(isSolo(e) ? "s1.hero.champion" : "tour.hero.champions", { name: e.name })}</span>
      </p>
      <div className="tn-champ">
        <TeamMark team={c} size="xl" />
        <h1 className="tn-champ-name" id="tn-hero-title">
          {c.name}
        </h1>
      </div>
      <p className="tn-when">
        {series && other ? (
          <span className="tn-when-item tn-champ-score">
            <span className="tn-when-key">{t("tour.hero.final")}</span>
            <span className="tn-when-count">{scoreText(series[0], series[1])}</span>
            <span>{t("tour.hero.versus", { name: other.name })}</span>
          </span>
        ) : (
          e.finalScore && <span className="tn-when-item tn-when-count">{e.finalScore}</span>
        )}
        <span className="tn-when-sep" aria-hidden="true" />
        <span className="tn-when-item">
          <Icon name="calendar" className="tn-when-icon" />
          {detail?.history ? <EventDay e={detail} /> : localDate(e.startsAt)}
        </span>
        <span className="tn-when-sep" aria-hidden="true" />
        <span className="tn-when-item">{modeWord(e.mode)}</span>
      </p>
      {games.length > 1 && (
        <ol className="tn-champ-games">
          {games.map(([x, y], i) => (
            <li key={i} className={x > y ? "is-won" : "is-lost"}>
              <span className="tn-when-key">{t("tour.win.game", { n: i + 1 })}</span>
              <span className="tn-champ-game">{scoreText(x, y)}</span>
            </li>
          ))}
        </ol>
      )}
      {team && !isSolo(e) && (
        <ul className="tn-champ-roster" aria-label={t("tour.teams.roster")}>
          {team.roster.map((r) => (
            <li key={r.id}>{r.name}</li>
          ))}
        </ul>
      )}
    </>
  );
}
