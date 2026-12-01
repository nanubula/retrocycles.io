// Pickup matches: the Replays page's second section (RecentGames.tsx holds the frame, the
// section switch and the plate's FIND for a player). Public replays of the matches in our pickup
// rooms, for anyone, with no sign-in (platform/pickupReplays.ts, pickupModel.ts):
// - The context line: the mode filter as the browser's tabs (ALL, FORTRESS, TEAM SUMO, SUMOBAR).
// - The board: the matches newest first under a head for each day (TODAY, YESTERDAY, SEP 30; it stays
//   at the top while its rows scroll). A row: the time of day (and the mode under ALL), the result as
//   its main thing with every player by team (pickupModel rowShape): two teams a line each, the winner
//   first (the name, the score, the players); more teams a column each in finishing order, WON on the
//   winner; a free for all the players by place, each in their cycle's colour. A team's score and its
//   players take the team's colour; the searched player ink and a line. Then the length over the rounds, CLOSE when the match was close
//   (isClose). More rows come at the list's end (LOAD MORE, or when the end comes into view).
// - The details: the mode and the time, the scoreline large; each team a block under a 1px rule in its
//   colour with its players by points (K, D, PTS when the platform has them; the top scorer marked); a
//   free for all has the winner large and the players by place in one table (K, D, SCORE);
//   the rounds as a strip, one cell a round in the winner's colour, as wide as the round was long
//   (Left / Right along it; a cell watches from that round); WATCH, and COPY LINK (/pickup/<id>, the
//   match in the viewer for anyone with the link).
// - Too many reads from this network (429): a calm message and TRY AGAIN, in the board or at its end.
// - Keys (App hands them here through RecentGames): Up/Down along the rows, Home / End, Enter watches.
// - A phone: the board alone; a row opens its details full width, BACK goes to the list.
import { forwardRef, useCallback, useEffect, useImperativeHandle, useRef, useState, type CSSProperties, type KeyboardEvent as ReactKeyboardEvent } from "react";
import {
  dayGroups,
  finishOrder,
  inkOf,
  isClose,
  matchSeconds,
  nameHas,
  PICKUP_MODES,
  pickupModeOf,
  placesOf,
  playerQuery,
  rowShape,
  statsOrder,
  stripShares,
  topScorer,
  type PickupFilter,
  type PickupMatch,
  type PickupMode,
  type PickupRound,
  type PickupTeam
} from "../platform/pickupModel";
import { pickupLink, usePickupDetail, type PickupListHandle, type PickupSource } from "../platform/pickupReplays";
import { clockText } from "../platform/history";
import { recordTeamColour } from "./tournaments/history/replay/pure";
import { Icon } from "./Icons";
import { stripColors } from "./Colored";
import { copyText, dayHead, timeWords, whenWords } from "./RecentGames";
import { num, t, type PlainKey } from "../i18n";
import { linkCopied } from "../platform/shareEvents";

// a screen without a pointer that hovers (a phone): a press on a round watches it
const TOUCH = typeof matchMedia === "function" && matchMedia("(hover: none)").matches;

export interface PickupHandle {
  key(e: KeyboardEvent): boolean;
  focusList(): void;
}

const MODE_KEY: Record<PickupMode, PlainKey> = {
  fort: "recent.mode.fortress",
  tst: "recent.mode.teamsumo",
  sbt: "recent.mode.sumobar"
};

export function pickupModeWord(mode: string | null): string | null {
  const m = pickupModeOf(mode);
  return m ? t(MODE_KEY[m]) : null;
}

// a team in a few letters: "Team blue" as "blue"
function shortName(name: string): string {
  const plain = stripColors(name).trim();
  return plain.replace(/^team\s+/i, "") || plain;
}

// the team's colour in the game, for its numerals, rule and round cells: a player's own (sumobar: the
// platform gives their cycle's colour), else by the team's name; a team with neither stays in ink
function teamStyle(x: Pick<PickupTeam, "name" | "color"> | null | undefined): CSSProperties | undefined {
  const c = !x ? null : x.color ? inkOf(x.color) : recordTeamColour(x.name);
  return c ? ({ "--team": c } as CSSProperties) : undefined;
}

const scoreText = (x: { score: number | null }) => (x.score === null ? "–" : num(x.score));

