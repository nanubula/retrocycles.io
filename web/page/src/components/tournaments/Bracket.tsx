// The tournament pages' play: the hub's bracket (the round robin's places, joined to the
// final's box and the champion's), the standings table, the schedule's match cards, and the
// final as bracket boxes (two rows each; the winner's row bright with a gold bar at its left
// edge, the loser's dimmed, the series score at the right). A tie for the final shows on the
// standings' rows, and its playoff as a box before the final.
import type { Match, MatchRoom, Stage, Team, TeamRef, TournamentDetail } from "../../platform/tournamentTypes";
import { closedUnplayed, finalMatchOf, isGamesMatch, isPlayoff, playoffOf, placeMarks, playoffTeams, tieNotes, type PlaceMark, type TieNote } from "../../platform/tournamentRules";
import type { PlainKey } from "../../i18n";
import { closedWord, localClock, scoreText } from "../../platform/tournaments";
import { Icon } from "../Icons";
import { LiveMark, TeamMark } from "./parts";
import { KoBox } from "./history/Knockout";
import { createContext, useContext } from "react";
import { etaLines } from "../../platform/matchDay";
import { replaySet } from "./history/EventHistory";
import { num, t } from "../../i18n";

const MIN_ROWS = 4;
const MAX_ROWS = 8;

export function roundRobinOf(e: TournamentDetail): Stage | null {
  return e.stages.find((s) => s.kind === "round_robin") ?? null;
}

export function finalOf(e: TournamentDetail): Match | null {
  return finalMatchOf(e);
}

// a placeholder side ("1st in round robin") in the page's words, where it is one we know
function placeholder(text: string | null): string {
  if (text === "1st in round robin") return t("tour.bracket.first");
  if (text === "2nd in round robin") return t("tour.bracket.second");
  if (text === "Playoff winner") return t("tour.bracket.playoffWinner");
  return text ?? t("tour.bracket.tbd");
}

// ---- the hub's bracket -------------------------------------------------------------------------

export function MiniBracket({ e }: { e: TournamentDetail }) {
  const rr = roundRobinOf(e);
  const fin = finalOf(e);
  const byId = new Map(e.teams.map((x) => [x.id, x]));
  const standings = rr?.standings?.length ? [...rr.standings].sort((a, b) => a.rank - b.rank) : null;
  const placed = rr ? placeMarks(rr) : new Map<string, PlaceMark>();
  const rows: { team: TeamRef | null; rank: number | null; wl: string | null; q: boolean }[] = standings
    ? standings.map((s) => ({ team: byId.get(s.teamId) ?? null, rank: s.rank, wl: num(s.won) + "–" + num(s.lost), q: placed.get(s.teamId) === "in" }))
    : e.teams.filter((x) => !x.waiting).map((x) => ({ team: x, rank: null, wl: null, q: false }));
  while (rows.length < MIN_ROWS) rows.push({ team: null, rank: null, wl: null, q: false });
  const shown = rows.slice(0, MAX_ROWS);
  const champion = e.state === "finished" ? e.champion : null;
  return (
    <div className="tn-mb" role="group" aria-label={t("tour.hub.bracket")}>
      <span className="tn-col-head">{t("tour.stage.roundRobin")}<span className="vh">: </span></span>
      <span className="tn-col-head tn-mb-c2">{t("tour.bracket.finalBo", { n: fin?.bestOf ?? 3 })}<span className="vh">: </span></span>
      <span className="tn-col-head tn-mb-c3">{t("tour.bracket.champion")}<span className="vh">: </span></span>

      <ol className="tn-mb-rows">
        {shown.map((r, i) => (
          <li key={r.team?.id ?? "open" + i} className={"tn-mb-row" + (r.team ? "" : " is-open") + (r.q ? " is-q" : "")}>
            <span className="tn-mb-rank">{r.rank ?? (r.team ? "" : "")}</span>
            {r.rank !== null && <span className="vh">. </span>}
            <TeamMark team={r.team} size="s" />
            <span className="tn-mb-name">{r.team ? r.team.name : t("tour.bracket.open")}</span>
            {r.wl && <span className="vh">, </span>}
            {r.wl && <span className="tn-mb-wl">{r.wl}</span>}
          </li>
        ))}
      </ol>

      <div className="tn-mb-gap" aria-hidden="true">
        <span className="tn-mb-join" />
        <span className="tn-mb-feed" />
      </div>
      <div className="tn-mb-final">{fin ? <Box m={fin} /> : <EmptyBox />}</div>
      <div className="tn-mb-gap tn-mb-gap2" aria-hidden="true">
        <span className="tn-mb-feed" />
      </div>
      <div className={"tn-mb-champ" + (champion ? " is-won" : "")}>
        <Icon name="crown" className="tn-crown" />
        <TeamMark team={champion} size="s" />
        <span className="tn-mb-name">{champion ? champion.name : "—"}</span>
      </div>
    </div>
  );
}

