// The record of past events: every finished event, the archive's 183 Ladles from 2006
// on and the new ones, as a record book: the teams with the most titles at the head, then year by
// year (the year stands beside its events; a year with none is a line of its own), each event one
// line that reads as its final: the number, the day, the champion with the winner's gold bar, the
// final's score, the runner-up dimmed, the format and the team count, and the replays it has.
// A search finds a team or a number; WITH REPLAYS keeps the events that have recordings.
// The hub shows the newest lines of the same record under its PAST band (RecentRecord).
import { useEffect, useMemo, useRef, useState } from "react";
import type { HistoryEventRow, TeamRef, TournamentSummary } from "../../../platform/tournamentTypes";
import type { TourSource } from "../../../platform/tournaments";
import { scoreText } from "../../../platform/tournaments";
import { searchRows, titleCounts, yearGroups, yearOf } from "../../../platform/history";
import { Icon } from "../../Icons";
import { Faces, TeamMark } from "../parts";
import { isSolo } from "../../../platform/solo";
import { num, t } from "../../../i18n";
import type { TourView } from "../../../platform/tournaments";
import { dayText } from "./dates";
import { plainTeam } from "./marks";

const PAGE_SIZE = 50;

export interface HistoryRead {
  rows: HistoryEventRow[];
  total: number | null; // null until the first page answers
  done: boolean; // every page read
  failed: boolean;
  retry(): void;
}

// the record: the first page at once, then the others together (183 events: four pages)
export function useHistory(source: TourSource, open: boolean, pages = Infinity): HistoryRead {
  const [rows, setRows] = useState<HistoryEventRow[]>([]);
  const [total, setTotal] = useState<number | null>(null);
  const [done, setDone] = useState(false);
  const [failed, setFailed] = useState(false);
  const [round, setRound] = useState(0);
  useEffect(() => {
    if (!open) return;
    let gone = false;
    setFailed(false);
    (async () => {
      try {
        const first = await source.history(1);
        if (gone) return;
        const count = Math.min(pages, Math.ceil(first.total / Math.max(1, first.pageSize || PAGE_SIZE)));
        setTotal(first.total);
        setRows(first.events);
        if (count <= 1) {
          setDone(true);
          return;
        }
        const rest = await Promise.all(Array.from({ length: count - 1 }, (_, i) => source.history(i + 2)));
        if (gone) return;
        const seen = new Set<string>();
        const all = [first, ...rest].flatMap((p) => p.events).filter((r) => (seen.has(r.event.slug) ? false : (seen.add(r.event.slug), true)));
        setRows(all);
        setDone(true);
      } catch {
        if (!gone) setFailed(true);
      }
    })();
    return () => {
      gone = true;
    };
  }, [source, open, pages, round]);
  return { rows, total, done, failed, retry: () => setRound((x) => x + 1) };
}

// a player's picture is not in the record: letters
const NO_FACES: ReadonlyMap<string, string> = new Map();

