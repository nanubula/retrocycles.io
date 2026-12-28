// A 1v1 event's bracket: one column per round, each match beside the two it comes from. 4 to 16 players
// fit a screen; a bracket of 32 or 64 is shown in parts (its halves or quarters, each played down to one match, then
// the final stages from the quarterfinals), and on a phone round by round. Both are tabs: a press, the arrows, a
// swipe on the phone. The champion's way is gold; mine is white. Before the draw the same drawing is a forecast: the
// seeds on their places, every other place by lot.
import { useEffect, useMemo, useRef, useState, type KeyboardEvent, type TouchEvent } from "react";
import type { Match, TeamRef } from "../../platform/tournamentTypes";
import { liveIn, openRound, openSection, placeOfPlayer, placesIn, sectionsOf, seedsIn, wayOf, winnerOf, type Section, type Tree, type TreeNode } from "../../platform/solo";
import { closedWord } from "../../platform/tournaments";
import { isBye } from "../../platform/tournamentRules";
import { minutesTo } from "../../platform/matchDay";
import { Icon } from "../Icons";
import { LiveMark, ReplayButton, TeamMark } from "./parts";
import { roundWord } from "./history/Knockout";
import { num, t } from "../../i18n";

const PHONE = "(max-width: 760px)";

export function usePhone(): boolean {
  const [on, setOn] = useState(() => typeof matchMedia !== "undefined" && matchMedia(PHONE).matches);
  useEffect(() => {
    const q = matchMedia(PHONE);
    const set = () => setOn(q.matches);
    set();
    q.addEventListener("change", set);
    return () => q.removeEventListener("change", set);
  }, []);
  return on;
}

// a round's name by how many players start it
export function roundName(places: number): string {
  if (places === 2) return t("tour.stage.final");
  return roundWord(places === 4 ? "Semifinals" : places === 8 ? "Quarterfinals" : "Round of " + places);
}

interface SoloBracketProps {
  tree: Tree;
  mine: string | null; // my side's id
  champion?: string | null;
  replays?: ReadonlySet<string>;
  onMatch?(m: Match): void;
  only?: "finals"; // the hub: the last part alone, no tabs
}

