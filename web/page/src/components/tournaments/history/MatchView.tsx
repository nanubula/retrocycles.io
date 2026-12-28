// A match of a past event: the two teams and the
// series, each game's score where the archive has it, the recordings of the match with WATCH (the
// replay viewer), what each recording holds and lacks (it starts late, stops early, a round only in
// part, a match split over two recordings, a link the archive is less sure of), and the two rosters.
// The team names open their team pages.
import { useEffect, useState } from "react";
import type { Match, ReplayIndex, Team, TournamentDetail } from "../../../platform/tournamentTypes";
import { closedWord, scoreText, tourErrorOf, type TourSource } from "../../../platform/tournaments";
import { closedUnplayed, isBye, isGamesMatch } from "../../../platform/tournamentRules";
import { isSolo } from "../../../platform/solo";
import { Icon } from "../../Icons";
import { LiveMark, TeamMark } from "../parts";
import { WatchButton } from "../Bracket";
import { num, t } from "../../../i18n";
import { gamesNotRecorded, recordingCuts, recordingGames, type GameName } from "../../../platform/history";
import type { TourView } from "../../../platform/tournaments";
import { roundWord } from "./Knockout";
import { dayText } from "./dates";

// a recorded game's name in the page's words: "Game 2", "Warm-up", "After the match"
export function gameText(g: GameName): string {
  if (g.kind === "match") return t("hist.game.match", { n: g.n });
  if (g.kind === "game") return t("hist.game.game", { n: g.n });
  return t(("hist.game." + g.kind) as "hist.game.warmup");
}

// what one recording holds: the match's games by number, then the other games by what they were
function recordingLine(rounds: ReplayIndex["recordings"][number]["rounds"]): string[] {
  const g = recordingGames(rounds);
  const out: string[] = [];
  if (g.match.length) out.push(g.match.length === 1 ? t("hist.rec.matchGame", { list: g.match[0] }) : t("hist.rec.matchGames", { list: g.match.join(", ") }));
  else if (!g.unknown.length) out.push(t("hist.rec.noMatchGame"));
  if (g.unknown.length) out.push(g.unknown.length === 1 ? t("hist.rec.game", { n: g.unknown[0] }) : t("hist.rec.games", { list: g.unknown.join(", ") }));
  if (g.aside.warmup) out.push(t("hist.rec.warmups", { n: g.aside.warmup }));
  if (g.aside.restart) out.push(t("hist.rec.restarts", { n: g.aside.restart }));
  if (g.aside.after) out.push(t("hist.rec.afters", { n: g.aside.after }));
  if (g.aside.other) out.push(t("hist.rec.others", { n: g.aside.other }));
  return out;
}

export function matchOf(e: TournamentDetail, id: string): Match | null {
  for (const s of e.stages) for (const m of s.matches) if (m.id === id) return m;
  return null;
}

// a team's page slug in this event, or null
export function teamSlugOf(e: TournamentDetail, teamId: string | null | undefined): string | null {
  if (!teamId) return null;
  return e.identities?.find((x) => x.teamId === teamId)?.slug ?? null;
}

export function useReplays(source: TourSource, slug: string, matchId: string, want: boolean): { index: ReplayIndex | null; failed: string | null } {
  const [index, setIndex] = useState<ReplayIndex | null>(null);
  const [failed, setFailed] = useState<string | null>(null);
  useEffect(() => {
    setIndex(null);
    setFailed(null);
    if (!want) return;
    let gone = false;
    source.replays(slug, matchId).then(
      (x) => !gone && setIndex(x),
      (err) => !gone && setFailed(tourErrorOf(err))
    );
    return () => {
      gone = true;
    };
  }, [source, slug, matchId, want]);
  return { index, failed };
}

interface MatchViewProps {
  e: TournamentDetail;
  matchId: string;
  source: TourSource;
  go(v: TourView): void;
}