// the result in words, for a screen reader: "Team blue won. Team blue 200, Team gold 104."
function resultWords(order: PickupTeam[]): string {
  const won = order[0]?.won ? t("pickup.teamWon", { team: stripColors(order[0].name) }) + " " : "";
  return won + order.map((x) => stripColors(x.name) + " " + scoreText(x)).join(", ") + ".";
}

// The scoreline: two teams "BLUE 200 – 104 GOLD", the winner's side in ink, the loser's dimmed;
// three or more in finishing order, the winner with WON. The numerals take their team's colour.
export function Scoreline({ teams, big = false }: { teams: PickupTeam[]; big?: boolean }) {
  const order = finishOrder(teams);
  const lead = order[0]?.won ? order[0] : null;
  const cls = "pk-line" + (big ? " is-big" : "") + (order.length === 2 ? " is-two" : " is-many");
  return (
    <span className={cls}>
      <span className="pk-sr">{resultWords(order)}</span>
      <span className="pk-line-look" aria-hidden="true">
        {order.length === 2 ? (
          <>
            <span className={"pk-side" + (lead ? " is-lead" : "")} style={teamStyle(order[0])}>
              <span className="pk-side-name">{shortName(order[0].name)}</span>
              <span className="pk-num">{scoreText(order[0])}</span>
            </span>
            <span className="pk-dash">–</span>
            <span className={"pk-side is-end" + (lead ? " is-trail" : "")} style={teamStyle(order[1])}>
              <span className="pk-num">{scoreText(order[1])}</span>
              <span className="pk-side-name">{shortName(order[1].name)}</span>
            </span>
          </>
        ) : (
          order.map((x, i) => (
            <span key={x.name + i} className={"pk-side" + (x === lead ? " is-lead" : lead ? " is-trail" : "")} style={teamStyle(x)}>
              <span className="pk-side-name">{shortName(x.name)}</span>
              <span className="pk-num">{scoreText(x)}</span>
              {x === lead && <span className="pk-won">{t("pickup.won")}</span>}
            </span>
          ))
        )}
      </span>
    </span>
  );
}

interface PickupMatchesProps {
  open: boolean;
  source: PickupSource;
  handle: PickupListHandle;
  filter: PickupFilter;
  onMode(mode: PickupMode | null): void;
  onClearSearch(): void;
  canWatch: boolean;
  focus: string | null;
  onFocus(id: string): void;
  detail: boolean; // a phone: the details instead of the list
  onDetail(on: boolean): void;
  onWatch(m: PickupMatch, round: number): void;
}