export function SoloBracket({ tree, mine, champion = null, replays, onMatch, only }: SoloBracketProps) {
  const phone = usePhone();
  const sections = useMemo(() => sectionsOf(tree), [tree]);
  const [part, setPart] = useState<string | null>(null);
  const [round, setRound] = useState<number | null>(null);
  const last = tree.rounds.length - 1;
  const at = placeOfPlayer(tree, mine);
  // what I chose while the bracket still has it, else what matters now
  const section = (only ? sections[sections.length - 1] : sections.find((s) => s.key === part)) ?? sections.find((s) => s.key === openSection(tree, sections, mine)) ?? sections[0];
  const shownRound = Math.min(last, round ?? openRound(tree, mine));
  const box = (x: TreeNode) => <NodeBox x={x} tree={tree} mine={mine} champion={champion} replay={!!x.match && !!replays?.has(x.match.id)} gutter={!!replays?.size} onMatch={tree.forecast ? undefined : onMatch} />;

  // an old event names no seeds: no empty column for them
  const seeded = tree.rounds.some((r) => r.some((x) => x.byeSeed != null || x.match?.seedA != null || x.match?.seedB != null));
  const bare = seeded ? "" : " is-noseed";

  if (phone && !only) {
    const row = tree.rounds[shownRound];
    const parts = sections.filter((s) => s.kind !== "finals" && s.kind !== "all" && s.columns.length > shownRound);
    const away = !!at && at.round !== shownRound;
    return (
      <div className={"s1-br is-phone" + bare}>
        <Tabs
          label={t("s1.br.rounds")}
          at={String(shownRound)}
          items={tree.rounds.map((r, i) => ({ key: String(i), label: roundName(placesIn(tree.size, i)), live: liveIn([r]) > 0 }))}
          onPick={(k) => setRound(Number(k))}
        />
        <Legend champion={champion} mine={!!at} onMine={away ? () => setRound(at.round) : undefined} />
        <Swipe onTurn={(by) => setRound(Math.max(0, Math.min(last, shownRound + by)))}>
          {parts.length > 1 && row.length > 4 ? (
            parts.map((s) => (
              <section key={s.key} className="s1-br-group" aria-label={partName(s)}>
                <h4 className="s1-br-group-h">{partName(s)}</h4>
                <ol className="s1-br-list">
                  {s.columns[shownRound].map((x) => (
                    <li key={x.slot}>{box(x)}</li>
                  ))}
                </ol>
              </section>
            ))
          ) : (
            <ol className="s1-br-list">
              {row.map((x) => (
                <li key={x.slot}>{box(x)}</li>
              ))}
            </ol>
          )}
        </Swipe>
      </div>
    );
  }

  const cols = section.columns;
  const big = cols[0].length <= 4;
  const away = !!at && !cols.some((c) => c.includes(at));
  return (
    <div className={"s1-br" + bare}>
      {sections.length > 1 && !only && (
        <Tabs
          label={t("s1.br.parts")}
          at={section.key}
          items={sections.map((s) => {
            const seeds = s.kind === "finals" ? [] : seedsIn(s.columns);
            return { key: s.key, label: partName(s), sub: seeds.length ? t("s1.br.seedsIn", { list: seeds.join(", ") }) : undefined, live: liveIn(s.columns) > 0 };
          })}
          onPick={setPart}
        />
      )}
      {!only && <Legend champion={champion} mine={!!at} onMine={away ? () => setPart(openSection(tree, sections, mine)) : undefined} />}
      {/* the drawing scrolls sideways where it must (a small window) */}
      <div className="s1-br-scroll">
        <div className={"s1-br-grid" + (big ? " is-big" : "") + (only ? " is-alone" : "")} style={{ ["--s1-rows" as string]: cols[0].length }} role="group" aria-label={partName(section)}>
          {cols.map((col, ci) => {
            const places = placesIn(tree.size, col[0].round);
            return (
              <section key={col[0].round} className={"s1-br-col" + (ci === cols.length - 1 ? " is-last" : "")} aria-label={roundName(places)}>
                <h4 className="tn-col-head s1-br-head">{roundName(places)}</h4>
                <ol className="s1-br-slots">
                  {col.map((x) => {
                    const champ = wayOf(x, champion).through;
                    const me = wayOf(x, mine).through;
                    // the stub into this box carries the color of the player who came through it
                    const fed = ci > 0 ? [0, 1].map((i) => cols[ci - 1].find((f) => f.slot === x.slot * 2 + i)) : [];
                    const inChamp = fed.some((f) => f && wayOf(f, champion).through);
                    const inMe = fed.some((f) => f && wayOf(f, mine).through);
                    return (
                      <li key={x.slot} className={"s1-br-slot" + (x.slot % 2 ? " is-odd" : " is-even") + (champ ? " is-champ-out" : me ? " is-me-out" : "") + (ci > 0 ? " is-fed" : "") + (inChamp ? " is-champ-in" : inMe ? " is-me-in" : "")}>
                        {box(x)}
                      </li>
                    );
                  })}
                </ol>
              </section>
            );
          })}
        </div>
      </div>
    </div>
  );
}

function partName(s: Section): string {
  return s.kind === "finals" ? t("s1.br.finals") : s.kind === "all" ? t("s1.br.title") : t(s.kind === "half" ? "s1.br.half" : "s1.br.quarter", { n: s.n });
}

// whose way each colored line is, and the way to my own place when another part or round shows
export function Legend({ champion, mine, onMine }: { champion: string | null | undefined; mine: boolean; onMine?: () => void }) {
  if (!champion && !mine) return null;
  return (
    <div className="s1-br-legend">
      {champion && <span className="s1-br-key is-champ">{t("s1.br.winner")}</span>}
      {mine && <span className="s1-br-key is-me">{t("s1.br.mine")}</span>}
      {onMine && (
        <button type="button" className="tn-text-btn is-small s1-br-go" onClick={onMine}>
          {t("s1.br.myMatch")}
          <Icon name="arrow-right" className="tn-text-icon" />
        </button>
      )}
    </div>
  );
}

// ---- a match -----------------------------------------------------------------------------------

