// A past event's own parts, in the event page's cells: OVERVIEW (the final, the facts,
// the matches with replays, where the results come from and a date that is not sure) and TEAMS (each
// team's place and roster, from the recordings with the rounds each name played, or from the sign-up
// board; the team's page). The stage cells draw a knockout as a bracket (Knockout.tsx).
import type { Match, TournamentDetail } from "../../../platform/tournamentTypes";
import { finalMatchOf } from "../../../platform/tournamentRules";
import { isSolo } from "../../../platform/solo";
import { Icon } from "../../Icons";
import { TeamMark } from "../parts";
import { num, t } from "../../../i18n";
import type { TourView } from "../../../platform/tournaments";
import { KoBox, roundWord } from "./Knockout";
import { RosterList, stageName, teamSlugOf } from "./MatchView";
import { formatWord } from "./Archive";
import { dayText } from "./dates";

const ENDED = new Set(["done", "forfeit", "walkover"]);

// the matches of the event that have replays, as the event's history lists them
export function replaySet(e: TournamentDetail): Set<string> {
  // an archive event lists its replays under history; a live event at the top
  return new Set((e.history?.replays ?? e.replays ?? []).filter((r) => r.recordings > 0).map((r) => r.matchId));
}

// the day an event was played; an archive day is in UTC (dates.ts)
export function EventDay({ e, year = true }: { e: TournamentDetail; year?: boolean }) {
  const h = e.history;
  return (
    <span className={h?.dateDoubtful ? "hs-doubt" : undefined} data-tip={h?.dateDoubtful ? h.dateNote ?? t("hist.date.doubt") : undefined}>
      {dayText(e.startsAt, !!h?.dateOnly, year)}
      {h?.dateDoubtful && <span className="vh">{" " + t("hist.date.doubt")}</span>}
    </span>
  );
}

export function HistoryOverview({ e, go, setTab }: { e: TournamentDetail; go(v: TourView): void; setTab(tab: string): void }) {
  const h = e.history!;
  const solo = isSolo(e);
  const fin = finalMatchOf(e);
  const replays = replaySet(e);
  const counts = new Map(h.replays.map((r) => [r.matchId, r]));
  const withReplay: { m: Match; stage: string }[] = [];
  for (const s of e.stages) for (const m of s.matches) if (replays.has(m.id)) withReplay.push({ m, stage: s.name });
  const fromRecordings = h.teams.filter((x) => x.rosterSource === "recordings").length;
  const open = (m: Match) => go({ kind: "match", slug: e.slug, matchId: m.id });
  return (
    <div className="tn-overview">
      <div className="tn-ov-main">
        {fin && (
          <section className="tn-sec">
            <h3 className="tn-h">{t("hist.ev.final")}</h3>
            <div className="ev-final">
              <KoBox m={fin} replay={replays.has(fin.id)} onOpen={open} />
              <button type="button" className="tn-text-btn is-small" onClick={() => setTab(fin.stageId)}>
                {t("hist.ev.bracket")}
                <Icon name="arrow-right" className="tn-text-icon" />
              </button>
            </div>
          </section>
        )}
        <section className="tn-sec">
          <h3 className="tn-h">{t("hist.ev.facts")}</h3>
          <dl className="tn-facts">
            <div>
              <dt>{t("hist.ev.played")}</dt>
              <dd>
                <EventDay e={e} />
              </dd>
            </div>
            <div>
              <dt>{t("hist.ev.format")}</dt>
              <dd>{formatWord(e.formatLine)}</dd>
            </div>
            <div>
              <dt>{t(solo ? "f4a.cell.players" : "hist.ev.teams")}</dt>
              <dd>{num(e.teams.filter((x) => !x.waiting).length)}</dd>
            </div>
            <div>
              <dt>{t("hist.ev.matches")}</dt>
              <dd>{num(e.stages.reduce((n, s) => n + s.matches.filter((m) => m.state === "done").length, 0))}</dd>
            </div>
          </dl>
        </section>
        <section className="tn-sec" aria-labelledby="ev-rep-h">
          <h3 className="tn-h" id="ev-rep-h">
            {t("hist.ev.replays")}
            <span className="tn-h-count">{num(withReplay.length)}</span>
          </h3>
          {withReplay.length ? (
            <ol className="ev-reps">
              {withReplay.map(({ m, stage }) => {
                const c = counts.get(m.id);
                const done = ENDED.has(m.state);
                return (
                  <li key={m.id}>
                    <button type="button" className="ev-rep" onClick={() => open(m)}>
                      <span className="ev-rep-stage">{roundWord(m.label) === stageName(stage) || e.stages.length < 2 ? roundWord(m.label) : stageName(stage) + "  " + roundWord(m.label)}</span>
                      <span className={"ev-rep-team" + (done && m.winner === "a" ? " is-win" : "")}>
                        <TeamMark team={m.a} size="s" />
                        <span className="hs-name">{m.a?.name ?? m.placeholderA}</span>
                      </span>
                      <span className="ev-rep-score">{m.state === "done" && (m.bestOf > 1 || !m.games.length) ? num(m.seriesA) + " – " + num(m.seriesB) : m.games[0] ? num(m.games[0].scoreA) + " – " + num(m.games[0].scoreB) : t("tour.match.vs")}</span>
                      <span className={"ev-rep-team" + (done && m.winner === "b" ? " is-win" : "")}>
                        <TeamMark team={m.b} size="s" />
                        <span className="hs-name">{m.b?.name ?? m.placeholderB}</span>
                      </span>
                      <span className="ev-rep-n">
                        <Icon name="play" className="hs-rep-icon" />
                        {c ? t("hist.ev.rounds", { n: c.rounds }) : ""}
                      </span>
                    </button>
                  </li>
                );
              })}
            </ol>
          ) : (
            <p className="tn-say">{t("hist.ev.noReplays")}</p>
          )}
        </section>
      </div>
      <aside className="tn-panel ev-source" aria-labelledby="ev-source-h">
        <h3 className="tn-h2" id="ev-source-h">
          {t("hist.ev.archive")}
        </h3>
        <p className="tn-say">{t(solo ? "s1.hist.source" : "hist.ev.sourceSay")}</p>
        {!solo && <p className="tn-say">{fromRecordings && fromRecordings >= h.teams.length ? t("hist.ev.rostersAll") : fromRecordings ? t("hist.ev.rostersSay", { n: fromRecordings }) : t("hist.ev.rostersBoard")}</p>}
        {h.dateDoubtful && (
          <p className="tn-note ev-doubt">
            <Icon name="info" className="tn-flag-icon" />
            <span>
              {t("hist.ev.dateDoubt")}
              {h.dateNote && <span className="ev-doubt-why">{h.dateNote}</span>}
            </span>
          </p>
        )}
        {h.note && <p className="tn-hint">{h.note}</p>}
        {h.source && !solo && <p className="tn-hint ev-src">{t("hist.ev.sourcePage", { page: h.source })}</p>}
      </aside>
    </div>
  );
}

