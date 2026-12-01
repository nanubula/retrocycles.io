// Fort4all: the DRAFT tab. Before the draft: the captains as they stand and the order they pick in.
// During it: the bar (the pick on the clock, whose it is, for how long), the board (a column per captain in round-1
// order, a row per round; the snake's pick numbers in the cells; the cell on the clock lit by the cyan wall, which
// moves to the next cell after each pick), and the pool (rating order). The captain on the clock chooses a player in
// the pool, then presses PICK <NAME>. After it: the teams as the draft made them.
import { useEffect, useRef, useState, type ReactNode } from "react";
import type { Draft, DraftPick, Signup, Team, TournamentDetail } from "../../platform/tournamentTypes";
import { boardColumns, clockLeft, clockText, myPickNow, nextPick, picksMade, picksUntilMine, roundGoesBack, rounds, upcomingPicks } from "../../platform/draft";
import { serverNow } from "../../platform/serverClock";
import { Icon } from "../Icons";
import { TeamMark } from "./parts";
import { RatingTag } from "./Signups";
import { num, t } from "../../i18n";

interface DraftTabProps {
  e: TournamentDetail;
  busy: boolean; // a pick under way
  error: ReactNode;
  onPick(n: number, signupId: string): void;
  onTeams(): void;
}

export function DraftTab({ e, busy, error, onPick, onTeams }: DraftTabProps) {
  const d = e.draft ?? null;
  if (!d) return <DraftBefore e={e} />;
  const byId = new Map((e.signups ?? []).map((s) => [s.id, s]));
  const teams = new Map(e.teams.map((x) => [x.id, x]));
  const mine = myPickNow(e);
  return (
    <div className={"f4-draft is-" + d.state + (mine ? " is-mine" : "")}>
      <DraftBar e={e} d={d} teams={teams} byId={byId} mine={mine} onTeams={onTeams} />
      <div className="f4-draft-body">
        <Board e={e} d={d} teams={teams} byId={byId} mine={mine} />
        {d.state !== "done" && <Pool e={e} d={d} byId={byId} mine={mine} busy={busy} error={error} onPick={onPick} />}
      </div>
    </div>
  );
}

// ---- before the draft --------------------------------------------------------------------------

// the captains if the draft started now (the platform's choice: the top ratings, the organizer's changes), in the
// order they pick in round 1 (the lowest rating first)
function DraftBefore({ e }: { e: TournamentDetail }) {
  const caps = (e.signups ?? []).filter((s) => s.captain && s.status === "in");
  const order = [...caps].sort((a, b) => (a.rating?.value ?? -1) - (b.rating?.value ?? -1) || a.position - b.position);
  const size = e.cut?.teamSize ?? e.teamSize.target;
  return (
    <div className="f4-before">
      <section className="tn-sec">
        <h3 className="tn-h">{t("f4a.draft.how")}</h3>
        <ol className="f4-steps">
          <li>{t("f4a.draft.step1", { size })}</li>
          <li>{t("f4a.draft.step2")}</li>
          <li>{t("f4a.draft.step3")}</li>
          <li>{t("f4a.draft.step4")}</li>
        </ol>
      </section>
      <section className="tn-sec">
        <h3 className="tn-h">
          {t("f4a.draft.captainsNow")}
          <span className="tn-h-count">{t("f4a.draft.captainsCount", { n: order.length })}</span>
        </h3>
        {order.length ? (
          <ol className="f4-capline">
            {order.map((s, i) => (
              <li key={s.id} className={"f4-capcard" + (s.id === e.me?.signupId ? " is-me" : "")}>
                <span className="f4-capcard-order">
                  <span className="f4-capcard-n">{num(i + 1)}</span>
                  {i === 0 && <span className="f4-capcard-key">{t("f4a.draft.firstPick")}</span>}
                </span>
                <span className="f4-capcard-name">{s.name}</span>
                <RatingTag r={s.rating} />
              </li>
            ))}
          </ol>
        ) : (
          <p className="tn-say">{t("f4a.draft.noCaptains", { size })}</p>
        )}
        <p className="tn-hint">{e.cut?.basis === "checked_in" ? t("f4a.draft.captainsHintClosed") : t("f4a.draft.captainsHint")}</p>
      </section>
    </div>
  );
}

// ---- the bar -----------------------------------------------------------------------------------

// the seconds the captain is on the clock, live (one tick a second, only while the draft is live), on the
// platform's clock: its deadline counts down the same on a device whose own clock is wrong
function useSecond(on: boolean): number {
  const [now, setNow] = useState(() => serverNow());
  useEffect(() => {
    if (!on) return;
    const id = window.setInterval(() => setNow(serverNow()), 1000);
    return () => window.clearInterval(id);
  }, [on]);
  return now;
}