function EmptyBox() {
  return (
    <div className="tn-box">
      <div className="tn-box-row is-tbd">
        <TeamMark team={null} size="s" />
        <span className="tn-box-name">{t("tour.bracket.first")}</span>
      </div>
      <div className="tn-box-row is-tbd">
        <TeamMark team={null} size="s" />
        <span className="tn-box-name">{t("tour.bracket.second")}</span>
      </div>
    </div>
  );
}

// a match's box: two rows, the series score at the right
export function Box({ m }: { m: Match }) {
  const done = m.state === "done" || m.state === "forfeit" || m.state === "walkover";
  const side = (s: "a" | "b") => {
    const team = s === "a" ? m.a : m.b;
    const won = done && m.winner === s;
    const lost = done && m.winner !== null && m.winner !== s;
    const g = m.games[m.games.length - 1];
    // a series: the games won; one match (the playoff): its score
    const series = m.bestOf > 1 || !g ? (s === "a" ? m.seriesA : m.seriesB) : s === "a" ? g.scoreA : g.scoreB;
    return (
      <div className={"tn-box-row" + (won ? " is-win" : "") + (lost ? " is-lose" : "") + (team ? "" : " is-tbd")}>
        <TeamMark team={team} size="s" />
        <span className="tn-box-name">{team ? team.name : placeholder(s === "a" ? m.placeholderA : m.placeholderB)}</span>
        {/* a screen reader hears "Copper Voles: 2." and not "Copper Voles2" */}
        {team && (done || m.state === "live") && <span className="vh">: </span>}
        <span className="tn-box-score">{team && (done || m.state === "live") ? num(series) : ""}</span>
        <span className="vh">. </span>
      </div>
    );
  };
  return (
    <div className={"tn-box" + (m.state === "live" ? " is-live" : "")}>
      {side("a")}
      {side("b")}
    </div>
  );
}

// ---- the round robin ---------------------------------------------------------------------------

// a tied team's note on its row
const TIE: Record<TieNote, PlainKey> = { advanced: "tour.tie.advanced", playoff: "tour.tie.playoff", out: "tour.tie.out", tied: "tour.tie.tied" };

