// The team choice: the game's team menu, which a new player never found ("Esc, Team menu, join"), brought to them.
// Three places, one set of choices:
//   TeamBar: a server that is not ours and the player on no team: one panel in the middle of the screen over the game
//     (big and easy to read). The server's name, one line on why, then the choice; SPECTATE puts it
//     away and watches. Its acts take the pointer and never the focus: the game keeps its keys. On the desktop client it
//     is marked data-aa-pointer: the game shows the page and gives it the mouse while it is up.
//   The in-game menu's room panel (MenuRoom.tsx): the teams with their players, JOIN on the teams' heads, while the
//     player is on no team (home) and in the TEAMS view of a player on a team in any team game, the player's own team marked, SPECTATE there. MenuTeams: the menu's block above
//     RESUME while such a player must log in first.
// Every JOIN sends the game's own team wish (the classic team menu's act), so the server's rules decide. The answer shows
// at once where the press was (not much feedback after a press on blue or gold): the pressed team marked
// JOINING, then the server's answer in one line under the teams (teamPick.ts): on the team, on it from the next round,
// kept until the teams allow it, or refused with the server's reason. A full team is a choice too (WAIT; stock 0.2.9):
// the server keeps the wish and moves the player on when a place opens. Meanwhile the answer says "Waiting for a place
// on <team>", the row says WAITING, and STOP WAITING (a player on a team: the wish for their own team) or another team
// ends it.
// The steps: "teams" (join a team, or a new one); "account", a server that lets only logged-in players play and a
// player with no account (one act: make an account or sign in; the login then runs by itself); "logging", the login
// that runs by itself (desktop client); "login", a player with an account whose login did not run or went
// wrong (one LOG IN). The chat's /login stays for players who know it; no act types it.
import type { MouseEvent } from "react";
import type { AaTeam } from "../aa/types";
import { mayWish, type TeamPick } from "../teamPick";
import { KeyCap } from "./KeyCaps";
import { Colored } from "./Colored";
import { touchPrimary } from "../compact";
import { num, t } from "../i18n";

export type TeamStep = "teams" | "account" | "logging" | "login";

export interface TeamChoice {
  step: TeamStep;
  server: string; // the server's name, without its colour codes
  teams: AaTeam[];
  current?: number | null; // the player's team now: marked, no JOIN
  pick?: TeamPick | null; // the change asked for last, and what the server made of it
  onJoin(team: AaTeam): void;
  onStopWait?: (() => void) | null; // STOP WAITING while the server keeps a wish for a full team; none on no team (no act clears it)
  onNew?: (() => void) | null; // NEW TEAM; none while the player is on a team (the game's act would join any team where no new one is allowed)
  onSpectate(): void;
  onLogin(): void; // "login": the account's login (in the browser, the chat line with "/login ")
  onAccount(): void; // "account": the Profile's sign-in, where an account is also made
}

// the game's 0-15 colour as a swatch's
function swatchOf(team: AaTeam): string {
  const [r, g, b] = team.color.map((c) => Math.round((Math.max(0, Math.min(15, c)) * 255) / 15));
  return `rgb(${r}, ${g}, ${b})`;
}

// the teams worth a row: the player's own team first, then the ones the player may join, the fuller first, then the full
// ones (a wait for a place); five at most in the panel (a locked team is no choice). A team asked for stays while the
// answer is awaited
function shownTeams(choice: TeamChoice, most: number): AaTeam[] {
  const asked = choice.pick && choice.pick.team !== "new" ? choice.pick.team : null;
  const own = choice.teams.filter((team) => team.id === choice.current);
  const others = choice.teams
    .filter((team) => team.id !== choice.current && (mayWish(team, choice.current) || team.id === asked))
    .sort((a, b) => Number(b.joinable) - Number(a.joinable) || b.humans - a.humans || a.id - b.id);
  return [...own, ...others].slice(0, most + own.length);
}

// the one line on why
export function sayOf(choice: TeamChoice): string {
  if (choice.step === "account") return t("game.teams.accountSay");
  if (choice.step === "logging" || choice.step === "login") return t("game.teams.loginSay");
  return choice.current != null ? t("game.teams.changeSay") : t("game.teams.say");
}

// the answer in one sentence; null while nothing was asked
export function pickSay(pick: TeamPick | null | undefined): { text: string; tone: "" | "is-failed" } | null {
  if (!pick) return null;
  const team = pick.name;
  const isNew = pick.team === "new";
  switch (pick.state) {
    case "pending":
      return { text: isNew ? t("game.teams.makingNew") : t("game.teams.joining", { team }), tone: "" };
    case "slow":
      return { text: t("game.teams.slow"), tone: "" };
    case "now":
      return { text: isNew ? t("game.teams.onNew") : t("game.teams.on", { team }), tone: "" };
    case "next":
      return { text: isNew ? t("game.teams.nextNew") : t("game.teams.next", { team }), tone: "" };
    case "waiting":
      return { text: t("game.teams.waiting", { team }), tone: "" };
    case "dropped":
      return { text: t("game.teams.dropped", { team }), tone: "is-failed" };
    case "refused":
      return {
        text: pick.reason ?? (isNew ? t("game.teams.refusedNew") : t("game.teams.refused", { team })),
        tone: "is-failed"
      };
  }
}