interface BarProps {
  e: TournamentDetail;
  d: Draft;
  teams: Map<string, Team>;
  byId: Map<string, Signup>;
  mine: boolean;
  onTeams(): void;
}

function captainName(d: Draft, teamId: string, byId: Map<string, Signup>): string {
  const c = d.captains.find((x) => x.teamId === teamId);
  return (c && byId.get(c.signupId)?.name) ?? "";
}

function DraftBar({ e, d, teams, byId, mine, onTeams }: BarProps) {
  const now = useSecond(d.state === "live");
  const total = d.picks.length;
  const made = picksMade(d);
  const next = nextPick(d);
  const team = next ? teams.get(next.teamId) ?? null : null;
  if (d.state === "done")
    return (
      <div className="f4-bar is-done" role="status">
        <div className="f4-bar-count">
          <span className="f4-bar-big">{num(total)}</span>
          <span className="f4-bar-key">{t("f4a.bar.picksMade")}</span>
        </div>
        <div className="f4-bar-main">
          <p className="f4-bar-h">{t("f4a.bar.done")}</p>
          <p className="f4-bar-say">{e.stages.length ? t("f4a.bar.doneSchedule") : t("f4a.bar.doneSay")}</p>
        </div>
        <button type="button" className="tn-btn is-line is-small" onClick={onTeams}>
          <Icon name="users" className="tn-btn-icon" />
          {t("tour.act.viewTeams")}
        </button>
      </div>
    );
  const until = picksUntilMine(e);
  const after = upcomingPicks(d, 4);
  const left = d.onClock ? clockLeft(d.onClock.deadline, now) : null;
  // the pick made last, for the line under the bar's heading (the draft's moment, said once)
  const last = [...d.picks].filter((p) => p.signupId).sort((a, b) => b.n - a.n)[0] ?? null;
  const lastText = last ? t("f4a.bar.last", { team: teams.get(last.teamId)?.name ?? "", name: byId.get(last.signupId!)?.name ?? "" }) : null;
  // what a screen reader hears: the turn, once per change (never the clock's seconds)
  const turn = d.state === "paused" ? t("f4a.bar.paused") : mine ? t("f4a.bar.yourPick") : t("f4a.bar.picking", { name: next ? captainName(d, next.teamId, byId) : "" });
  return (
    <div className={"f4-bar" + (d.state === "paused" ? " is-paused" : "") + (mine ? " is-mine" : "")}>
      <span className="vh" role="status" aria-live="polite">
        {lastText ? lastText + " " : ""}
        {turn}
      </span>
      <div className="f4-bar-count">
        <span className="f4-bar-big">
          {num(next?.n ?? made + 1)}
          <span className="f4-bar-of"> / {num(total)}</span>
        </span>
        <span className="f4-bar-key">{t("f4a.bar.round", { n: next?.round ?? 1 })}</span>
      </div>
      <div className="f4-bar-main">
        {d.state === "paused" ? (
          <>
            <p className="f4-bar-h">{t("f4a.bar.paused")}</p>
            <p className="f4-bar-say">{t("f4a.bar.pausedSay")}</p>
          </>
        ) : (
          <>
            <p className="f4-bar-h">
              {mine ? (
                t("f4a.bar.yourPick")
              ) : (
                <>
                  <TeamMark team={team} size="s" />
                  <span className="f4-bar-team">{team?.name ?? ""}</span>
                </>
              )}
            </p>
            <p className="f4-bar-say">
              {mine ? t("f4a.bar.yourPickSay") : t("f4a.bar.picking", { name: next ? captainName(d, next.teamId, byId) : "" })}
              {!mine && until !== null && until > 0 && <span className="f4-bar-until">{t("f4a.bar.until", { n: until })}</span>}
            </p>
            {lastText && <p className="f4-bar-last">{lastText}</p>}
          </>
        )}
      </div>
      {d.state === "live" && d.onClock && (
        // with a time per pick: the time left, then the platform picks (amber in my own last 15 s); else the time taken
        <div className={"f4-bar-clock" + (left && mine && left.seconds <= 15 ? " is-urgent" : "")}>
          <span className="f4-bar-key">{left ? t("f4a.bar.timeLeft") : t("f4a.bar.timeTaken")}</span>
          <span className="f4-bar-time" aria-hidden="true">{left ? left.text : clockText(d.onClock.since, now)}</span>
          {left && <span className="f4-bar-auto">{t("f4a.bar.autoPick")}</span>}
        </div>
      )}
      {after.length > 0 && (
        <ol className="f4-next" aria-label={t("f4a.bar.next")}>
          <li className="f4-next-key" aria-hidden="true">
            {t("f4a.bar.next")}
          </li>
          {after.map((p) => (
            <li key={p.n} className="f4-next-pick">
              <span className="f4-next-n">{num(p.n)}</span>
              <TeamMark team={teams.get(p.teamId) ?? null} size="s" />
              <span className="vh">{teams.get(p.teamId)?.name}</span>
            </li>
          ))}
        </ol>
      )}
    </div>
  );
}