export const PickupMatches = forwardRef<PickupHandle, PickupMatchesProps>(function PickupMatches(
  { open, source, handle, filter, onMode, onClearSearch, canWatch, focus, onFocus, detail, onDetail, onWatch },
  ref
) {
  const { list, more, retry } = handle;
  const matches = list.matches;
  const now = matches.find((m) => m.id === focus) ?? matches[0] ?? null;
  const listRef = useRef<HTMLDivElement>(null);
  const scrollRef = useRef<HTMLDivElement>(null);
  const endRef = useRef<HTMLDivElement>(null);
  const query = playerQuery(filter.player);

  const focusRow = useCallback(
    (id: string) => {
      onFocus(id);
      requestAnimationFrame(() => listRef.current?.querySelector<HTMLElement>('[data-id="' + CSS.escape(id) + '"]')?.focus({ preventScroll: false }));
    },
    [onFocus]
  );

  // the list's end in view: the next page (once per page; a failed read waits for TRY AGAIN)
  useEffect(() => {
    const end = endRef.current;
    if (!end || !open || !list.next || list.more !== "idle") return;
    const seen = new IntersectionObserver((xs) => xs.some((x) => x.isIntersecting) && more(), { root: scrollRef.current, rootMargin: "0px 0px 240px 0px" });
    seen.observe(end);
    return () => seen.disconnect();
  }, [open, list.next, list.more, more, matches.length]);

  useImperativeHandle(
    ref,
    () => ({
      key(e: KeyboardEvent) {
        if (e.key === "Escape" && detail) {
          e.preventDefault();
          onDetail(false);
          if (now) focusRow(now.id);
          return true;
        }
        if (!listRef.current?.contains(document.activeElement) || !matches.length) return false;
        const at = Math.max(0, matches.findIndex((m) => m.id === now?.id));
        let to = -1;
        if (e.key === "ArrowDown") {
          to = Math.min(matches.length - 1, at + 1);
          if (at === matches.length - 1 && list.next && list.more === "idle") more();
        } else if (e.key === "ArrowUp") to = Math.max(0, at - 1);
        else if (e.key === "Home") to = 0;
        else if (e.key === "End") to = matches.length - 1;
        else if (e.key === "Enter") {
          if (!now) return false;
          e.preventDefault();
          // a client that cannot play: the details, with the reason
          if (canWatch) onWatch(now, 0);
          else onDetail(true);
          return true;
        }
        if (to < 0) return false;
        e.preventDefault();
        focusRow(matches[to].id);
        return true;
      },
      focusList() {
        const id = now?.id;
        if (id) focusRow(id);
      }
    }),
    [detail, onDetail, now, focusRow, matches, list.next, list.more, more, canWatch, onWatch]
  );

  const board = (() => {
    if (list.status === "idle" || list.status === "loading")
      return (
        <div className="sb-none rg-none">
          <p className="sb-none-say" role="status">
            {t("pickup.loading")}
          </p>
        </div>
      );
    if (list.status === "limited" || list.status === "failed")
      return (
        <div className="sb-none rg-none">
          <h3 className="sb-none-h">{list.status === "limited" ? t("pickup.limitedH") : t("pickup.failedH")}</h3>
          <p className="sb-none-say">{list.status === "limited" ? t("pickup.limitedSay") : t("pickup.failedSay")}</p>
          <button type="button" className="sb-act" onClick={retry}>
            {t("pickup.retry")}
          </button>
        </div>
      );
    if (!matches.length)
      return (
        <div className="sb-none rg-none">
          <h3 className="sb-none-h">{query ? t("pickup.noneFoundH") : filter.mode ? t("pickup.noneModeH", { mode: t(MODE_KEY[filter.mode]) }) : t("pickup.noneH")}</h3>
          <p className="sb-none-say">{query ? t("pickup.noneFoundSay", { name: query }) : t("pickup.noneSay")}</p>
          {(query || filter.mode) && (
            <div className="rg-none-acts">
              {query && (
                <button type="button" className="sb-act" onClick={onClearSearch}>
                  {t("pickup.clearSearch")}
                </button>
              )}
              {filter.mode && (
                <button type="button" className={"sb-act" + (query ? " is-quiet" : "")} onClick={() => onMode(null)}>
                  {t("pickup.allModes")}
                </button>
              )}
            </div>
          )}
        </div>
      );
    const days = dayGroups(matches, (m) => m.startedAt * 1000);
    return (
      <div className="rg-list pk-scroll" ref={scrollRef}>
        <div className="pk-rows" ref={listRef} role="listbox" aria-label={t("pickup.list")}>
          {days.map((g) => {
            const head = dayHead(g);
            return (
              <div key={g.day} className="rg-day" role="group" aria-label={head}>
                <div className="rg-day-h" aria-hidden="true">
                  {head}
                </div>
                {g.items.map((m) => (
                  <MatchRow key={m.id} m={m} on={m.id === now?.id} query={query} showMode={!filter.mode} canWatch={canWatch} onFocus={onFocus} onDetail={onDetail} onWatch={onWatch} />
                ))}
              </div>
            );
          })}
        </div>
        <div className="pk-end" aria-live="polite">
          <div ref={endRef} />
          {list.more === "loading" ? (
            <p className="pk-end-say" role="status">
              {t("pickup.loadingMore")}
            </p>
          ) : list.more === "limited" || list.more === "failed" ? (
            <>
              <p className="pk-end-say">{list.more === "limited" ? t("pickup.limitedSay") : t("pickup.moreFailed")}</p>
              <button type="button" className="sb-act pk-more" onClick={retry}>
                {t("pickup.retry")}
              </button>
            </>
          ) : list.next ? (
            <button type="button" className="sb-act pk-more" onClick={more}>
              {t("pickup.loadMore")}
            </button>
          ) : (
            <p className="pk-end-say">{t("pickup.noMore")}</p>
          )}
        </div>
      </div>
    );
  })();

  return (
    <>
      <div className="rg-context pk-context has-tabs">
        <div className="sb-scopes rg-tabs" role="group" aria-label={t("pickup.modes")}>
          {[null, ...PICKUP_MODES].map((x) => (
            <button key={x ?? "all"} type="button" aria-pressed={filter.mode === x} className={"sb-tab" + (filter.mode === x ? " is-on" : "")} onClick={() => onMode(x)}>
              {x ? t(MODE_KEY[x]) : t("pickup.all")}
            </button>
          ))}
        </div>
      </div>

      <div className="sb-main rg-main">
        <section className="sb-board rg-board" aria-label={t("pickup.list")} aria-busy={list.status === "loading" || undefined}>
          {board}
        </section>
        <aside className="sb-detail rg-detail" aria-label={t("pickup.detail")}>
          {now && list.status === "ready" && <MatchDetails key={now.id} m={now} source={source} query={query} canWatch={canWatch} onWatch={(round) => onWatch(now, round)} />}
        </aside>
      </div>
    </>
  );
});

