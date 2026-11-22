// The team choice: the game's team menu, which a new player never found ("Esc, Team menu, join"), brought to them.
// Three places, one set of choices:
//   TeamBar: a server that is not ours and the player on no team: one panel in the middle of the screen over the game
//     (big and easy to read). The server's name, one line on why, then the choice; SPECTATE puts it
//     away and watches. Its acts take the pointer and never the focus: the game keeps its keys. On the desktop client it
//     is marked data-aa-pointer: the game shows the page and gives it the mouse while it is up.
//   MenuTeams: the in-game menu's block, above RESUME, while the player is on no team, so they can join later.
//   MenuTeams with `view`: the in-game menu's TEAMS view, in any team game while the player is on a team: the teams with JOIN, the player's own team marked, SPECTATE.
// Every JOIN sends the game's own team wish (the classic team menu's act), so the server's rules decide. The answer shows
// at once where the press was (not much feedback after a press on blue or gold): the pressed team marked
// JOINING, then the server's answer in one line under the teams (teamPick.ts): on the team, on it from the next round,
// kept until the teams allow it, or refused with the server's reason.
// The steps: "teams" (join a team, or a new one); "account", a server that lets only logged-in players play and a
// player with no account (one act: make an account or sign in; the login then runs by itself); "logging", the login
// that runs by itself (desktop client); "login", a player with an account whose login did not run or went
// wrong (one LOG IN). The chat's /login stays for players who know it; no act types it.
import type { MouseEvent } from "react";
import type { AaTeam } from "../aa/types";
import type { TeamPick } from "../teamPick";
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

// the teams worth a row: the player's own team first, then the ones the player may join, the fuller first; five at most
// in the panel, four in the menu (a full or locked team is no choice, and a long list pushed the menu's own lanes out of
// sight). A team asked for stays while the answer is awaited, joinable or not now
function shownTeams(choice: TeamChoice, most: number): AaTeam[] {
  const asked = choice.pick && choice.pick.team !== "new" ? choice.pick.team : null;
  const own = choice.teams.filter((team) => team.id === choice.current);
  const others = choice.teams
    .filter((team) => team.id !== choice.current && (team.joinable || team.id === asked))
    .sort((a, b) => b.humans - a.humans || a.id - b.id);
  return [...own, ...others].slice(0, most + own.length);
}

// the one line on why
function sayOf(choice: TeamChoice): string {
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
    case "refused":
      return {
        text: pick.reason ?? (isNew ? t("game.teams.refusedNew") : t("game.teams.refused", { team })),
        tone: "is-failed"
      };
  }
}

// a row's word at its end: JOIN, JOINING while the answer is awaited, YOUR TEAM, NEXT ROUND
function goOf(choice: TeamChoice, team: AaTeam): string {
  const pick = choice.pick;
  if (pick && pick.team === team.id) {
    if (pick.state === "pending" || pick.state === "slow" || pick.state === "waiting") return t("game.teams.joiningShort");
    if (pick.state === "next") return t("game.teams.nextShort");
    if (pick.state === "now") return t("game.teams.yours");
  }
  if (team.id === choice.current) return t("game.teams.yours");
  return t("game.teams.join");
}

const chosen = (choice: TeamChoice, team: AaTeam) =>
  !!choice.pick && choice.pick.team === team.id && choice.pick.state !== "refused";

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

// view: the TEAMS view of a player on a team (SPECTATE here; the menu's BACK under it), else the block above RESUME
export function MenuTeams({ choice, view = false }: { choice: TeamChoice; view?: boolean }) {
  const answer = pickSay(choice.pick);
  return (
    <div className={"gm-duel gm-teams" + (view ? " is-view" : "")} id="menu-teams" role="group" aria-label={t("game.teams.label")}>
      <p className="gm-duel-say">
        <span>{choice.server}</span>
      </p>
      <p className="gm-say">{sayOf(choice)}</p>
      {choice.step === "teams" && (
        <>
          {shownTeams(choice, 4).map((team, i) => {
            const own = team.id === choice.current;
            const on = chosen(choice, team);
            return (
              <button
                key={team.id}
                className={"lane team-lane" + (on ? " is-chosen" : "") + (own ? " is-own" : "")}
                type="button"
                id={"menu-team-" + team.id}
                data-first={view && i === (own ? 1 : 0) ? "" : undefined}
                aria-pressed={on}
                aria-disabled={own || undefined}
                onClick={() => !own && choice.onJoin(team)}
              >
                <span className="team-swatch" style={{ background: swatchOf(team) }} aria-hidden="true" />
                <span className="team-name">
                  <Colored text={team.coloredName || team.name} />
                </span>
                <span className="team-n">{num(team.players)}</span>
                {(own || on || view) && <span className={"team-lane-state" + (own || on ? "" : " is-join")}>{goOf(choice, team)}</span>}
              </button>
            );
          })}
          {choice.onNew && (
            <button className="lane" type="button" id="menu-teams-new" onClick={choice.onNew}>
              {t("game.teams.new")}
            </button>
          )}
          <p className={"gm-say gm-teams-answer " + (answer?.tone ?? "")} id="menu-teams-answer" role="status">
            {answer?.text ?? ""}
          </p>
          {view && (
            <button className="lane lane-small" type="button" id="menu-teams-spectate" onClick={choice.onSpectate}>
              {t("game.teams.spectate")}
            </button>
          )}
        </>
      )}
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