// ---- the board ---------------------------------------------------------------------------------

interface BoardProps {
  e: TournamentDetail;
  d: Draft;
  teams: Map<string, Team>;
  byId: Map<string, Signup>;
  mine: boolean;
}

// a pick made in the last few seconds: its cell fills in once (the one motion of the board)
const fresh = (p: DraftPick) => p.at !== null && serverNow() / 1000 - p.at < 4;

function Board({ e, d, teams, byId, mine }: BoardProps) {
  const cols = boardColumns(d);
  const n = rounds(d);
  const next = nextPick(d);
  const me = e.me?.signupId ?? null;
  const cell = (p: DraftPick | undefined, key: string) => {
    if (!p) return <div key={key} className="f4-cell-pick is-none" />;
    const s = p.signupId ? byId.get(p.signupId) ?? null : null;
    const on = !!next && next.n === p.n && d.state !== "done";
    return (
      <div key={key} className={"f4-pickcell" + (s ? " is-made" : "") + (on ? " is-on" : "") + (on && mine ? " is-mine" : "") + (s && fresh(p) ? " is-new" : "") + (s && s.id === me ? " is-me" : "")}>
        <span className="f4-pickcell-n">{num(p.n)}</span>
        {s ? (
          <>
            <span className="f4-pickcell-name">
              {s.name}
              {s.id === me && <span className="f4-you">{t("f4a.you")}</span>}
            </span>
            <RatingTag r={s.rating} compact />
            {p.by === "organizer" && <span className="f4-pickcell-by">{t("f4a.board.byOrganizer")}</span>}
            {p.by === "auto" && <span className="f4-pickcell-by">{t("f4a.board.auto")}</span>}
          </>
        ) : on ? (
          <span className="f4-pickcell-clock">{d.state === "paused" ? t("f4a.board.waits") : mine ? t("f4a.bar.yourPick") : t("f4a.bar.onClock")}</span>
        ) : (
          <span className="f4-pickcell-open" aria-hidden="true" />
        )}
      </div>
    );
  };
  return (
    <section className="f4-board-wrap" aria-labelledby="f4-board-h">
      <h3 className="tn-h" id="f4-board-h">
        {t("f4a.board.title")}
        <span className="tn-h-count">{t("f4a.board.count", { made: picksMade(d), total: d.picks.length })}</span>
      </h3>
      <div className="f4-board" style={{ ["--f4-cols" as string]: cols.length }} role="table" aria-label={t("f4a.board.title")}>
        <div className="f4-board-row is-head" role="row">
          <span className="f4-board-key" role="columnheader">
            <span className="vh">{t("f4a.board.round")}</span>
          </span>
          {cols.map((c) => {
            const team = teams.get(c.teamId) ?? null;
            return (
              <div key={c.teamId} className={"f4-teamhead" + (c.teamId === e.me?.draftTeamId ? " is-mine" : "")} role="columnheader">
                <TeamMark team={team} size="m" />
                <span className="f4-teamhead-name">{team?.name ?? ""}</span>
                {c.teamId === e.me?.draftTeamId && <span className="f4-yours">{t("f4a.board.yourTeam")}</span>}
              </div>
            );
          })}
        </div>
        <div className="f4-board-row is-captains" role="row">
          <span className="f4-board-key" role="rowheader">
            {t("f4a.captain")}
          </span>
          {cols.map((c) => {
            const s = byId.get(c.captain) ?? null;
            return (
              <div key={c.teamId} className={"f4-capcell" + (s && s.id === me ? " is-me" : "")} role="cell">
                <span className="f4-pickcell-name">
                  {s?.name ?? ""}
                  {s && s.id === me && <span className="f4-you">{t("f4a.you")}</span>}
                </span>
                <RatingTag r={s?.rating} compact />
              </div>
            );
          })}
        </div>
        {Array.from({ length: n }, (_, i) => i + 1).map((r) => (
          <div key={r} className={"f4-board-row" + (next && next.round === r && d.state !== "done" ? " is-current" : "")} role="row">
            <span className="f4-board-key" role="rowheader">
              <span>{t("f4a.board.roundN", { n: r })}</span>
              <Icon name={roundGoesBack(r) ? "arrow-left" : "arrow-right"} className="f4-board-dir" aria-hidden="true" />
            </span>
            {cols.map((c) => (
              <div key={c.teamId} role="cell" className="f4-board-cell">
                {cell(
                  c.cells.find((p) => p.round === r),
                  c.teamId + "-" + r
                )}
              </div>
            ))}
          </div>
        ))}
      </div>
    </section>
  );
}

