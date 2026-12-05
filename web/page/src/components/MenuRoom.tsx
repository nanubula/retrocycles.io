// The Esc menu's room panel (GameMenu.tsx): who is here, by team, in as many columns as the screen's height asks for
// (menuRoom.ts), so the menu's lanes never leave the screen. A team's head: its swatch, name, player count, the
// team's score; the player's own team in ink with YOUR TEAM, its rows on a lifted ground. A player's row: their swatch,
// name, YOU / BOT, score; a press opens their card (home) or nothing (the TEAMS view).
// With a team choice (`choice`: the player on no team at home, or the TEAMS view) the heads carry JOIN (TeamBar.tsx's
// words and acts: WAIT on a full team, JOINING, WAITING, NEXT ROUND, YOUR TEAM; the server's answer under the columns,
// STOP WAITING while it keeps a wish for a full team), then NEW TEAM where the game has it, and the view's own SPECTATE
// and BACK. The game-drawn menu draws the same panel (src/tron/gHudMenuSort.cpp).
import { useEffect, useLayoutEffect, useRef, useState, type ReactNode } from "react";
import type { AaPlayer, AaTeam } from "../aa/types";
import { roomColumns, roomGroups, roomRows, type RoomRow } from "../menuRoom";
import { chosen, goOf, pickSay, sayOf, stopWaitOf, type TeamChoice } from "./TeamBar";
import { mayWish } from "../teamPick";
import { num, t } from "../i18n";

// the game's 0-15 colour as CSS
function rgbOf(c: [number, number, number]): string {
  const [r, g, b] = c.map((x) => Math.round((Math.max(0, Math.min(15, x)) * 255) / 15));
  return `rgb(${r}, ${g}, ${b})`;
}

// first-minute.css' measures, in u: a column and the gap between two; the menu's margins, the actions panel, the gaps,
// the way out and the panel's padding and head for the first render, before the menu can be measured
const COL_U = 300;
const COL_GAP_U = 22;
const GUESS_EXTRA_U = 2 * 40 + 2 * 22 + 56;
const GUESS_BESIDE_U = 2 * 40 + 340 + 2 * 8 + 96 + 2 * 24;

// the page's unit (faces.css --u)
function unitOf(width: number): number {
  return Math.max(0.8, Math.min(1.25, 0.000651 * width));
}

function useWindow(): { w: number; h: number } {
  const [size, setSize] = useState(() => ({ w: window.innerWidth, h: window.innerHeight }));
  useEffect(() => {
    const on = () => setSize({ w: window.innerWidth, h: window.innerHeight });
    window.addEventListener("resize", on);
    return () => window.removeEventListener("resize", on);
  }, []);
  return size;
}

interface MenuRoomProps {
  players: AaPlayer[];
  teams: AaTeam[];
  title: string;
  room: string;
  count?: number; // the head's number: the players (home) or the teams (the TEAMS view)
  // the team choice: JOIN on the heads
  choice?: TeamChoice | null;
  // a press on a player's row (home: their card); none: the rows are not acts
  onPlayer?: ((id: number) => void) | null;
  // the room panel beside the actions (home), or alone in their place (the TEAMS view)
  alone?: boolean;
  // acts under the columns (the TEAMS view: SPECTATE, BACK)
  foot?: ReactNode;
  id?: string;
  labelId: string;
}

