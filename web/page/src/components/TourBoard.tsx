// The tournament scoreboard and its two bars (platform/tourBoard.ts says
// which room team is which side, and in what order).
//
// TourScoreboard: the SCORE key's window in a tournament match, in the Scoreboard's place and idiom,
// with no board tabs. Each team is a block (CS2's layout): a header with the side's colour bar, its
// mark, its name, the match score large and the series small, then its players (name, score, kills,
// deaths, ping; a player waiting to respawn faded). For a player their own team is on top; for a
// spectator the seed order holds and the head names the event, the stage and the game.
// TourScoreBug: the spectators' fixed bar at the top centre (never shown to players in the match).
// HomeScoreBar: the home screen's thin bar while an event is live, from the public stream only.
import type { CSSProperties } from "react";
import type { AaPlayer } from "../aa/types";
import type { TallyLine } from "../platform/leaderboards";
import type { BoardBlock, BoardModel, BoardView, FeaturedMatch } from "../platform/tourBoard";
import { liveScore, scoreBug } from "../platform/tourBoard";
import type { TournamentDetail } from "../platform/tournamentTypes";
import { LiveMark, TeamMark } from "./tournaments/parts";
import { Icon } from "./Icons";
import { num, t } from "../i18n";

// the game's 0-15 colour as CSS
function swatch(p: AaPlayer): string {
  const [r, g, b] = p.color.map((c) => Math.round((Math.max(0, Math.min(15, c)) * 255) / 15));
  return `rgb(${r}, ${g}, ${b})`;
}

// a block's colour: the side it plays on in the arena (its first player's cycle: Fortress sides keep
// the game's colours), else the tournament team's; the mark beside it keeps the team's own
const colourOf = (b: BoardBlock): string => (b.players[0] ? swatch(b.players[0]) : b.team?.colour ?? "var(--ink-quiet)");

// LADLE 184  FINAL  GAME 2 OF 3
function Head({ model }: { model: BoardModel }) {
  const { head } = model;
  return (
    <span className="tb-head">
      <span className="tb-event">{head.event}</span>
      <span className="tb-stage">{head.stage}</span>
      {head.game != null && <span className="tb-game">{t("tour.board.game", { n: head.game, of: head.bestOf })}</span>}
    </span>
  );
}

interface ScoreboardProps {
  model: BoardModel;
  view: BoardView;
  tally: ReadonlyMap<string, TallyLine> | null;
  roomName: string;
}

export function TourScoreboard({ model, view, tally, roomName }: ScoreboardProps) {
  const count = model.blocks.reduce((n, b) => n + b.players.length, 0);
  return (
    <section className={"sc tb is-" + view} id="scoreboard" aria-label={t("game.score.label")}>
      <div className="sc-sub tb-sub">
        <Head model={model} />
        <span className="sc-grow" />
        <span className="sc-room">{roomName}</span>
        <span>{t("game.score.players", { n: count })}</span>
      </div>
      <table className="bt tb-table">
        <thead>
          <tr>
            <th scope="col" className="bt-l">{t("game.score.player")}</th>
            <th scope="col">{t("game.score.score")}</th>
            <th scope="col">{t("game.score.kills")}</th>
            <th scope="col">{t("game.score.deaths")}</th>
            <th scope="col">{t("game.score.ping")}</th>
          </tr>
        </thead>
        {model.blocks.map((b) => (
          <tbody key={b.key} className={"tb-team" + (b.mine && view === "player" ? " is-mine" : "")} style={{ "--team": colourOf(b) } as CSSProperties}>
            <tr className="tb-teamhead">
              <td className="tb-who">
                <span className="tb-plate">
                  <i className="tb-bar" aria-hidden="true" />
                  {b.team && <TeamMark team={b.team} size="s" />}
                  <span className="tb-name">{b.name}</span>
                  {b.series != null && (
                    <span className="tb-series" aria-label={t("tour.board.seriesSay", { n: b.series })}>
                      <span className="tb-series-word" aria-hidden="true">{t("tour.board.series")}</span>
                      <span aria-hidden="true">{num(b.series)}</span>
                    </span>
                  )}
                </span>
              </td>
              <td className="bt-num tb-score">{num(b.score)}</td>
              <td colSpan={3} />
            </tr>
            {b.players.map((p) => {
              const line = tally?.get(p.name);
              return (
                <tr key={p.id} className={(p.local && !p.bot ? "is-you" : "") + (p.alive === false ? " is-dead" : "")}>
                  <td className="bt-who">
                    <i className="sc-swatch" style={{ background: swatch(p) }} />
                    <span className="bt-name">{p.name}</span>
                    {(p.local || p.bot) && <span className="bt-mark">{p.bot ? t("game.players.bot") : t("game.players.you")}</span>}
                  </td>
                  <td className="bt-num bt-main">{num(p.score)}</td>
                  <td className="bt-num">{line ? num(line.kills) : "–"}</td>
                  <td className="bt-num">{line ? num(line.deaths) : "–"}</td>
                  <td className="bt-num">{p.ping == null ? "–" : num(p.ping)}</td>
                </tr>
              );
            })}
          </tbody>
        ))}
      </table>
    </section>
  );
}