export function HistoryTeams({ e, go }: { e: TournamentDetail; go(v: TourView): void }) {
  const h = e.history!;
  const placeOf = new Map(h.teams.map((x) => [x.teamId, x.place]));
  const teams = [...e.teams].sort((a, b) => (placeOf.get(a.id) ?? 99) - (placeOf.get(b.id) ?? 99));
  if (isSolo(e))
    return (
      <section className="tn-sec">
        <h3 className="tn-h">
          {t("f4a.cell.players")}
          <span className="tn-h-count">{num(teams.length)}</span>
        </h3>
        <ol className="tn-team-list">
          {teams.map((x) => {
            const place = placeOf.get(x.id) ?? null;
            return (
              <li key={x.id}>
                <TeamMark team={x} size="s" />
                <span className="tn-team-name">{x.name}</span>
                {place !== null && <span className={"tn-flag" + (place === 1 ? " s1-first" : "")}>{place === 1 ? t("hist.place.champion") : place === 2 ? t("hist.place.final") : t("hist.place.n", { n: place })}</span>}
              </li>
            );
          })}
        </ol>
      </section>
    );
  return (
    <div className="tn-team-cards ev-teams">
      {teams.map((x) => {
        const place = placeOf.get(x.id) ?? null;
        const slug = teamSlugOf(e, x.id);
        return (
          <article key={x.id} className={"tn-team-card" + (place === 1 ? " is-champ" : "")} aria-label={x.name}>
            <header className="ev-team-head">
              {place === 1 ? (
                <span className="ev-place is-gold">
                  <Icon name="crown" className="tn-crown" />
                  {t("hist.place.champion")}
                </span>
              ) : place === 2 ? (
                <span className="ev-place">{t("hist.place.final")}</span>
              ) : place ? (
                <span className="ev-place">{t("hist.place.n", { n: place })}</span>
              ) : null}
              {slug && (
                <button type="button" className="tn-text-btn is-small ev-team-page" onClick={() => go({ kind: "team", slug })}>
                  {t("hist.ev.teamPage")}
                  <Icon name="arrow-right" className="tn-text-icon" />
                </button>
              )}
            </header>
            <RosterList e={e} team={x} open={(s) => go({ kind: "team", slug: s })} />
          </article>
        );
      })}
    </div>
  );
}