function NodeBox({ x, tree, mine, champion, replay, gutter, onMatch }: { x: TreeNode; tree: Tree; mine: string | null; champion: string | null; replay: boolean; gutter: boolean; onMatch?(m: Match): void }) {
  // the archive writes a bye as a match with one side
  const lone = x.match && isBye(x.match) ? x.match.a ?? x.match.b : null;
  if (x.isBye || lone) {
    const who = lone ?? x.bye;
    const me = !!mine && who?.id === mine;
    return (
      <div className={"s1-box is-bye" + (me ? " is-mine" : "")}>
        <Side team={who} seed={x.byeSeed} me={me} champ={!!champion && who?.id === champion} open={t("s1.br.lot")} />
        <span className="s1-box-bye">{t("hist.bye")}</span>
      </div>
    );
  }
  const m = x.match;
  if (!m) return <div className="s1-box is-void" aria-hidden="true" />;
  // a side that is not known yet: the two it can be
  const open = (s: "a" | "b") => {
    const feeder = (s === "a" ? m.a : m.b) ? null : tree.rounds[x.round - 1]?.[x.slot * 2 + (s === "b" ? 1 : 0)]?.match ?? null;
    return tree.forecast ? (x.round === 0 ? t("s1.br.lot") : "") : feeder?.a && feeder.b ? t("s1.br.or", { a: feeder.a.name, b: feeder.b.name }) : "";
  };
  return <MatchBox m={m} mine={mine} champion={champion} replay={replay} gutter={gutter} open={open} onMatch={onMatch} />;
}

interface MatchBoxProps {
  m: Match;
  mine: string | null;
  champion: string | null;
  trace?: string | null; // the side whose matches are lit (DoubleBracket.tsx)
  replay: boolean;
  gutter: boolean; // the event has replays: every ended match keeps the play button's place, so the scores stay in line
  open?(s: "a" | "b"): string;
  onMatch?(m: Match): void;
}

// the two sides of a match, which open its page, and the play button of its replay
export function MatchBox({ m, mine, champion, trace = null, replay, gutter, open, onMatch }: MatchBoxProps) {
  const live = m.state === "live";
  const win = winnerOf(m);
  const over = !!win || m.state === "cancelled";
  const g = live ? m.games.find((y) => y.state === "live" || y.state === "interrupted") ?? null : null;
  // done with 0 to 0 is a result with no score (the old wiki pages have some): the winner alone is shown
  const seriesOn = live || (m.state === "done" && m.seriesA + m.seriesB > 0);
  const side = (s: "a" | "b") => {
    const team = s === "a" ? m.a : m.b;
    return (
      <Side
        team={team}
        seed={(s === "a" ? m.seedA : m.seedB) ?? null}
        me={!!mine && team?.id === mine}
        champ={!!champion && team?.id === champion}
        state={win && team ? (win.id === team.id ? "win" : "lose") : undefined}
        lit={!!trace && team?.id === trace}
        open={team ? "" : open?.(s) ?? ""}
        score={team && seriesOn ? (s === "a" ? m.seriesA : m.seriesB) : null}
        points={g ? (s === "a" ? g.scoreA : g.scoreB) : null}
      />
    );
  };
  const note = live ? null : closedWord(m) ?? (m.state === "ready" ? t("tour.ym.chip.ready") : m.state === "scheduled" && typeof m.expectedAt === "number" ? t("tour.eta.cardIn", { n: minutesTo(m.expectedAt, Date.now()) }) : null);
  const isMine = !!mine && (m.a?.id === mine || m.b?.id === mine);
  const play = replay && over;
  const cls = "s1-box" + (play ? " has-play" : gutter && over ? " has-gutter" : "") + (live ? " is-live" : "") + (isMine ? " is-mine" : "") + (m.state === "cancelled" ? " is-off" : "");
  const body = (
    <>
      {side("a")}
      {side("b")}
      {(live || note) && (
        <span className="s1-box-note">
          {live && <LiveMark text={g ? t("tour.match.gameN", { n: g.n }) : undefined} />}
          {note && <span>{note}</span>}
        </span>
      )}
    </>
  );
  // a match with a player in it opens its page (its games, WATCH LIVE, its replays)
  const opens = !!onMatch && !!(m.a || m.b) && (over || live || m.state === "ready");
  return (
    <div className={cls}>
      {opens ? (
        <button type="button" className="s1-box-open" onClick={() => onMatch!(m)}>
          {body}
        </button>
      ) : (
        <div className="s1-box-open">{body}</div>
      )}
      {play && <ReplayButton m={m} className="s1-box-play" />}
    </div>
  );
}