// a row's word at its end: JOIN (WAIT on a full team), JOINING while the answer is awaited, WAITING for a place, YOUR
// TEAM, NEXT ROUND
export function goOf(choice: TeamChoice, team: AaTeam): string {
  const pick = choice.pick;
  if (pick && pick.team === team.id) {
    if (pick.state === "waiting") return t("game.teams.waitingShort");
    if (pick.state === "pending" || pick.state === "slow") return t("game.teams.joiningShort");
    if (pick.state === "next") return t("game.teams.nextShort");
    if (pick.state === "now") return t("game.teams.yours");
  }
  if (team.id === choice.current) return t("game.teams.yours");
  return team.joinable ? t("game.teams.join") : t("game.teams.wait");
}

export const chosen = (choice: TeamChoice, team: AaTeam) =>
  !!choice.pick && choice.pick.team === team.id && choice.pick.state !== "refused" && choice.pick.state !== "dropped";

// STOP WAITING is offered: the server keeps a wish for a full team and the player has a way to end it
export const stopWaitOf = (choice: TeamChoice) => (choice.pick?.state === "waiting" && choice.onStopWait) || null;

const keepFocus = (e: MouseEvent<HTMLButtonElement>) => e.preventDefault();

export function TeamBar({ choice }: { choice: TeamChoice }) {
  const touch = touchPrimary();
  const teams = shownTeams(choice, 5);
  const answer = pickSay(choice.pick);
  return (
    <section className="team-step" id="team-bar" aria-label={t("game.teams.label")} data-kind={choice.step} data-aa-pointer="page">
      <h2 className="team-step-server">{choice.server}</h2>
      <p className="team-step-say" aria-live="polite">
        {sayOf(choice)}
      </p>
      {choice.step === "teams" && (
        <div className="team-step-list" role="group" aria-label={t("game.teams.label")}>
          {teams.map((team) => {
            const own = team.id === choice.current;
            const on = chosen(choice, team);
            return (
              <button
                key={team.id}
                className={"team-step-row" + (on ? " is-chosen" : "") + (own ? " is-own" : "")}
                type="button"
                tabIndex={-1}
                aria-pressed={on}
                disabled={own}
                onMouseDown={keepFocus}
                onClick={() => choice.onJoin(team)}
              >
                <span className="team-swatch" style={{ background: swatchOf(team) }} aria-hidden="true" />
                <span className="team-name">
                  <Colored text={team.coloredName || team.name} />
                </span>
                <span className="team-n">{num(team.players)}</span>
                <span className="team-step-go">{goOf(choice, team)}</span>
              </button>
            );
          })}
          {choice.onNew && (
            <button
              className={"team-step-row is-new" + (choice.pick?.team === "new" && choice.pick.state !== "refused" ? " is-chosen" : "")}
              type="button"
              id="team-bar-new"
              tabIndex={-1}
              onMouseDown={keepFocus}
              onClick={choice.onNew}
            >
              <span className="team-name">{t("game.teams.new")}</span>
            </button>
          )}
        </div>
      )}
      {choice.step === "teams" && (
        <p className={"team-step-answer " + (answer?.tone ?? "")} id="team-bar-answer" role="status">
          {answer?.text ?? ""}
        </p>
      )}
      {choice.step === "teams" && stopWaitOf(choice) && (
        <button className="team-step-act" type="button" id="team-bar-stop-wait" tabIndex={-1} onMouseDown={keepFocus} onClick={stopWaitOf(choice)!}>
          {t("game.teams.stopWait")}
        </button>
      )}
      {choice.step === "logging" && (
        <p className="team-step-status" id="team-bar-logging">
          {t("game.teams.loggingSay")}
        </p>
      )}
      {(choice.step === "account" || choice.step === "login") && (
        <button
          className="team-step-act is-solid"
          type="button"
          id={choice.step === "account" ? "team-bar-account" : "team-bar-login"}
          tabIndex={-1}
          onMouseDown={keepFocus}
          onClick={choice.step === "account" ? choice.onAccount : choice.onLogin}
        >
          {choice.step === "account" ? t("game.teams.account") : t("game.teams.login")}
        </button>
      )}
      <div className="team-step-foot">
        <button className="team-step-act" type="button" id="team-bar-spectate" tabIndex={-1} onMouseDown={keepFocus} onClick={choice.onSpectate}>
          {t("game.teams.spectate")}
        </button>
        {!touch && (
          <p className="team-step-keys">
            <KeyCap name="esc" />
            <span>{t("game.teams.inMenu")}</span>
          </p>
        )}
      </div>
    </section>
  );
}

// the in-game menu's block above RESUME for a player on no team who must log in first (account, login, logging); the team
// choice itself is the room panel's (MenuRoom.tsx: JOIN on the teams' heads)
export function MenuTeams({ choice }: { choice: TeamChoice }) {
  return (
    <div className="gm-duel gm-teams" id="menu-teams" role="group" aria-label={t("game.teams.label")}>
      <p className="gm-duel-say">
        <span>{choice.server}</span>
      </p>
      <p className="gm-say">{sayOf(choice)}</p>
      {choice.step === "logging" && <p className="gm-say">{t("game.teams.loggingSay")}</p>}
      {choice.step === "account" && (
        <button className="lane" type="button" id="menu-teams-account" onClick={choice.onAccount}>
          {t("game.teams.accountMenu")}
        </button>
      )}
      {choice.step === "login" && (
        <button className="lane" type="button" id="menu-teams-login" onClick={choice.onLogin}>
          {t("game.teams.login")}
        </button>
      )}
    </div>
  );
}