// ---- the pool ----------------------------------------------------------------------------------

interface PoolProps {
  e: TournamentDetail;
  d: Draft;
  byId: Map<string, Signup>;
  mine: boolean;
  busy: boolean;
  error: ReactNode;
  onPick(n: number, signupId: string): void;
}

function Pool({ e, d, byId, mine, busy, error, onPick }: PoolProps) {
  const [chosen, setChosen] = useState<string | null>(null);
  const next = nextPick(d);
  // my pick: the pool comes into view with its first player focused (the hero and the bar fill the first screen)
  const poolRef = useRef<HTMLElement>(null);
  useEffect(() => {
    if (!mine) return;
    const timer = window.setTimeout(() => {
      const still = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
      poolRef.current?.scrollIntoView({ block: "start", behavior: still ? "auto" : "smooth" });
      poolRef.current?.querySelector<HTMLElement>("button.f4-pool-row")?.focus({ preventScroll: true });
    }, 260);
    return () => window.clearTimeout(timer);
  }, [mine, next?.n]);
  // a choice that left the pool (another pick came first, the organizer moved a player) is gone
  const pool = d.pool.map((id) => byId.get(id)).filter((s): s is Signup => !!s);
  const choice = chosen && d.pool.includes(chosen) ? byId.get(chosen) ?? null : null;
  useEffect(() => {
    if (!mine) setChosen(null);
  }, [mine]);
  // my team so far, on my pick (on a phone the board is under the pool)
  const own = e.teams.find((x) => x.id === e.me?.draftTeamId) ?? null;
  const ownTeam = own ? own.roster.map((r) => r.name).join(", ") : "";
  const reserve = d.reserve.map((id) => byId.get(id)).filter((s): s is Signup => !!s);
  const me = e.me?.signupId ?? null;
  return (
    <aside className="f4-pool" aria-labelledby="f4-pool-h" ref={poolRef}>
      <h3 className="tn-h2" id="f4-pool-h">
        {t("f4a.pool.title")}
        <span className="f4-pool-count">{num(pool.length)}</span>
      </h3>
      {mine && ownTeam && <p className="f4-pool-say">{t("f4a.pool.yourTeam", { names: ownTeam })}</p>}
      {pool.length ? (
        <ol className="f4-pool-rows">
          {pool.map((s) =>
            mine ? (
              <li key={s.id}>
                <button type="button" className={"f4-pool-row is-choice" + (choice?.id === s.id ? " is-on" : "")} aria-pressed={choice?.id === s.id} onClick={() => setChosen(choice?.id === s.id ? null : s.id)}>
                  <span className="f4-pool-name">{s.name}</span>
                  <RatingTag r={s.rating} />
                </button>
              </li>
            ) : (
              <li key={s.id} className={"f4-pool-row" + (s.id === me ? " is-me" : "")}>
                <span className="f4-pool-name">
                  {s.name}
                  {s.id === me && <span className="f4-you">{t("f4a.you")}</span>}
                </span>
                <RatingTag r={s.rating} />
                <span className="f4-pool-pos">{t("f4a.pool.signed", { n: s.position })}</span>
              </li>
            )
          )}
        </ol>
      ) : (
        <p className="tn-say">{t("f4a.pool.empty")}</p>
      )}
      {mine && (
        <div className="f4-pool-act">
          <button type="button" className="tn-btn is-solid is-wide" disabled={!choice || busy || !next} onClick={() => choice && next && onPick(next.n, choice.id)}>
            {choice && <Icon name="check" className="tn-btn-icon" />}
            {busy ? t("tour.act.wait") : choice ? t("f4a.pool.pickName", { name: choice.name }) : t("f4a.pool.pickNone")}
          </button>
          {error}
        </div>
      )}
      {reserve.length > 0 && (
        <div className="f4-reserve">
          <h4 className="f4-group-h">{t("f4a.group.reserve")}</h4>
          <p className="tn-hint">{t("f4a.pool.reserveSay")}</p>
          <ol className="f4-pool-rows is-reserve">
            {reserve.map((s) => (
              <li key={s.id} className={"f4-pool-row" + (s.id === me ? " is-me" : "")}>
                <span className="f4-pool-name">{s.name}</span>
                <RatingTag r={s.rating} compact />
                <span className="f4-pool-pos">{t("f4a.pool.signed", { n: s.position })}</span>
              </li>
            ))}
          </ol>
        </div>
      )}
    </aside>
  );
}