function Side({ team, seed, me, champ, lit = false, state, open, score = null, points = null }: { team: TeamRef | null; seed: number | null; me: boolean; champ: boolean; lit?: boolean; state?: "win" | "lose"; open: string; score?: number | null; points?: number | null }) {
  return (
    <span className={"s1-side" + (state ? " is-" + state : "") + (champ ? " is-champ" : "") + (lit ? " is-lit" : "") + (team ? "" : " is-open")} data-who={team?.id}>
      <span className="s1-side-seed">
        {seed !== null && (
          <>
            <span className="vh">{t("s1.col.seed")} </span>
            {num(seed)}
          </>
        )}
      </span>
      {team ? <TeamMark team={team} size="s" /> : <span className="s1-side-gap" aria-hidden="true" />}
      <span className="s1-side-name" data-tip={team && team.name.length > 14 ? team.name : undefined}>{team ? team.name : open || (seed !== null ? t("s1.seedN", { n: seed }) : "–")}</span>
      {me && <span className="f4-you">{t("f4a.you")}</span>}
      {points !== null && <span className="s1-side-points">{num(points)}</span>}
      {score !== null && <span className="s1-side-score">{num(score)}</span>}
    </span>
  );
}

// ---- the tabs and the swipe --------------------------------------------------------------------

interface TabItem {
  key: string;
  label: string;
  sub?: string;
  live: boolean;
}

// one Tab stop; the arrows, Home and End move and show (as the event page's own tabs do)
export function Tabs({ label, items, at, onPick }: { label: string; items: TabItem[]; at: string; onPick(key: string): void }) {
  const ref = useRef<HTMLDivElement>(null);
  useEffect(() => {
    const el = ref.current?.querySelector<HTMLElement>('[aria-selected="true"]');
    // the chosen tab in view, sideways only
    if (el && ref.current) ref.current.scrollTo({ left: el.offsetLeft - (ref.current.clientWidth - el.offsetWidth) / 2 });
  }, [at]);
  const key = (ev: KeyboardEvent) => {
    const i = items.findIndex((x) => x.key === at);
    const to = ev.key === "ArrowRight" ? i + 1 : ev.key === "ArrowLeft" ? i - 1 : ev.key === "Home" ? 0 : ev.key === "End" ? items.length - 1 : null;
    if (to === null) return;
    ev.preventDefault();
    ev.stopPropagation();
    const next = (to + items.length) % items.length;
    onPick(items[next].key);
    ref.current?.querySelectorAll<HTMLElement>("[role=tab]")[next]?.focus({ preventScroll: true });
  };
  return (
    <div className="s1-tabs" role="tablist" aria-label={label} ref={ref} onKeyDown={key}>
      {items.map((x) => (
        <button key={x.key} type="button" role="tab" aria-selected={x.key === at} tabIndex={x.key === at ? 0 : -1} className={"s1-tab" + (x.key === at ? " is-on" : "")} onClick={() => onPick(x.key)}>
          <span className="s1-tab-word">
            {x.label}
            {x.live && <LiveMark />}
          </span>
          {x.sub && <span className="s1-tab-sub">{x.sub}</span>}
        </button>
      ))}
    </div>
  );
}

export function Swipe({ onTurn, children }: { onTurn(by: 1 | -1): void; children: React.ReactNode }) {
  const from = useRef<{ x: number; y: number } | null>(null);
  const start = (e: TouchEvent) => (from.current = e.touches.length === 1 ? { x: e.touches[0].clientX, y: e.touches[0].clientY } : null);
  const end = (e: TouchEvent) => {
    const f = from.current;
    from.current = null;
    if (!f) return;
    const dx = e.changedTouches[0].clientX - f.x;
    const dy = e.changedTouches[0].clientY - f.y;
    if (Math.abs(dx) > 60 && Math.abs(dx) > 2 * Math.abs(dy)) onTurn(dx < 0 ? 1 : -1);
  };
  return (
    <div className="s1-swipe" onTouchStart={start} onTouchEnd={end} onTouchCancel={() => (from.current = null)}>
      {children}
    </div>
  );
}