// matches: the event's (a playoff can be in a stage of its own)
// past: an archive event: no tie notes (the tie rule is today's, not the archive's)
// mine: the visitor's own team, marked on its row
// The table is as wide as its columns, not the page's width (the names were far from their numbers):
// rank, team, then P W L and PF PA +/- in two groups of tabular figures; a line under the last final place
export function StandingsTable({ stage, teams, matches, past, mine = null }: { stage: Stage; teams: Team[]; matches?: Match[]; past?: boolean; mine?: string | null }) {
  const byId = new Map(teams.map((x) => [x.id, x]));
  const rows = [...(stage.standings ?? [])].sort((a, b) => a.rank - b.rank);
  if (!rows.length) return <p className="tn-say">{t("tour.rr.noTable")}</p>;
  const placed = placeMarks(stage);
  const places = rows.filter((r) => r.qualifies).length;
  const ties = past ? new Map<string, TieNote>() : tieNotes(stage, matches);
  // an archive that knows only who won: no columns of zeros
  const points = !past || rows.some((r) => r.pointsFor || r.pointsAgainst);
  // the last place that plays the final (none when every team goes on)
  const cut = places > 0 && places < rows.length ? rows[places - 1].teamId : null;
  return (
    <table className="tn-table is-standings">
      <caption className="vh">{t("tour.rr.standings")}</caption>
      <thead>
        <tr>
          <th scope="col" className="tn-num-col">#</th>
          <th scope="col" className="tn-team-col">{t("tour.rr.team")}</th>
          <th scope="col" className="tn-num-col"><abbr data-tip={t("tour.rr.playedLong")}>{t("tour.rr.played")}</abbr></th>
          <th scope="col" className="tn-num-col"><abbr data-tip={t("tour.rr.wonLong")}>{t("tour.rr.won")}</abbr></th>
          <th scope="col" className="tn-num-col"><abbr data-tip={t("tour.rr.lostLong")}>{t("tour.rr.lost")}</abbr></th>
          {points && (
            <>
              <th scope="col" className="tn-num-col tn-wide tn-group"><abbr data-tip={t("tour.rr.forLong")}>{t("tour.rr.for")}</abbr></th>
              <th scope="col" className="tn-num-col tn-wide"><abbr data-tip={t("tour.rr.againstLong")}>{t("tour.rr.against")}</abbr></th>
              <th scope="col" className="tn-num-col"><abbr data-tip={t("tour.rr.diffLong")}>+/-</abbr></th>
            </>
          )}
        </tr>
      </thead>
      <tbody>
        {rows.map((r) => {
          const team = byId.get(r.teamId);
          const tie = ties.get(r.teamId);
          const mark = tie && tie !== "advanced" ? null : placed.get(r.teamId) ?? null;
          const q = mark === "in";
          return (
            <tr key={r.teamId} className={(q ? "is-q" : "") + (tie ? " is-tie" : "") + (r.teamId === mine ? " is-mine" : "") + (r.teamId === cut ? " is-cut" : "")}>
              <td className="tn-num-col tn-rank">{num(r.rank)}</td>
              <th scope="row" className="tn-team-col">
                <span className="tn-team-cell">
                  <TeamMark team={team ?? null} size="s" />
                  <span className="tn-team-name">{team?.name ?? "?"}</span>
                  {r.teamId === mine && <span className="tn-mine">{t("tour.rr.yours")}</span>}
                  {tie ? (
                    <span className={"tn-tie is-" + tie}>{t(TIE[tie])}</span>
                  ) : q ? (
                    <span className="tn-q">{t("tour.rr.qualifies")}</span>
                  ) : (
                    mark === "now" && (
                      <span className="tn-q is-now" data-tip={t("tour.rr.topNowLong")}>
                        {t("tour.rr.topNow", { n: places })}
                      </span>
                    )
                  )}
                </span>
              </th>
              <td className="tn-num-col">{num(r.played)}</td>
              <td className="tn-num-col tn-strong">{num(r.won)}</td>
              <td className="tn-num-col">{num(r.lost)}</td>
              {points && (
                <>
                  <td className="tn-num-col tn-wide tn-group">{num(r.pointsFor)}</td>
                  <td className="tn-num-col tn-wide">{num(r.pointsAgainst)}</td>
                  <td className="tn-num-col tn-diff">{(r.diff > 0 ? "+" : r.diff < 0 ? "−" : "") + num(Math.abs(r.diff))}</td>
                </>
              )}
            </tr>
          );
        })}
      </tbody>
    </table>
  );
}

// the tie in a sentence under the standings: who went on, who plays the playoff, or the organiser's
// call (an older platform sends tieBreakNeeded alone: its own sentence)
export function TieLine({ stage, teams, matches }: { stage: Stage; teams: Team[]; matches: Match[] }) {
  const tb = stage.tieBreak;
  if (!tb) return stage.tieBreakNeeded ? <p className="tn-note">{t("tour.rr.tieBreak")}</p> : null;
  const name = (id: string | null | undefined) => teams.find((x) => x.id === id)?.name ?? "?";
  const went = tb.autoAdvancedId ? t("tour.tie.advancedSay", { team: name(tb.autoAdvancedId) }) + " " : "";
  if (tb.needsOrganiser) return <p className="tn-note is-tie">{went + t("tour.tie.organiser")}</p>;
  const pair = playoffTeams(stage, matches);
  const m = tb.playoffMatchId ? matches.find((x) => x.id === tb.playoffMatchId) : null;
  const playoff = pair.length === 2 ? t("tour.tie.playoffSay", { a: name(pair[0]), b: name(pair[1]), limit: m?.scoreLimit ?? 100 }) : "";
  if (!went && !playoff) return null;
  return <p className="tn-note is-tie">{went + playoff}</p>;
}