// one event as a line of the record (a button: the event's page)
export function RecordRow({ r, onOpen, compact }: { r: HistoryEventRow; onOpen(): void; compact?: boolean }) {
  const e = r.event;
  const replays = r.replayMatches ?? 0;
  const score = /^(\d+)-(\d+)$/.exec(e.finalScore ?? "");
  const solo = isSolo(e);
  return (
    <Faces.Provider value={solo ? NO_FACES : null}>
    <li>
      <button type="button" className={"hs-row" + (compact ? " is-compact" : "")} onClick={onOpen} aria-label={rowLabel(r)}>
        <span className={"hs-no" + (solo ? " is-solo" : "")}>{solo && e.number != null ? "1v1 #" + e.number : e.number != null ? num(e.number) : e.name}</span>
        <span className={"hs-date" + (r.dateDoubtful ? " is-doubt" : "")} data-tip={r.dateDoubtful ? t("hist.date.doubt") : undefined}>
          {dayText(e.startsAt, r.historical, false)}
          {r.dateDoubtful && <span className="vh">{" " + t("hist.date.doubt")}</span>}
        </span>
        <span className="hs-champ">
          {e.champion ? (
            <>
              <TeamMark team={recordMark(e.champion)} size="s" />
              <span className="hs-name">{e.champion.name}</span>
            </>
          ) : (
            <span className="hs-name is-none">{t("hist.row.noChampion")}</span>
          )}
        </span>
        <span className="hs-score">{score ? scoreText(Number(score[1]), Number(score[2])) : ""}</span>
        <span className="hs-ru">
          {r.runnerUp && (
            <>
              <TeamMark team={recordMark(r.runnerUp)} size="s" />
              <span className="hs-name">{r.runnerUp.name}</span>
            </>
          )}
        </span>
        {!compact && (
          <span className="hs-format">
            <span>{formatWord(e.formatLine)}</span>
            <span className="hs-teams">{t(solo ? "s1.players" : "hist.row.teams", { n: e.teamCount })}</span>
          </span>
        )}
        <span className={"hs-rep" + (replays ? "" : " is-none")}>
          {replays > 0 && (
            <>
              <Icon name="play" className="hs-rep-icon" />
              <span data-tip={t("hist.row.replays", { n: replays })}>{t("hist.row.replaysShort", { n: replays })}</span>
            </>
          )}
        </span>
      </button>
    </li>
    </Faces.Provider>
  );
}

// an archive team's mark is in its team's own colour (the importer gives each team one, the same in
// every event); a team with no colour shows its mark on grey
function recordMark(team: TeamRef): TeamRef {
  return team.colour ? team : plainTeam({ id: team.id, name: team.name, mark: team.tag, colour: null });
}

function rowLabel(r: HistoryEventRow): string {
  const e = r.event;
  const parts = [e.name, dayText(e.startsAt, r.historical, true)];
  if (e.champion) parts.push(t("hist.row.won", { team: e.champion.name, score: e.finalScore ?? "" }));
  if (r.replayMatches) parts.push(t("hist.row.replays", { n: r.replayMatches }));
  return parts.join(". ");
}

// the archive's format line in the page's words where it is one of the archive's
export function formatWord(line: string): string {
  const s = line.trim();
  const ko = /^(\d+)-team knockout$/i.exec(s);
  if (ko) return t("hist.format.knockout", { n: Number(ko[1]) });
  switch (s.toLowerCase()) {
    case "round robin + final":
      return t("hist.format.rrFinal");
    case "swiss + final":
      return t("hist.format.swissFinal");
    case "single elimination":
      return t("s1.fact.single");
    case "double elimination":
      return t("hist.format.double");
    case "":
      return t("hist.format.unknown");
    default:
      return s;
  }
}

