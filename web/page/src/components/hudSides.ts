// The sides as the page's HUD shows them (CycleHud's alive count, GameFeed): which riders are on the
// local player's team, and the colour each one is drawn in. A team of two or more takes the team's
// colour (aa.getTeams); a rider alone on a team (a free-for-all) keeps their own cycle's colour.
// A team is its id and its name: in a local game every team's id is 0 (the ids are network ids).
import type { AaPlayer, AaTeam } from "../aa/types";

export const teamKey = (p: { teamId: number | null; team: string | null }) => p.teamId + ":" + p.team;

// the game's 0-15 colour as "#rrggbb"
export function hex15(c: readonly number[]): string {
  return "#" + c.slice(0, 3).map((v) => Math.round((Math.max(0, Math.min(15, v)) * 255) / 15).toString(16).padStart(2, "0")).join("");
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