// the schedule, round by round (the playoff after the rounds, under its own head)
// onMatch (a finished event): a card opens its match; replays: the matches with a recording
// e: the event (a card says what its match waits for, and the estimate of its start)
export function Schedule({ stage, onMatch, replays, e }: { stage: Stage; onMatch?(m: Match): void; replays?: ReadonlySet<string>; e?: TournamentDetail }) {
  const rounds = new Map<number, Match[]>();
  const playoff = stage.matches.filter(isPlayoff);
  for (const m of stage.matches) if (!isPlayoff(m)) rounds.set(m.round, [...(rounds.get(m.round) ?? []), m]);
  if (!rounds.size && !playoff.length) return <p className="tn-say">{t("tour.rr.noSchedule")}</p>;
  const groups: [number | "playoff", Match[]][] = [...rounds.entries()];
  if (playoff.length) groups.push(["playoff", playoff]);
  return (
    <div className="tn-schedule">
      {groups.map(([round, list]) => (
        <section key={round} className={"tn-round" + (round === "playoff" ? " is-playoff" : "")} aria-label={round === "playoff" ? t("tour.stage.playoff") : list[0].label}>
          <h4 className="tn-round-head">
            <span>{round === "playoff" ? t("tour.stage.playoff") : t("tour.rr.round", { n: round })}</span>
            {list[0].startsAt && <span className="tn-round-time">{localClock(list[0].startsAt)}</span>}
          </h4>
          <div className="tn-cards">
            {list.map((m) => (
              <MatchCard key={m.id} m={m} onOpen={onMatch} replay={replays?.has(m.id)} e={e} />
            ))}
          </div>
        </section>
      ))}
    </div>
  );
}

// WATCH LIVE: the Tournaments page gives its live matches' cards, the hub's LIVE NOW
// and a match's page a way to watch (App connects as a spectator); null: no way (a review, no platform)
// (mine: the visitor's own match, whose main act is GO TO MATCH)
export const WatchLive = createContext<{ watch(m: Match): void; can(m: Match): boolean; mine(m: Match): boolean } | null>(null);

// solid: the screen's main act (a live event's hero); full: the hero's size, not its main act; else a small line button
// beside its match
export function WatchButton({ m, wide = false, solid = false, full = false }: { m: Match; wide?: boolean; solid?: boolean; full?: boolean }) {
  const w = useContext(WatchLive);
  if (!w || !w.can(m)) return null;
  return (
    <button type="button" className={(solid ? "tn-btn is-solid tn-watch" : full ? "tn-btn is-line tn-watch" : "tn-btn is-line is-small tn-watch") + (wide ? " is-wide" : "")} onClick={() => w.watch(m)}>
      <Icon name="play" className="tn-btn-icon" />
      {t("tour.watch.act")}
    </button>
  );
}

// a match on now (ready or live): its main and backup rooms, the active one marked
function CardRooms({ m }: { m: Match }) {
  if (m.state !== "ready" && m.state !== "live") return null;
  const rooms: [MatchRoom, "main" | "backup"][] = [];
  if (m.mainRoom) rooms.push([m.mainRoom, "main"]);
  if (m.backupRoom) rooms.push([m.backupRoom, "backup"]);
  if (!rooms.length) return null;
  const active = m.activeRoom === "backup" && m.backupRoom ? "backup" : "main";
  return (
    <ul className="tn-card-rooms" aria-label={t("tour.ym.label")}>
      {rooms.map(([r, kind]) => (
        <li key={kind} className={"tn-card-room" + (kind === active ? " is-active" : "") + (r.live ? "" : " is-down")}>
          <span className="tn-card-room-kind">{t(kind === "main" ? "tour.match.roomMain" : "tour.match.roomBackup")}</span>
          <span className="tn-card-room-name">{r.name}</span>
          {kind === active && <span className="vh">{t("tour.match.roomActive")}</span>}
          {!r.live && <span className="vh">{t("tour.match.roomDown")}</span>}
        </li>
      ))}
    </ul>
  );
}