// one side of a bar: the mark and the name (the room's own team name when it has no side); a phone
// shows the tag in their place
function BarTeam({ b, end }: { b: { name: string; team: BoardBlock["team"] }; end?: boolean }) {
  return (
    <span className={"tb-bug-team" + (end ? " is-end" : "")}>
      {b.team && <TeamMark team={b.team} size="s" />}
      <span className="tb-bug-name">{b.name}</span>
      <span className="tb-bug-tag">{b.team?.tag ?? b.name}</span>
    </span>
  );
}

// TEAM A  series  score | score  series  TEAM B, one line (the event, the stage and the game are the
// scoreboard's: a spectator who watches knows them)
export function TourScoreBug({ model }: { model: BoardModel }) {
  const pair = scoreBug(model);
  if (!pair) return null;
  const [a, b] = pair;
  const say = t("tour.board.bugSay", { a: a.name, b: b.name, sa: a.score, sb: b.score });
  return (
    <div className="tb-bug" id="tour-scorebug" role="status" aria-label={say}>
      <div className="tb-bug-row" aria-hidden="true">
        <span className="tb-bug-side" style={{ "--team": colourOf(a) } as CSSProperties}>
          <BarTeam b={a} />
          {a.series != null && <span className="tb-bug-series">{num(a.series)}</span>}
          <span className="tb-bug-score">{num(a.score)}</span>
        </span>
        <span className="tb-bug-side is-b" style={{ "--team": colourOf(b) } as CSSProperties}>
          <span className="tb-bug-score">{num(b.score)}</span>
          {b.series != null && <span className="tb-bug-series">{num(b.series)}</span>}
          <BarTeam b={b} end />
        </span>
      </div>
    </div>
  );
}

// the home screen's bar while an event is live: LIVE, the event, the stage, the featured match's
// teams with the series (best of 3 and up) and the score of the game on now. A press watches the match where the page can
// (onWatch: straight into the game, the event page one step away), else opens the event; EVENT PAGE at its
// end opens the event
export function HomeScoreBar({ event, featured, onOpen, onWatch }: { event: TournamentDetail; featured: FeaturedMatch; onOpen(): void; onWatch?: (() => void) | null }) {
  const m = featured.match;
  const score = liveScore(m);
  const series = m.bestOf > 1;
  const a = { name: m.a?.name ?? "", team: m.a };
  const b = { name: m.b?.name ?? "", team: m.b };
  const say = t(onWatch ? "tour.bar.sayWatch" : "tour.bar.say", { event: event.name, stage: featured.stage, a: a.name, b: b.name, sa: score?.[0] ?? 0, sb: score?.[1] ?? 0 });
  return (
    <div className="tb-bar-home" id="tour-scorebar">
      <button type="button" className="tb-bar-main" aria-label={say} onClick={onWatch ?? onOpen}>
        <LiveMark tag />
        <span className="tb-bar-event">{event.name}</span>
        <span className="tb-bar-stage">{featured.stage}</span>
        <span className="tb-bar-match" aria-hidden="true">
          <BarTeam b={a} />
          {series && <span className="tb-bug-series">{num(m.seriesA)}</span>}
          <span className="tb-bar-score">{score ? num(score[0]) : "–"}</span>
          <span className="tb-bar-dash">-</span>
          <span className="tb-bar-score">{score ? num(score[1]) : "–"}</span>
          {series && <span className="tb-bug-series">{num(m.seriesB)}</span>}
          <BarTeam b={b} end />
        </span>
        {onWatch && (
          <span className="tb-bar-watch" aria-hidden="true">
            <Icon name="play" className="tb-bar-watch-icon" />
            {t("tour.bar.watch")}
          </span>
        )}
      </button>
      {onWatch && (
        <button type="button" className="tb-bar-page" onClick={onOpen}>
          {t("tour.bar.eventPage")}
        </button>
      )}
    </div>
  );
}