// ---- a row --------------------------------------------------------------------------------------

interface MatchRowProps {
  m: PickupMatch;
  on: boolean;
  query: string;
  showMode: boolean;
  canWatch: boolean;
  onFocus(id: string): void;
  onDetail(on: boolean): void;
  onWatch(m: PickupMatch, round: number): void;
}

function MatchRow({ m, on, query, showMode, canWatch, onFocus, onDetail, onWatch }: MatchRowProps) {
  const mode = showMode ? pickupModeWord(m.mode) : null;
  return (
    <div
      data-id={m.id}
      className={"rg-row pk-row" + (on ? " is-on" : "")}
      role="option"
      aria-selected={on}
      tabIndex={on ? 0 : -1}
      onFocus={() => onFocus(m.id)}
      onClick={() => {
        onFocus(m.id);
        onDetail(true);
      }}
      onDoubleClick={() => canWatch && onWatch(m, 0)}
    >
      <span className="pk-at">
        <span className="pk-time">{timeWords(m.startedAt * 1000)}</span>
        {mode && <span className="pk-mode">{mode}</span>}
      </span>
      <RowTeams teams={m.teams} query={query} />
      <span className="pk-len">
        <span className="pk-clock">{clockText(matchSeconds(m))}</span>
        <span className="pk-rounds">{t("pickup.rounds", { n: m.rounds })}</span>
        {isClose(m.teams) && <span className="pk-close">{t("pickup.close")}</span>}
      </span>
    </div>
  );
}

// the row's teams in words, for a screen reader: "Team blue won. Team blue 200: Nova, Hex. ..."
function teamsWords(order: PickupTeam[]): string {
  const won = order[0]?.won ? t("pickup.teamWon", { team: stripColors(order[0].name) }) + " " : "";
  return won + order.map((x) => stripColors(x.name) + " " + scoreText(x) + (x.players.length ? ": " + x.players.map(stripColors).join(", ") : "") + ".").join(" ");
}

// the row's teams and all their players: lines, columns or places (pickupModel rowShape)
function RowTeams({ teams, query }: { teams: PickupTeam[]; query: string }) {
  const order = finishOrder(teams);
  const shape = rowShape(teams);
  const lead = order[0]?.won ? order[0] : null;
  const places = shape === "places" ? placesOf(order) : [];
  const player = (p: string, k: number) => (
    <span key={k} className={"pk-player" + (nameHas(p, query) ? " is-hit" : "")}>
      {stripColors(p)}
    </span>
  );
  return (
    <span className={"pk-teams is-" + shape}>
      <span className="pk-sr">{teamsWords(order)}</span>
      {order.map((x, i) => (
        <span key={x.name + i} className={"pk-team" + (x === lead ? " is-lead" : lead ? " is-trail" : "")} style={teamStyle(x)} aria-hidden="true">
          {shape === "places" ? (
            <>
              <span className="pk-place">{num(places[i])}</span>
              {player(x.players[0] ?? shortName(x.name), 0)}
              <span className="pk-num">{scoreText(x)}</span>
            </>
          ) : (
            <>
              <span className="pk-team-h">
                <span className="pk-side-name">{shortName(x.name)}</span>
                <span className="pk-num">{scoreText(x)}</span>
                {shape === "columns" && x === lead && <span className="pk-won">{t("pickup.won")}</span>}
              </span>
              <span className="pk-team-players">{x.players.map(player)}</span>
            </>
          )}
        </span>
      ))}
    </span>
  );
}

// ---- the details --------------------------------------------------------------------------------