// a match as a schedule card: the state at the left, the two teams and the score, the format below;
// on match day the rooms under them, and a game the room stopped early ("Interrupted at 64 – 52")
export function MatchCard({ m, onOpen, replay, e }: { m: Match; onOpen?(m: Match): void; replay?: boolean; e?: TournamentDetail }) {
  // a scheduled match on match day: what it waits for, and the estimate in the state's slot
  const eta = e ? etaLines(e, m, Date.now()) : [];
  const etaWhen = eta.find((l) => l.key === "tour.eta.min" || l.key === "tour.eta.soon" || l.key === "tour.eta.at");
  const etaWait = eta.find((l) => l.key.startsWith("tour.eta.wait"));
  const game = m.games[m.games.length - 1];
  const done = m.state === "done";
  const live = m.state === "live";
  // a bye, a walkover, a forfeit: closed with no game, so no score and no format (and never "To be decided")
  const closed = closedUnplayed(m) ? closedWord(m) : null;
  const ended = done || (!!closed && !!m.winner);
  // a series, or one game the archive knows only the winner of: the games won
  const scoreA = m.bestOf > 1 || !game ? m.seriesA : game.scoreA;
  const scoreB = m.bestOf > 1 || !game ? m.seriesB : game.scoreB;
  const side = (s: "a" | "b") => {
    const team = s === "a" ? m.a : m.b;
    return (
      <span className={"tn-card-side is-" + s + (ended && m.winner === s ? " is-win" : "") + (ended && m.winner && m.winner !== s ? " is-lose" : "")}>
        <TeamMark team={team} size="s" />
        <span className="tn-card-name">{team ? team.name : placeholder(s === "a" ? m.placeholderA : m.placeholderB)}</span>
      </span>
    );
  };
  const cut = m.interrupted && (live || m.state === "ready") ? m.interrupted : null;
  // a series: each game's exact score on hover (and for a screen reader), e.g. "Game 1: 100 – 62, Game 2: 104 – 80"
  const gameScores = m.bestOf > 1 ? m.games.filter((g) => g.state === "done" || g.state === "live").map((g) => t("f4a.match.gameScore", { n: g.n, score: scoreText(g.scoreA, g.scoreB) })).join(", ") : "";
  return (
    <article className={"tn-card" + (live ? " is-live" : "") + (done ? " is-done" : "") + (m.state === "ready" ? " is-ready" : "")} aria-label={(m.a?.name ?? "?") + " – " + (m.b?.name ?? "?")}>
      <span className="tn-card-state">
        {live ? (
          <LiveMark text={m.bestOf > 1 && game ? t("tour.match.gameN", { n: game.n }) : undefined} />
        ) : closed ? (
          closed
        ) : done ? (
          t("tour.match.done")
        ) : m.state === "ready" ? (
          t("tour.chip.ready")
        ) : etaWhen ? (
          etaWhen.key === "tour.eta.min" ? t("tour.eta.cardIn", { n: Number(etaWhen.vars.n) }) : etaWhen.key === "tour.eta.soon" ? t("tour.eta.cardNext") : localClock(Number(etaWhen.vars.at))
        ) : m.startsAt ? (
          localClock(m.startsAt)
        ) : (
          t("tour.bracket.tbd")
        )}
      </span>
      {side("a")}
      <span className="tn-card-score" data-tip={gameScores || undefined}>
        {closed ? "" : scoreA !== undefined && (done || live) ? scoreText(scoreA, scoreB ?? 0) : t("tour.match.vs")}
        {gameScores && <span className="vh">{" (" + gameScores + ")"}</span>}
      </span>
      {side("b")}
      <span className="tn-card-foot">{closed ? "" : m.bestOf > 1 ? (isGamesMatch(m) ? t("f4a.match.games", { n: m.bestOf, limit: m.scoreLimit }) : t("tour.match.bestOf", { n: m.bestOf, limit: m.scoreLimit })) : isPlayoff(m) ? t("tour.match.playoffTo", { limit: m.scoreLimit }) : m.label.toLowerCase() === "swiss" ? t("hist.match.swissTo", { limit: m.scoreLimit }) : t("tour.match.to", { limit: m.scoreLimit })}</span>
      {etaWait && <p className="tn-card-wait">{t("tour.eta.cardAfter", { a: String(etaWait.vars.a), b: String(etaWait.vars.b) })}</p>}
      {cut && <p className="tn-card-cut">{t("tour.match.interrupted", { a: cut.scoreA, b: cut.scoreB })}</p>}
      <CardRooms m={m} />
      {live && (
        <div className="tn-card-watch">
          <WatchButton m={m} />
        </div>
      )}
      {replay && (
        <span className="tn-card-rep">
          <Icon name="play" className="ko-rep-icon" />
          {t("hist.replay")}
        </span>
      )}
      {/* the whole card opens the match (a button over it: an article holds no button) */}
      {onOpen && <button type="button" className="tn-card-open" aria-label={t("hist.match.open", { a: m.a?.name ?? "?", b: m.b?.name ?? "?" })} onClick={() => onOpen(m)} />}
    </article>
  );
}

