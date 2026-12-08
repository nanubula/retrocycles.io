// The game view: the canvas below renders everything (HUD, fps, ping; the score table is the page's, Scoreboard.tsx,
// the round's text stay the game's). The page adds only the in-game menu the game's
// INGAME_MENU key (Escape by default) opens through the `menuOpen` event (GameMenu.tsx:
// leaving, the invite link, the Console, the players in the room, a player's card, Report). What a round or a match
// earned (Rewards.tsx) comes in as children, under the menu.
import type { TeamChoice } from "./TeamBar";
import { forwardRef, type ReactNode } from "react";
import { GameMenu, type CardSocial, type GameMenuHandle, type MenuDuel, type MenuFriends, type MenuMoveAsk } from "./GameMenu";
import type { AaPlayer, AaTeam } from "../aa/types";
import type { Lineup } from "../lineup";
import type { ReasonId, ReportResult, ReportTarget } from "../platform/reports";
import { t } from "../i18n";

interface GameFrameProps {
  local: boolean;
  serverName: string;
  menuOpen: boolean;
  players: AaPlayer[];
  canReport: boolean;
  level: number | null;
  invite: string | null;
  onInvite?: (() => void) | null; // inside Discord: its own invite (GameMenu)
  onLeave(): void;
  onEventPage?: (() => void) | null; // a tournament match watched: its event page (GameMenu)
  onClips?: (() => void) | null; // the desktop client's clip viewer (GameMenu)
  fullGame?: string | null;
  onFullGame?(): void;
  onCloseMenu(): void;
  onBackOut?: (() => void) | null; // Esc out of the view the desktop client's own menu opened (GameMenu)
  onSettings(): void;
  onBugReport?: (() => void) | null;
  onReport(target: ReportTarget, reason: ReasonId, note: string): Promise<ReportResult>;
  social: CardSocial;
  friends: MenuFriends | null;
  duel: MenuDuel | null; // a challenge to me
  moveAsk?: MenuMoveAsk | null; // a server's move elsewhere
  teams?: TeamChoice | null; // a server that is not ours, the player on no team (TeamBar.tsx)
  teamSwitch?: TeamChoice | null; // a team game, the player on a team: the menu's TEAMS (TeamBar.tsx)
  roomTeams?: AaTeam[]; // the room's teams: the menu's room panel groups its players by them
  lineup?: Lineup | null; // a room with LINEUP 1: the menu's LINEUP
  onLineupMove?(command: string): boolean;
  children?: ReactNode;
}

export const GameFrame = forwardRef<GameMenuHandle, GameFrameProps>(function GameFrame(
  { local, serverName, menuOpen, players, canReport, level, invite, onInvite, onLeave, onEventPage, onClips, fullGame, onFullGame, onCloseMenu, onBackOut, onSettings, onBugReport, onReport, social, friends, duel, moveAsk, teams, teamSwitch, roomTeams, lineup, onLineupMove, children },
  ref
) {
  return (
    <section className="gameframe" id="gameframe" aria-label={t("game.view")}>
      <GameMenu
        ref={ref}
        open={menuOpen}
        local={local}
        serverName={serverName}
        players={players}
        canReport={canReport}
        level={level}
        invite={invite}
        onInvite={onInvite}
        onLeave={onLeave}
        onEventPage={onEventPage}
        onClips={onClips}
        fullGame={fullGame}
        onFullGame={onFullGame}
        onClose={onCloseMenu}
        onBackOut={onBackOut}
        onSettings={onSettings}
        onBugReport={onBugReport}
        onReport={onReport}
        social={social}
        friends={friends}
        duel={duel}
        moveAsk={moveAsk}
        teams={teams}
        roomTeams={roomTeams}
        teamSwitch={teamSwitch}
        lineup={lineup}
        onLineupMove={onLineupMove}
      />
      {children}
    </section>
  );
});