interface MatchDetailsProps {
  m: PickupMatch;
  source: PickupSource;
  query: string;
  canWatch: boolean;
  onWatch(round: number): void;
}

// also a pickup match of the player in Recent games (RecentGames.tsx)
export function MatchDetails({ m, source, query, canWatch, onWatch }: MatchDetailsProps) {
  const { detail, retry } = usePickupDetail(source, m);
  const got = detail && typeof detail === "object" ? detail : null;
  // the details' match carries the players' numbers; the list's has none
  const teams = got && got.match.teams.length ? got.match.teams : m.teams;
  const order = finishOrder(teams);
  const top = topScorer(teams);
  const mode = pickupModeWord(m.mode);
  const places = rowShape(teams) === "places";
  return (
    <div className="sb-d rg-d pk-d">
      <p className="rg-d-sub pk-d-sub">{[mode, whenWords(m.startedAt * 1000)].filter(Boolean).map((x, i) => <span key={i}>{x}</span>)}</p>
      <h3 className="pk-d-h">
        {places ? <PlaceLead order={order} /> : <Scoreline teams={teams} big />}
        {isClose(teams) && <span className="pk-close">{t("pickup.close")}</span>}
      </h3>

      <div className="sb-d-body rg-d-body">
        {places ? (
          <PlaceTable order={order} query={query} />
        ) : (
          <div className={"pk-tms" + (order.length > 2 ? " is-many" : "")}>
            {order.map((x, i) => (
              <TeamBlock key={x.name + i} x={x} lead={i === 0 && x.won} top={top} query={query} />
            ))}
          </div>
        )}

        <h4 className="sb-roster-h pk-d-rounds-h">
          {t("recent.d.roundsHead")} <span className="sb-roster-n">{num(got ? got.rounds.length : m.rounds)}</span>
        </h4>
        {detail === "failed" || detail === "limited" || detail === "gone" ? (
          <div className="pk-d-fail">
            <p className="sb-d-quiet">{detail === "limited" ? t("pickup.limitedSay") : detail === "gone" ? t("pickup.d.gone") : t("recent.d.roundsFailed")}</p>
            {detail !== "gone" && (
              <button type="button" className="rg-line-act" onClick={retry}>
                {t("pickup.retry")}
              </button>
            )}
          </div>
        ) : got && got.rounds.length ? (
          <RoundStrip rounds={got.rounds} order={order} canWatch={canWatch} onWatch={onWatch} />
        ) : (
          <div className="pk-strip is-wait" aria-hidden="true">
            {Array.from({ length: Math.max(1, m.rounds) }, (_, i) => (
              <span key={i} className="pk-cell" />
            ))}
          </div>
        )}
      </div>

      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        <div className="rg-d-row pk-acts">
          <button type="button" className="sb-join rg-watch-act" disabled={!canWatch} onClick={() => onWatch(0)}>
            {t("recent.watch")}
          </button>
          <CopyLink id={m.id} />
        </div>
      </div>
    </div>
  );
}

// the match's link on the clipboard; a browser that refuses it: the address to copy by hand
function CopyLink({ id }: { id: string }) {
  const url = pickupLink(id);
  const [state, setState] = useState<"copied" | "refused" | null>(null);
  useEffect(() => {
    if (state !== "copied") return;
    const timer = window.setTimeout(() => setState(null), 2200);
    return () => window.clearTimeout(timer);
  }, [state]);
  const done = state === "copied";
  return (
    <>
      <button type="button" className={"sb-bookmark rg-copy" + (done ? " is-on" : "")} aria-live="polite" onClick={() => void copyText(url, null).then((ok) => (setState(ok ? "copied" : "refused"), ok && linkCopied("pickup")))}>
        <Icon name={done ? "check" : "link"} className="sb-bookmark-icon" />
        {done ? t("recent.sh.copied") : t("pickup.d.link")}
      </button>
      {state === "refused" && (
        <label className="dc-well rg-link-well pk-link-well">
          <input readOnly autoFocus value={url} aria-label={t("recent.sh.url")} onFocus={(e) => e.currentTarget.select()} spellCheck={false} />
        </label>
      )}
    </>
  );
}

// a free for all's player: the team's one player, else the team's name
const soloName = (x: PickupTeam) => stripColors(x.players[0] ?? shortName(x.name));

