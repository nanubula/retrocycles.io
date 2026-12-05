// A team change the player asked for (TeamBar.tsx, the in-game menu's TEAMS): what the server made of it. The page sends
// the game's own team wish (aa.joinTeam / aa.createTeam, the classic team menu's acts), so the server's rules decide:
// room on the team, the teams' balance, a locked team, the round in progress. Its answer comes two ways: the player's
// team now and next round (players[].teamId / nextTeamId), and the server's console lines (language/english_base.txt
// player_joins_team and its relatives). Pure: the texts compare without colour codes.
// A full team is a choice too (stock 0.2.9: the classic team menu shows it dimmed, and the server keeps the wish): the
// server says "cannot currently join", keeps the team as the player's next team and moves the player on when a place
// opens (ePlayerNetID::UpdateTeams, "still wants to play for" each round). The pick waits until then.
import type { AaTeam } from "./aa/types";

export type PickState =
  | "pending" // sent, no answer yet
  | "slow" // no answer after PICK_SLOW_MS
  | "now" // on the team now
  | "next" // on the team from the next round (the round in progress keeps the old team)
  | "waiting" // the server keeps the wish but does not allow it yet (the team is full, or the teams' balance)
  | "dropped" // the server kept the wish for a while, then let it go (the team emptied, team changes stopped)
  | "refused"; // the server said no

export interface TeamPick {
  team: number | "new"; // the team asked for, or a new team
  name: string; // the team's name without colour codes ("" for a new team)
  at: number; // ms (performance.now()) when it was asked
  from: { teamId: number | null; nextTeamId: number | null }; // the player's teams when it was asked
  state: PickState;
  reason?: string; // refused: the server's own sentence, when it gave one
  wish?: boolean; // waiting: the team was seen as the player's next team (the server keeps the wish)
}

export const PICK_SLOW_MS = 6000;

const CODE = /0x(?:[0-9a-fA-F]{6}|RESETT)/g;
const plain = (s: string) => s.replace(CODE, "").replace(/\s+/g, " ").trim();
const low = (s: string) => plain(s).toLowerCase();

export function pickOf(team: AaTeam | "new", me: { teamId: number | null; nextTeamId: number | null }, at: number): TeamPick {
  return team === "new"
    ? { team: "new", name: "", at, from: { ...me }, state: "pending" }
    : { team: team.id, name: plain(team.name), at, from: { ...me }, state: "pending" };
}

// a team the player can choose: one with room (joinable), or one that is full or must wait for the teams' balance (the
// server keeps the wish); not a locked team, not the bots' team (no human ever joins it: gAITeam), not the player's team
// now or next round
export const mayWish = (team: AaTeam, current?: number | null) =>
  team.joinable || (!team.locked && team.humans > 0 && !team.next && !team.current && team.id !== current);

// the player's teams now: the pick's state, or null when they say nothing new
export function pickByTeams(p: TeamPick, me: { teamId: number | null; nextTeamId: number | null }): PickState | null {
  if (p.state === "waiting" && p.team !== "new") {
    // on the team at last; or the wish, once seen, is gone. Next round on the team is still a wait
    if (me.teamId === p.team && (me.nextTeamId === null || me.nextTeamId === p.team)) return "now";
    if (p.wish && me.nextTeamId !== p.team) return "dropped";
    return null;
  }
  if (p.team === "new") {
    if (me.teamId !== null && me.teamId !== p.from.teamId && me.teamId === me.nextTeamId) return "now";
    if (me.nextTeamId !== null && me.nextTeamId !== p.from.nextTeamId && me.nextTeamId !== p.from.teamId) return me.teamId === me.nextTeamId ? "now" : "next";
    return null;
  }
  if (me.teamId === p.team && (me.nextTeamId === null || me.nextTeamId === p.team)) return "now";
  if (me.nextTeamId === p.team && me.teamId !== p.team) return "next";
  return null;
}

// the game's teams during a wait: the team waited for is gone (its last player left: the server lets the wish go
// without a word, ePlayerNetID::UpdateTeams). An empty list says nothing (another room, no list yet)
export function pickByList(p: TeamPick, teams: AaTeam[]): PickState | null {
  return p.state === "waiting" && p.team !== "new" && teams.length > 0 && !teams.some((t) => t.id === p.team) ? "dropped" : null;
}

// a console line about the pick: its state and, for a refusal, the server's sentence. me: the player's name
export function pickByLine(p: TeamPick, text: string, me: string): { state: PickState; reason?: string } | null {
  const line = low(text);
  const name = low(me);
  const team = low(p.name);
  if (!name || !line.startsWith(name)) {
    // the server's words to this player alone (player_teamchanges_disallowed, _suspended, _accesslevel, player_teamleave_disallowed)
    if (/^sorry, /.test(line) && /(team|play)/.test(line)) return { state: "refused", reason: plain(text) };
    return null;
  }
  const rest = line.slice(name.length);
  const aboutTeam = !team || rest.includes(team);
  if (p.team === "new" && rest.startsWith(" cannot currently create a new team")) return { state: "refused" };
  if (p.team === "new" && rest.startsWith(" founded ")) return { state: "now" };
  if (!aboutTeam) return null;
  // the server keeps the wish (ePlayerNetID::SetTeam): the player waits for a place
  if (rest.startsWith(" cannot currently join ")) return { state: "waiting" };
  if (rest.startsWith(" still wants to play for ")) return { state: "waiting" };
  // the server's notice of the kept wish, which comes with "cannot currently join": still a wait
  if (rest.startsWith(" wants to play for ") && rest.includes("next respawn")) return p.state === "waiting" ? null : { state: "next" };
  if (rest.startsWith(" plays for ") || rest.startsWith(" now plays for ") || rest.startsWith(" switches from ")) return { state: "now" };
  return null;
}

// a pick's state is final when the player can act on it; "now", "refused" and "dropped" end it
export const pickDone = (s: PickState) => s === "now" || s === "refused" || s === "dropped";

// a team game: teams the player could be on with others (a deathmatch gives every player a team of one, none joinable)
export function teamGame(teams: AaTeam[]): boolean {
  return teams.length >= 2 && (teams.some((t) => t.players > 1) || teams.some((t) => t.joinable && !t.current));
}