// a tournament's name without its number: the filter's word
function seriesName(e: TournamentSummary): string {
  if (isSolo(e)) return t("s1.mode");
  return e.name.replace(/[\s#]*\d+$/, "") || e.series;
}

// ---- the record (/tournaments/history) -----------------------------------------------------------

export function Archive({ source, open, go }: { source: TourSource; open: boolean; go(v: TourView): void }) {
  const h = useHistory(source, open);
  const [query, setQuery] = useState("");
  const [replaysOnly, setReplaysOnly] = useState(false);
  const yearsRef = useRef<HTMLElement>(null);
  // the tournaments the record holds (Ladle, Fort4all, 1v1 Sumo), and the one chosen (null: all)
  const kinds = useMemo(() => [...new Map(h.rows.map((r) => [r.event.series, seriesName(r.event)])).entries()], [h.rows]);
  const [series, setSeries] = useState<string | null>(null);
  const ofSeries = useMemo(() => (series ? h.rows.filter((r) => r.event.series === series) : h.rows), [h.rows, series]);
  const shown = useMemo(() => searchRows(ofSeries, query, replaysOnly), [ofSeries, query, replaysOnly]);
  const filtering = !!query.trim() || replaysOnly || !!series;
  const groups = useMemo(() => yearGroups(shown, !filtering), [shown, filtering]);
  // the titles count inside one tournament: with all of them shown, the team events'
  const honours = useMemo(() => {
    if (!h.done) return [];
    const list = titleCounts(series ? ofSeries : h.rows.filter((r) => !isSolo(r.event)), 5);
    return series && series !== "ladle" && list[0]?.titles === 1 ? [] : list;
  }, [h.rows, h.done, ofSeries, series]);
  const soloSeries = !!series && ofSeries.some((r) => isSolo(r.event));
  const years = useMemo(() => yearGroups(h.rows, false).map((g) => g.year), [h.rows]);
  const first = h.rows.length ? yearOf(h.rows[h.rows.length - 1].event.startsAt) : null;
  const last = h.rows.length ? yearOf(h.rows[0].event.startsAt) : null;
  const withReplays = h.rows.filter((r) => (r.replayMatches ?? 0) > 0).length;
  const toYear = (y: number) => {
    const el = document.getElementById("hs-y-" + y);
    el?.scrollIntoView({ block: "start", behavior: matchMedia("(prefers-reduced-motion: reduce)").matches ? "auto" : "smooth" });
    el?.querySelector<HTMLElement>(".hs-row")?.focus({ preventScroll: true });
  };

  if (h.failed && !h.rows.length)
    return (
      <div className="tn-wait">
        <p className="tn-fail" role="alert">
          {t("hist.failed")}
        </p>
        <button type="button" className="tn-btn is-line" onClick={h.retry}>
          {t("connect.boards.retry")}
        </button>
      </div>
    );

  return (
    <div className="hs" id="hs-record">
      <header className="hs-head">
        <h1 className="hs-title">{t("hist.title")}</h1>
        {h.total !== null && first !== null && last !== null ? (
          <p className="hs-lead">
            {t("hist.lead", { n: h.total, first, last })}
            {h.done && withReplays > 0 && <> {t("hist.leadReplays", { n: withReplays })}</>}
          </p>
        ) : (
          <p className="hs-lead" role="status">
            {t("tour.loading")}
          </p>
        )}
      </header>

      {honours.length > 1 && (
        <Faces.Provider value={soloSeries ? NO_FACES : null}>
        <section className="hs-honours" aria-labelledby="hs-honours-h">
          <h3 className="hs-honours-h" id="hs-honours-h">
            <Icon name="crown" className="tn-crown" />
            {t("hist.honours")}
          </h3>
          <ol className="hs-honours-list">
            {honours.map((x, i) => (
              <li key={x.key}>
                <button type="button" className="hs-hon" disabled={!x.slug} onClick={() => x.slug && go({ kind: "team", slug: x.slug })}>
                  <span className="hs-hon-rank">{num(i + 1)}</span>
                  <span className="hs-hon-n">{num(x.titles)}</span>
                  <span className="hs-hon-team">
                    <TeamMark team={recordMark(x.team)} size="s" />
                    <span className="hs-name">{x.name}</span>
                  </span>
                  <span className="hs-hon-sub">{series && series !== "ladle" ? (x.first === x.last ? "#" + x.last : "#" + x.first + " – #" + x.last) : t("hist.honoursSpan", { n: x.titles, first: x.first, last: x.last })}</span>
                </button>
              </li>
            ))}
          </ol>
        </section>
        </Faces.Provider>
      )}

      <div className="hs-tools">
        {kinds.length > 1 && (
          <div className="tn-seg s1-series" role="group" aria-label={t("s1.hist.series")}>
            {[[null, t("s1.hist.all")] as const, ...kinds].map(([id, name]) => (
              <button key={id ?? "all"} type="button" aria-pressed={series === id} className={"tn-seg-opt" + (series === id ? " is-on" : "")} onClick={() => setSeries(id)}>
                {name}
              </button>
            ))}
          </div>
        )}
        <label className="hs-find">
          <span className="vh">{t("hist.find")}</span>
          <svg className="hs-find-icon" viewBox="0 0 24 24" aria-hidden="true">
            <path d="M10.5 4a6.5 6.5 0 1 1 0 13 6.5 6.5 0 0 1 0-13zM15.5 15.5L21 21" />
          </svg>
          <input type="search" value={query} placeholder={t(h.rows.some((r) => isSolo(r.event)) ? "s1.hist.find" : "hist.findHint")} onChange={(e) => setQuery(e.target.value)} enterKeyHint="search" />
        </label>
        <button type="button" className={"hs-toggle" + (replaysOnly ? " is-on" : "")} aria-pressed={replaysOnly} onClick={() => setReplaysOnly((x) => !x)}>
          <span className="hs-toggle-box" aria-hidden="true">
            {replaysOnly && <Icon name="check" className="hs-toggle-check" />}
          </span>
          {t("hist.replaysOnly")}
        </button>
        {filtering && (
          <span className="hs-count" role="status">
            {t("hist.found", { n: shown.length })}
          </span>
        )}
        {!filtering && years.length > 1 && (
          <nav className="hs-years" aria-label={t("hist.years")} ref={yearsRef}>
            {years.map((y) => (
              <button key={y} type="button" className="hs-year-jump" onClick={() => toYear(y)}>
                {y}
              </button>
            ))}
          </nav>
        )}
      </div>

      {groups.length === 0 && h.done && <p className="tn-say hs-none">{filtering ? t("hist.noneFound") : t("hist.none")}</p>}

      {groups.map((g) => (
        <section key={g.year} className={"hs-year" + (g.rows.length ? "" : " is-gap")} id={"hs-y-" + g.year} aria-labelledby={"hs-yh-" + g.year}>
          <h3 className="hs-year-h" id={"hs-yh-" + g.year}>
            <span className="hs-year-n">{g.year}</span>
            {g.rows.length > 0 && <span className="hs-year-c">{t("hist.yearCount", { n: g.rows.length })}</span>}
          </h3>
          {g.rows.length ? (
            <ol className="hs-rows">
              {g.rows.map((r) => (
                <RecordRow key={r.event.slug} r={r} onOpen={() => go({ kind: "event", slug: r.event.slug, tab: "overview" })} />
              ))}
            </ol>
          ) : (
            <p className="hs-gap-say">{t("hist.yearNone")}</p>
          )}
        </section>
      ))}
      {!h.done && h.rows.length > 0 && (
        <p className="tn-hint" role="status">
          {t("tour.loading")}
        </p>
      )}
    </div>
  );
}

// ---- the hub's lines: the newest of the record under its PAST band --------------------------------

export function RecentRecord({ source, open, skip, go }: { source: TourSource; open: boolean; skip: (string | null)[]; go(v: TourView): void }) {
  const h = useHistory(source, open, 1);
  const rows = h.rows.filter((r) => !skip.includes(r.event.slug)).slice(0, 4);
  if (!rows.length) return null;
  return (
    <section className="hs-recent" aria-labelledby="hs-recent-h">
      <div className="hs-recent-head">
        <h3 className="tn-h2" id="hs-recent-h">
          {t("hist.recent")}
        </h3>
        <button type="button" className="tn-text-btn is-accent" onClick={() => go({ kind: "archive" })}>
          {h.total ? t("hist.all", { n: h.total }) : t("hist.allPlain")}
          <Icon name="arrow-right" className="tn-text-icon" />
        </button>
      </div>
      <ol className="hs-rows">
        {rows.map((r) => (
          <RecordRow key={r.event.slug} r={r} compact onOpen={() => go({ kind: "event", slug: r.event.slug, tab: "overview" })} />
        ))}
      </ol>
    </section>
  );
}

export { plainTeam };