export function MatchView({ e, matchId, source, go }: MatchViewProps) {
  const m = matchOf(e, matchId);
  const solo = isSolo(e); // the sides are players: their names, no rosters
  const stage = m ? e.stages.find((s) => s.id === m.stageId) ?? null : null;
  const finished = e.state === "finished";
  const { index, failed } = useReplays(source, e.slug, matchId, !!m && finished);
  if (!m)
    return (
      <div className="tn-wait">
        <p className="tn-fail" role="alert">
          {t("hist.match.missing")}
        </p>
        <button type="button" className="tn-btn is-line" onClick={() => go({ kind: "event", slug: e.slug, tab: "overview" })}>
          <Icon name="arrow-left" className="tn-btn-icon" />
          {e.name}
        </button>
      </div>
    );
  const done = m.state === "done" || m.state === "forfeit" || m.state === "walkover";
  const series = m.bestOf > 1 || !m.games.length;
  const g = m.games[m.games.length - 1];
  const scoreA = series ? m.seriesA : g?.scoreA ?? 0;
  const scoreB = series ? m.seriesB : g?.scoreB ?? 0;
  const hasScore = m.state === "done" && (series ? m.seriesA + m.seriesB > 0 : !!g);
  const recs = index?.recordings ?? [];
  const missing = gamesNotRecorded(recs);
  const watch = (rec: number) => go({ kind: "replay", slug: e.slug, matchId, rec, round: 0 });

  const side = (s: "a" | "b") => {
    const team = s === "a" ? m.a : m.b;
    const slug = teamSlugOf(e, team?.id);
    const won = done && m.winner === s;
    const lost = done && !!m.winner && m.winner !== s;
    return (
      <div className={"mv-side is-" + s + (won ? " is-win" : "") + (lost ? " is-lose" : "")}>
        <TeamMark team={team} size="xl" />
        <div className="mv-side-text">
          {team ? (
            slug ? (
              <button type="button" className="mv-team" onClick={() => go({ kind: "team", slug })}>
                {team.name}
              </button>
            ) : (
              <span className="mv-team">{team.name}</span>
            )
          ) : (
            <span className="mv-team is-tbd">{(s === "a" ? m.placeholderA : m.placeholderB) ?? t("tour.bracket.tbd")}</span>
          )}
          {won && (
            <span className="mv-won">
              <Icon name="crown" className="tn-crown" />
              {closedUnplayed(m) ? t("hist.match.through") : t("hist.match.won")}
            </span>
          )}
        </div>
      </div>
    );
  };

  return (
    <div className="mv">
      <nav className="mv-crumbs" aria-label={t("hist.crumbs")}>
        <button type="button" className="tn-text-btn" onClick={() => go({ kind: "event", slug: e.slug, tab: stage?.id ?? "overview" })}>
          <Icon name="arrow-left" className="tn-text-icon" />
          {e.name}
          {stage && <span className="mv-crumb-sub">{stageName(stage.name)}</span>}
        </button>
      </nav>

      <header className="mv-head">
        <h1 className="vh">{e.name + " " + roundWord(m.label) + ": " + (m.a?.name ?? "") + " " + t("tour.match.vs") + " " + (m.b?.name ?? "")}</h1>
        <p className="mv-label">
          <span>{roundWord(m.label)}</span>
          {!closedUnplayed(m) && <span className="mv-label-sub">{isGamesMatch(m) ? t("f4a.match.games", { n: m.bestOf, limit: m.scoreLimit }) : m.bestOf > 1 ? t("tour.match.bestOf", { n: m.bestOf, limit: m.scoreLimit }) : t("tour.match.to", { limit: m.scoreLimit })}</span>}
          <span className="mv-label-sub">{dayText(e.startsAt, !!e.history?.dateOnly)}</span>
        </p>
        <div className="mv-versus">
          {side("a")}
          {m.state === "live" ? (
            // match day: the running game's score, the series under it (the stream moves both)
            <div className="mv-live" aria-live="polite">
              <LiveMark text={m.bestOf > 1 && g ? t("tour.match.gameN", { n: g.n }) : undefined} />
              <span className="mv-score">{scoreText(g?.scoreA ?? 0, g?.scoreB ?? 0)}</span>
              {m.bestOf > 1 && <span className="mv-series">{t("tour.match.series", { a: m.seriesA, b: m.seriesB })}</span>}
              <WatchButton m={m} />
            </div>
          ) : (
            <div className="mv-score" aria-label={hasScore ? t("hist.match.scoreSay", { a: scoreA, b: scoreB }) : undefined}>
              {hasScore ? scoreText(scoreA, scoreB) : isBye(m) ? t("hist.match.notPlayed") : closedWord(m) ?? (m.state === "ready" ? t("tour.chip.ready") : t("tour.match.vs"))}
            </div>
          )}
          {side("b")}
        </div>
      </header>

      {m.games.length > 0 && (
        <section className="tn-sec mv-sec">
          <h3 className="tn-h">{t("tour.match.games")}</h3>
          <table className="tn-table mv-games">
            <caption className="vh">{t("tour.match.games")}</caption>
            <thead>
              <tr>
                <th scope="col">{t("tour.match.game")}</th>
                <th scope="col" className="tn-num-col">{(solo ? m.a?.name : m.a?.tag) ?? "A"}</th>
                <th scope="col" className="tn-num-col">{(solo ? m.b?.name : m.b?.tag) ?? "B"}</th>
              </tr>
            </thead>
            <tbody>
              {m.games.map((x) => (
                <tr key={x.n}>
                  <td>{t("tour.match.gameN", { n: x.n })}</td>
                  <td className={"tn-num-col" + (x.scoreA > x.scoreB ? " tn-strong" : "")}>{num(x.scoreA)}</td>
                  <td className={"tn-num-col" + (x.scoreB > x.scoreA ? " tn-strong" : "")}>{num(x.scoreB)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </section>
      )}

      <section className="tn-sec mv-sec" aria-labelledby="mv-rec-h">
        <h3 className="tn-h" id="mv-rec-h">
          {t("hist.match.recordings")}
          {recs.length > 0 && <span className="tn-h-count">{num(recs.length)}</span>}
        </h3>
        {!finished ? (
          <p className="tn-say">{t("hist.match.notFinished")}</p>
        ) : failed ? (
          <p className="tn-fail" role="alert">
            {t("hist.match.recordingsFailed")}
          </p>
        ) : !index ? (
          <p className="tn-say" role="status">
            {t("tour.loading")}
          </p>
        ) : !recs.length ? (
          <p className="tn-say">{t("hist.match.noRecording")}</p>
        ) : (
          <>
            <div className="tn-acts mv-acts">
              <button type="button" className="tn-btn is-solid" onClick={() => watch(-1)}>
                <Icon name="play" className="tn-btn-icon" />
                {t("hist.match.watch")}
              </button>
              {recs.length > 1 && <p className="tn-hint mv-split">{t("hist.match.split", { n: recs.length })}</p>}
              {missing.length > 0 && <p className="tn-hint mv-split">{t("hist.match.notRecorded", { n: missing.length, list: missing.join(", ") })}</p>}
            </div>
            <ol className="mv-recs">
              {recs.map((r, i) => {
                const games = recordingLine(r.rounds);
                const cuts = recordingCuts(r);
                const recScore = r.winsA != null && r.winsB != null && r.winsA + r.winsB > 0;
                const partial = r.rounds.filter((x) => x.partial).length;
                const notes = [
                  cuts.startsLate ? (cuts.lateGame ? t("hist.rec.lateGame", { n: cuts.lateGame }) : t("hist.rec.startsLate")) : null,
                  cuts.endsEarly ? t("hist.rec.endsEarly") : null,
                  partial ? t("hist.rec.partial", { n: partial }) : null,
                  r.confidence !== "high" ? t("hist.rec.unsure") : null
                ].filter(Boolean) as string[];
                return (
                  <li key={r.key} className="mv-rec">
                    <div className="mv-rec-main">
                      <p className="mv-rec-h">
                        {recs.length > 1 ? t("hist.rec.n", { n: i + 1 }) : t("hist.rec.one")}
                        {games.map((x) => (
                          <span key={x} className="mv-rec-sub">
                            {x}
                          </span>
                        ))}
                        <span className="mv-rec-sub">{t("hist.rec.rounds", { n: r.rounds.length })}</span>
                      </p>
                      {recScore && (
                        <p className="mv-rec-score">
                          {t("hist.rec.score", { a: (solo ? m.a?.name : m.a?.tag) ?? "A", sa: num(r.winsA ?? 0), b: (solo ? m.b?.name : m.b?.tag) ?? "B", sb: num(r.winsB ?? 0) })}
                        </p>
                      )}
                      <p className="mv-rec-meta">
                        {r.recordedAt && <span>{t("hist.rec.at", { day: dayText(r.recordedAt, true) })}</span>}
                        {r.clientVersion && <span>{t("hist.rec.version", { v: r.clientVersion })}</span>}
                        {r.chatUrl && <span>{t("hist.rec.chat")}</span>}
                      </p>
                      {notes.length > 0 && (
                        <ul className="mv-rec-notes">
                          {notes.map((n) => (
                            <li key={n}>{n}</li>
                          ))}
                        </ul>
                      )}
                    </div>
                    <button type="button" className="tn-btn is-line is-small" onClick={() => watch(i)} aria-label={t("hist.rec.watchSay", { n: i + 1 })}>
                      <Icon name="play" className="tn-btn-icon" />
                      {t("hist.rec.watch")}
                    </button>
                  </li>
                );
              })}
            </ol>
          </>
        )}
      </section>

      {!solo && <section className="tn-sec mv-sec mv-rosters" aria-label={t("tour.teams.roster")}>
        {(["a", "b"] as const).map((s) => {
          const ref = s === "a" ? m.a : m.b;
          const team = ref ? e.teams.find((x) => x.id === ref.id) ?? null : null;
          return team ? <RosterList key={s} e={e} team={team} open={(slug) => go({ kind: "team", slug })} /> : null;
        })}
      </section>}
    </div>
  );
}

// a stage's name in the page's words where it is one of ours
export function stageName(name: string): string {
  const n = name.toLowerCase();
  if (n === "round robin") return t("tour.stage.roundRobin");
  if (n === "final") return t("tour.stage.final");
  if (n === "bracket") return t("hist.stage.bracket");
  if (n === "losers bracket") return t("hist.stage.losers");
  if (n === "swiss") return t("hist.stage.swiss");
  if (n === "playoff" || n === "playoffs" || n === "tie-break") return t("tour.stage.playoff");
  return name;
}

// a team's roster in an event: from the recordings (with the rounds each name played) or from the
// sign-up board (no rounds)
export function RosterList({ e, team, open }: { e: TournamentDetail; team: Team; open?(slug: string): void }) {
  const h = e.history?.teams.find((x) => x.teamId === team.id) ?? null;
  const rounds = new Map((h?.players ?? []).map((p) => [p.rosterEntryId, p.rounds]));
  const fromRec = h?.rosterSource === "recordings";
  const list = fromRec ? [...team.roster].sort((a, b) => (rounds.get(b.id) ?? 0) - (rounds.get(a.id) ?? 0)) : team.roster;
  const slug = teamSlugOf(e, team.id);
  return (
    <div className="mv-roster">
      <h4 className="mv-roster-h">
        <TeamMark team={team} size="s" />
        {slug && open ? (
          <button type="button" className="mv-roster-team" onClick={() => open(slug)}>
            {team.name}
          </button>
        ) : (
          <span className="mv-roster-team">{team.name}</span>
        )}
      </h4>
      {(fromRec || h?.rosterSource || list.length === 0) && <p className="mv-roster-src">{fromRec ? t("hist.roster.recordings") : h?.rosterSource ? t("hist.roster.board") : t("hist.roster.none")}</p>}
      {list.length > 0 && (
        <ol className="mv-roster-list">
          {list.map((r) => (
            <li key={r.id}>
              <span className="mv-roster-name">{r.name}</span>
              {fromRec && rounds.get(r.id) != null && <span className="mv-roster-n">{t("hist.roster.rounds", { n: rounds.get(r.id) ?? 0 })}</span>}
            </li>
          ))}
        </ol>
      )}
    </div>
  );
}
