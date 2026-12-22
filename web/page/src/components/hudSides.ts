// The sides as the page's HUD shows them (CycleHud's alive count, GameFeed): which riders are on the
// local player's team, and the colour each one is drawn in: their cycle's (drawColor, the player's own
// blended with the team's). From an older bundle without it, a team of two or more takes the team's
// colour (aa.getTeams); a rider alone on a team (a free-for-all) keeps their own cycle's colour.
// A team is its id and its name: in a local game every team's id is 0 (the ids are network ids).
import type { AaPlayer, AaTeam } from "../aa/types";

export const teamKey = (p: { teamId: number | null; team: string | null }) => p.teamId + ":" + p.team;

// the score table's groups (Scoreboard.tsx MatchView, gHudScoresSort.cpp gScoreGroups): the spectators
// left out; split by team (teamKey, not the id alone) in a team game (teamGame), else only when a team has
// more than one player, the teams best first; in each group the players by score, then by name. name null:
// no head (everyone in one group, or split, a player on no team, or outside a team game a player alone on a
// team, placed by their own score among the teams' scores)
export interface ScoreGroup {
  key: string;
  name: string | null;
  color: string | null;
  score: number;
  players: AaPlayer[];
}

// a room whose teams take more than one player (aa.getTeams maxPlayers): its table always splits by team,
// a team of one too; false for a free-for-all and for an older bundle without maxPlayers
export function isTeamGame(teams: readonly AaTeam[] | undefined): boolean {
  return (teams ?? []).some((tm) => (tm.maxPlayers ?? 1) > 1);
}

// a row's name colour, as the game feed draws it: the player's cycle's (drawColor); from an older bundle, in a group
// with a head the team's, else the player's own
export function scoreNameColour(g: ScoreGroup, p: AaPlayer): string {
  if (p.drawColor) return hex255(p.drawColor);
  return g.name !== null && g.color ? g.color : hex15(p.color);
}

// not in the game: spectating, or on no team now and none for the next round (a pickup room's players wait so until
// they are picked: TEAM assignment by hand). A player with a next team joins at the next round and shows
export function watching(p: AaPlayer): boolean {
  return p.spectating || (p.teamId == null && p.nextTeamId == null);
}

export function scoreGroups(players: AaPlayer[], teamColour: ReadonlyMap<string, string>, teamGame = false): ScoreGroup[] {
  const playing = players.filter((p) => !watching(p));
  const byScore = (a: AaPlayer, b: AaPlayer) => b.score - a.score || a.name.localeCompare(b.name);
  const teams = new Map<string, AaPlayer[]>();
  playing.forEach((p, i) => {
    const k = p.teamId == null ? "solo:" + i : teamKey(p);
    teams.set(k, [...(teams.get(k) ?? []), p]);
  });
  // a team game splits always; else the table splits by team only when a team has more than one player
  if (!teamGame && ![...teams.values()].some((m) => m.length > 1)) {
    return [{ key: "all", name: null, color: null, score: 0, players: playing.sort(byScore) }];
  }
  return [...teams.entries()]
    .map(([k, members]) =>
      members.length > 1 || (teamGame && members[0].teamId != null)
        ? {
            key: k,
            name: members[0].team,
            color: teamColour.get(teamKey(members[0])) ?? hex15(members[0].color),
            score: members[0].teamScore ?? members.reduce((s, p) => s + p.score, 0),
            players: members.sort(byScore)
          }
        : { key: k, name: null, color: null, score: members[0].score, players: members }
    )
    .sort((a, b) => b.score - a.score);
}

// the game's 0-15 colour as "#rrggbb"
export function hex15(c: readonly number[]): string {
  return "#" + c.slice(0, 3).map((v) => Math.round((Math.max(0, Math.min(15, v)) * 255) / 15).toString(16).padStart(2, "0")).join("");
}

// a 0..255 colour (drawColor) as "#rrggbb"
export function hex255(c: readonly number[]): string {
  return "#" + c.slice(0, 3).map((v) => Math.round(Math.max(0, Math.min(255, v))).toString(16).padStart(2, "0")).join("");
}

// the local player (the human first), null while spectating
export function localPlayer(players: AaPlayer[]): AaPlayer | null {
  return players.find((p) => p.local && !p.bot && p.teamId !== null) ?? players.find((p) => p.local && p.teamId !== null) ?? null;
}

export interface Sides {
  me: AaPlayer | null;
  // a team's colour by its key, for the teams of two or more
  teamColour: Map<string, string>;
  // a rider by the plain name the console lines use
  byName: Map<string, AaPlayer>;
}

export function sidesOf(players: AaPlayer[], teams: AaTeam[]): Sides {
  const teamColour = new Map<string, string>();
  for (const tm of teams) if (tm.players > 1) teamColour.set(tm.id + ":" + tm.name, hex15(tm.color));
  return { me: localPlayer(players), teamColour, byName: new Map(players.map((p) => [p.name, p])) };
}

export function colourOf(s: Sides, p: AaPlayer): string {
  if (p.drawColor) return hex255(p.drawColor);
  return s.teamColour.get(teamKey(p)) ?? hex15(p.color);
}

// on the local player's team (the player too); false while spectating
export function onMyTeam(s: Sides, p: AaPlayer): boolean {
  return !!s.me && teamKey(p) === teamKey(s.me);
}

// the rider who went down in an event line: the kill's victim, the crash's rider, the one who lost
// points for it (chat/sort.ts)
export function victimOf(e: { victim?: string; death?: string; fault?: string }): string | null {
  return e.victim ?? e.death ?? e.fault ?? null;
}

// "me": the player went down; "ally": one of the player's own team; "enemy": a rider of another
// team; null for a line where nobody went down, or while the player has no team
export function downSide(e: { victim?: string; death?: string; fault?: string }, s: Sides): "me" | "ally" | "enemy" | null {
  const name = victimOf(e);
  const p = name !== null ? s.byName.get(name) : undefined;
  if (!p || !s.me) return null;
  if (p.local) return "me";
  return onMyTeam(s, p) ? "ally" : "enemy";
}