// ---- the final ---------------------------------------------------------------------------------

// the playoff for the last final place: one box, 1 match to 100, its winner to the final
export function PlayoffBox({ m }: { m: Match }) {
  return (
    <div className="tn-playoff">
      <span className="tn-col-head">{t("tour.match.playoffTo", { limit: m.scoreLimit })}</span>
      <Box m={m} />
      <p className="tn-hint">
        {m.state === "live" ? <LiveMark /> : m.state !== "done" && m.startsAt ? <span className="tn-playoff-time">{localClock(m.startsAt)}</span> : null}
        {t("tour.playoff.feeds")}
      </p>
    </div>
  );
}

// the final; a playoff before it (in any stage) as its own box above
export function FinalStage({ stage, e, onMatch }: { stage: Stage; e: TournamentDetail; onMatch?(m: Match): void }) {
  const m = stage.matches.find((x) => !isPlayoff(x)) ?? stage.matches[0];
  if (!m) return <p className="tn-say">{t("tour.rr.noSchedule")}</p>;
  const champion = e.state === "finished" ? e.champion : m.state === "done" && m.winner ? (m.winner === "a" ? m.a : m.b) : null;
  const playoff = playoffOf(e);
  return (
    <>
      {playoff && <PlayoffBox m={playoff} />}
      <div className="tn-final">
        <div className="tn-final-col">
          <span className="tn-col-head">
            {stage.name.toUpperCase() === "FINAL" ? t("tour.stage.final") : stage.name}
            <span className="tn-col-sub">{isGamesMatch(m) ? t("f4a.match.games", { n: m.bestOf, limit: m.scoreLimit }) : t("tour.match.bestOf", { n: m.bestOf, limit: m.scoreLimit })}</span>
          </span>
          {onMatch ? <KoBox m={m} replay={replaySet(e).has(m.id)} onOpen={onMatch} /> : <Box m={m} />}
          {m.startsAt && m.state !== "done" && <p className="tn-say">{localClock(m.startsAt)}</p>}
        </div>
        <div className="tn-final-link" aria-hidden="true" />
        <div className="tn-final-col">
          <span className="tn-col-head">{t("tour.bracket.champion")}</span>
          <div className={"tn-box tn-box-champ" + (champion ? " is-won" : "")}>
            <div className={"tn-box-row" + (champion ? " is-win" : " is-tbd")}>
              <Icon name="crown" className="tn-crown" />
              <TeamMark team={champion} size="s" />
              <span className="tn-box-name">{champion ? champion.name : t("tour.bracket.tbd")}</span>
            </div>
          </div>
        </div>
        {m.games.length > 0 && (
          <div className="tn-games">
            <span className="tn-col-head">{t("tour.match.games")}</span>
            <table className="tn-table tn-games-table">
              <caption className="vh">{t("tour.match.games")}</caption>
              <thead>
                <tr>
                  <th scope="col">{t("tour.match.game")}</th>
                  <th scope="col" className="tn-num-col">{m.a?.tag ?? "A"}</th>
                  <th scope="col" className="tn-num-col">{m.b?.tag ?? "B"}</th>
                  <th scope="col" className="tn-team-col">{t("tour.match.winner")}</th>
                </tr>
              </thead>
              <tbody>
                {m.games.map((g) => {
                  // a drawn game has no winner; only a game in play is LIVE (an interrupted or scheduled one says nothing)
                  const w = g.state === "done" && g.scoreA !== g.scoreB ? (g.scoreA > g.scoreB ? m.a : m.b) : null;
                  return (
                    <tr key={g.n}>
                      <td>{t("tour.match.gameN", { n: g.n })}</td>
                      <td className={"tn-num-col" + (w === m.a ? " tn-strong" : "")}>{num(g.scoreA)}</td>
                      <td className={"tn-num-col" + (w === m.b ? " tn-strong" : "")}>{num(g.scoreB)}</td>
                      <td className="tn-team-col">
                        {w ? (
                          <span className="tn-team-cell">
                            <TeamMark team={w} size="s" />
                            <span className="tn-team-name">{w.name}</span>
                          </span>
                        ) : g.state === "live" ? (
                          <LiveMark />
                        ) : null}
                      </td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </div>
        )}
      </div>
    </>
  );
}