export function MenuRoom({ players, teams, title, room, choice, onPlayer, alone = false, foot, count, id, labelId }: MenuRoomProps) {
  const { w, h } = useWindow();
  const join = !!choice && choice.step === "teams";
  const groups = roomGroups(players, join ? choice!.teams : teams, join);
  const rows = roomRows(groups);
  const answer = join ? pickSay(choice!.pick) : null;
  const u = unitOf(w);
  const narrow = w <= 760;
  // the room the columns have, measured on the menu as it stands (in u): the menu's height less the panel's own padding,
  // head, line on why, answer and acts; its width less the panels and the way out beside it
  const panelRef = useRef<HTMLElement | null>(null);
  const colsRef = useRef<HTMLDivElement | null>(null);
  const [space, setSpace] = useState<{ fit: number; wide: number } | null>(null);
  useLayoutEffect(() => {
    const panel = panelRef.current;
    const colsEl = colsRef.current;
    const gm = panel?.closest<HTMLElement>(".gm");
    if (!panel || !colsEl || !gm || !gm.clientHeight) return;
    const row = panel.parentElement;
    let beside = 0;
    if (row)
      for (const el of Array.from(row.children) as HTMLElement[]) if (el !== panel && el.offsetWidth) beside += el.offsetWidth + 8 * u;
    const fit = (gm.clientHeight - (panel.offsetHeight - colsEl.offsetHeight)) / u;
    const wide = (gm.clientWidth - beside - (panel.offsetWidth - colsEl.offsetWidth)) / u;
    if (!space || Math.abs(space.fit - fit) > 2 || Math.abs(space.wide - wide) > 2) setSpace({ fit, wide });
  });
  const fit = space ? space.fit : h / u - GUESS_EXTRA_U - (join ? 64 + (choice!.onNew ? 56 : 0) : 0);
  const wide = space ? space.wide : w / u - (alone ? GUESS_BESIDE_U - 348 : GUESS_BESIDE_U);
  const most = narrow ? 1 : Math.max(1, Math.min(3, Math.floor((wide + COL_GAP_U) / (COL_U + COL_GAP_U))));
  // a few u to spare: the browser rounds each row to whole pixels
  const cols = roomColumns(rows, fit - 6, most);

  const head = (row: Extract<RoomRow, { kind: "head" }>, first: boolean) => {
    const team = row.group.team!;
    const game = team.team;
    const own = team.own;
    const on = !!choice && !!game && chosen(choice, game);
    const can = join && !!game && !own && (mayWish(game, choice!.current) || on);
    const state = join && game && (own || on) ? goOf(choice!, game) : own ? t("game.teams.yours") : null;
    return (
      <li key={"t" + (team.id ?? "none")} className={"rm-head" + (own ? " is-own" : "") + (team.id === null ? " is-none" : "")} data-team={team.id ?? undefined}>
        {team.color ? <i className="rm-swatch" style={{ background: rgbOf(team.color) }} aria-hidden="true" /> : <i className="rm-swatch is-empty" aria-hidden="true" />}
        <span className="rm-team">{team.id === null ? t("game.players.noTeam") : team.name}</span>
        <span className="rm-n" aria-label={t("game.score.players", { n: team.count })}>
          {num(team.count)}
        </span>
        {can ? (
          <button
            className={"rm-join" + (on ? " is-chosen" : "")}
            type="button"
            id={"menu-team-" + team.id}
            data-first={alone && first ? "" : undefined}
            aria-pressed={on}
            aria-label={t("game.teams.join") + " " + team.name}
            onClick={() => !on && choice!.onJoin(game!)}
          >
            {goOf(choice!, game!)}
          </button>
        ) : (
          state && <span className="rm-state">{state}</span>
        )}
        <span className="rm-score">{team.score !== null ? num(team.score) : ""}</span>
      </li>
    );
  };

  const player = (row: Extract<RoomRow, { kind: "player" }>) => {
    const p = row.player;
    const own = !!row.group.team?.own;
    const parts = (
      <>
        <i className="rm-dot" style={{ background: rgbOf(p.color) }} aria-hidden="true" />
        <span className="rm-name">{p.name}</span>
        <span className="rm-mark">{p.local ? t("game.players.you") : p.bot ? t("game.players.bot") : ""}</span>
        <span className="rm-pscore">{num(p.score)}</span>
      </>
    );
    return (
      <li key={p.id} className={"rm-li" + (own ? " is-own" : "")}>
        {onPlayer ? (
          <button className="lane rm-row" type="button" id={"player-" + p.id} data-bot={p.bot ? "1" : undefined} data-local={p.local ? "1" : undefined} onClick={() => onPlayer(p.id)}>
            {parts}
          </button>
        ) : (
          <div className="rm-row" data-local={p.local ? "1" : undefined}>
            {parts}
          </div>
        )}
      </li>
    );
  };

  let firstJoin = true;
  return (
    <section ref={panelRef} className={"gm-panel gm-room" + (alone ? " is-alone" : "")} id={id} aria-labelledby={labelId} data-cols={cols.length} style={{ ["--rm-cols" as string]: cols.length }}>
      <header className="gm-head">
        <h2 className="gm-head-title" id={labelId}>
          {title} <span className="gm-count">({num(count ?? players.length)})</span>
        </h2>
        <p className="gm-head-room">{room}</p>
      </header>
      {join && <p className="rm-say">{sayOf(choice!)}</p>}
      <div className="rm-cols" ref={colsRef} role={join ? "group" : undefined} aria-label={join ? t("game.teams.label") : undefined}>
        {cols.map((col, k) => (
          <ul className="rm-col" key={k}>
            {col.map((row) => {
              if (row.kind === "player") return player(row);
              const canFirst = firstJoin && !row.group.team?.own && !!row.group.team?.team && mayWish(row.group.team.team, choice?.current);
              if (canFirst) firstJoin = false;
              return head(row, canFirst);
            })}
          </ul>
        ))}
      </div>
      {join && (
        <>
          {choice!.onNew && (
            <button className="lane lane-small rm-new" type="button" id="menu-teams-new" onClick={choice!.onNew}>
              {t("game.teams.new")}
            </button>
          )}
          <p className={"gm-say gm-teams-answer rm-answer " + (answer?.tone ?? "")} id="menu-teams-answer" role="status">
            {answer?.text ?? ""}
          </p>
          {stopWaitOf(choice!) && (
            <button className="lane lane-small rm-new" type="button" id="menu-teams-stop-wait" onClick={stopWaitOf(choice!)!}>
              {t("game.teams.stopWait")}
            </button>
          )}
        </>
      )}
      {foot}
    </section>
  );
}