// a free for all's first place, large
function PlaceLead({ order }: { order: PickupTeam[] }) {
  const x = order[0];
  return (
    <span className="pk-line is-big is-place" style={teamStyle(x)}>
      <span className={"pk-side" + (x.won ? " is-lead" : "")}>
        <span className="pk-place-name">{soloName(x)}</span>
        <span className="pk-num">{scoreText(x)}</span>
        {x.won && <span className="pk-won">{t("pickup.won")}</span>}
      </span>
    </span>
  );
}

// a free for all's players by place: K and D when the platform has them, the score
function PlaceTable({ order, query }: { order: PickupTeam[]; query: string }) {
  const places = placesOf(order);
  const stats = order.map((x) => x.stats?.[0] ?? null);
  const full = stats.some(Boolean);
  return (
    <table className={"pk-tm-table pk-place-table" + (full ? "" : " is-bare")}>
      <thead>
        <tr>
          <th scope="col">
            <span className="pk-sr">{t("pickup.d.player")}</span>
          </th>
          {full && (
            <>
              <th scope="col" data-tip={t("pickup.d.killsLong")}>
                {t("pickup.d.kills")}
              </th>
              <th scope="col" data-tip={t("pickup.d.deathsLong")}>
                {t("pickup.d.deaths")}
              </th>
            </>
          )}
          <th scope="col">{t("recent.result.score")}</th>
        </tr>
      </thead>
      <tbody>
        {order.map((x, i) => {
          const s = stats[i];
          return (
            <tr key={x.name + i} className={(nameHas(soloName(x), query) ? "is-hit" : "") + (i === 0 && x.won ? " is-won is-top" : "")} style={teamStyle(x)}>
              <th scope="row">
                <span className="pk-place">{num(places[i])}</span>
                <span className="pk-tm-who">{soloName(x)}</span>
              </th>
              {full && (
                <>
                  <td>{s?.kills == null ? "–" : num(s.kills)}</td>
                  <td>{s?.deaths == null ? "–" : num(s.deaths)}</td>
                </>
              )}
              <td>{scoreText(x)}</td>
            </tr>
          );
        })}
      </tbody>
    </table>
  );
}

// a team: a rule in its colour, its name, WON, its score; its players by points (K, D, PTS), else
// their names
function TeamBlock({ x, lead, top, query }: { x: PickupTeam; lead: boolean; top: string | null; query: string }) {
  const stats = x.stats ? statsOrder(x.stats) : null;
  return (
    <section className={"pk-tm" + (lead ? " is-won" : "")} style={teamStyle(x)} aria-label={stripColors(x.name)}>
      <p className="pk-tm-h">
        <span className="pk-tm-name">{shortName(x.name)}</span>
        {lead && <span className="pk-tm-won">{t("pickup.won")}</span>}
        <span className="pk-tm-score">{scoreText(x)}</span>
      </p>
      {stats ? (
        <table className="pk-tm-table">
          <thead>
            <tr>
              <th scope="col">
                <span className="pk-sr">{t("pickup.d.player")}</span>
              </th>
              <th scope="col" data-tip={t("pickup.d.killsLong")}>
                {t("pickup.d.kills")}
              </th>
              <th scope="col" data-tip={t("pickup.d.deathsLong")}>
                {t("pickup.d.deaths")}
              </th>
              <th scope="col" data-tip={t("pickup.d.pointsLong")}>
                {t("pickup.d.points")}
              </th>
            </tr>
          </thead>
          <tbody>
            {stats.map((s, k) => (
              <tr key={s.name + k} className={(nameHas(s.name, query) ? "is-hit" : "") + (s.name === top ? " is-top" : "")}>
                <th scope="row">
                  <span className="pk-tm-who">{stripColors(s.name)}</span>
                  {s.name === top && <span className="pk-top">{t("pickup.d.top")}</span>}
                </th>
                <td>{s.kills === null ? "–" : num(s.kills)}</td>
                <td>{s.deaths === null ? "–" : num(s.deaths)}</td>
                <td>{s.points === null ? "–" : num(s.points)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      ) : (
        <p className="pk-d-names">
          {x.players.map((p, k) => (
            <span key={k} className={nameHas(p, query) ? "is-hit" : undefined}>
              {stripColors(p)}
            </span>
          ))}
        </p>
      )}
    </section>
  );
}

// ---- the rounds as a strip ----------------------------------------------------------------------

// a round's scores in the match's finishing order
function roundScores(r: PickupRound, order: PickupTeam[]): { team: string; score: number | null }[] {
  return order.map((x) => ({ team: x.name, score: r.scores.find((s) => s.team === x.name)?.score ?? null }));
}

function roundLabel(r: PickupRound, i: number, order: PickupTeam[]): string {
  const scores = roundScores(r, order);
  const score =
    scores.length === 2 && scores.every((s) => s.score !== null)
      ? t("pickup.d.to", { a: num(scores[0].score as number), b: num(scores[1].score as number) })
      : scores
          .filter((s) => s.score !== null)
          .map((s) => stripColors(s.team) + " " + num(s.score as number))
          .join(", ");
  const parts = [t("recent.d.round", { n: i + 1 }), r.winner ? t("pickup.teamWon", { team: stripColors(r.winner) }) : null, clockText(matchSeconds(r)), score || null];
  return parts.filter(Boolean).join(", ");
}

interface RoundStripProps {
  rounds: PickupRound[];
  order: PickupTeam[];
  canWatch: boolean;
  onWatch(round: number): void;
}

function RoundStrip({ rounds, order, canWatch, onWatch }: RoundStripProps) {
  const shares = stripShares(rounds.map(matchSeconds));
  const [stop, setStop] = useState(0); // the cell the Tab key reaches
  const [at, setAt] = useState<number | null>(null); // the cell under the pointer or the focus
  const cells = useRef<(HTMLButtonElement | null)[]>([]);
  const move = (e: ReactKeyboardEvent, i: number) => {
    let to = -1;
    if (e.key === "ArrowRight") to = Math.min(rounds.length - 1, i + 1);
    else if (e.key === "ArrowLeft") to = Math.max(0, i - 1);
    else if (e.key === "Home") to = 0;
    else if (e.key === "End") to = rounds.length - 1;
    if (to < 0) return;
    e.preventDefault();
    e.stopPropagation();
    setStop(to);
    cells.current[to]?.focus();
  };
  const r = at === null ? null : rounds[at];
  // the team by the round's word for it
  const teamOf = (name: string | null) => (name === null ? null : order.find((x) => x.name === name) ?? { name });
  return (
    <div className="pk-rounds-view" onPointerLeave={() => setAt(null)}>
      <div className="pk-strip" role="group" aria-label={t("pickup.d.strip")}>
        {rounds.map((x, i) => (
          <button
            key={x.id}
            ref={(el) => {
              cells.current[i] = el;
            }}
            type="button"
            className={"pk-cell" + (teamStyle(teamOf(x.winner)) ? " is-won" : "") + (at === i ? " is-at" : "")}
            style={{ ...teamStyle(teamOf(x.winner)), flexGrow: shares[i] }}
            tabIndex={i === stop ? 0 : -1}
            aria-label={roundLabel(x, i, order)}
            aria-disabled={!canWatch || undefined}
            onClick={() => canWatch && onWatch(i)}
            onKeyDown={(e) => move(e, i)}
            onFocus={() => {
              setStop(i);
              setAt(i);
            }}
            onBlur={() => setAt((v) => (v === i ? null : v))}
            onPointerEnter={() => setAt(i)}
          />
        ))}
      </div>
      <p className="pk-readout" aria-hidden="true">
        {r ? (
          <>
            <span className="pk-readout-n">{t("recent.d.round", { n: (at as number) + 1 })}</span>
            {r.winner && (
              <span className="pk-readout-won" style={teamStyle(teamOf(r.winner))}>
                {t("pickup.teamWon", { team: shortName(r.winner) })}
              </span>
            )}
            <span className="pk-readout-len">{clockText(matchSeconds(r))}</span>
            <span className={"pk-readout-score" + (order.length === 2 ? " is-two" : "")}>
              {roundScores(r, order).map((s, k) => (
                <span key={k} className="pk-num" style={teamStyle(teamOf(s.team))}>
                  {s.score === null ? "–" : num(s.score)}
                </span>
              ))}
            </span>
          </>
        ) : (
          <span className="pk-readout-say">{!canWatch ? t("pickup.d.stripSayNoPlayer") : TOUCH ? t("pickup.d.stripSayTouch") : t("pickup.d.stripSay")}</span>
        )}
      </p>
    </div>
  );
}
