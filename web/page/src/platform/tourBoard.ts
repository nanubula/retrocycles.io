// The tournament scoreboard: the room's players as the match's two teams. Pure,
// no imports but types (tests/tourBoard.test.ts): components/TourBoard.tsx draws it, App.tsx picks
// the match (the one this page joined through GO TO MATCH, or the one a spectator watches).
//
// Sides: a room team is a tournament team when its name is that team's name (any case, colour codes
// dropped), else when most of its players whose names are on a roster are on that team's roster.
// Two room teams on one side, or a team with no roster names: no side for them, and the board shows
// the room's own team name (a wrong label is worse than none). Order: for a player, their own team
// on top; for a spectator, the tournament's seed order (the same for every viewer), then any room
// team without a side.
//
// Scores: the room reports each player's score, not its teams'; a team's score is the sum of its
// players' (as the game's own table and the platform's live game score say it).
import type { AaPlayer } from "../aa/types";
import type { Match, Team, TeamRef, TournamentDetail } from "./tournamentTypes";

export type Side = "a" | "b";
export type BoardView = "player" | "spectator";

// a room team as the game tells it: its key (the game's team id), its name, its players' names
export interface RoomTeam {
  key: string;
  name: string | null;
  players: string[];
}

export interface SideInfo {
  name: string;
  roster: string[];
}

export interface BoardBlock {
  key: string; // the room team's key
  side: Side | null; // the tournament side, null when it cannot be said
  team: TeamRef | null; // the tournament team on that side
  name: string; // the team's name, else the room's own team name
  score: number; // the room's: the sum of its players' scores
  series: number | null; // games won in the series (best of 3 and up; null in a best of 1 or without a side)
  players: AaPlayer[]; // by score, then name
  mine: boolean; // the local player rides for it
}

export interface BoardHead {
  event: string; // "Ladle 184"
  stage: string; // the match's label: "Final", "Round 2"
  game: number | null; // the game on now, in a best of 3 and up
  bestOf: number;
}

export interface BoardModel {
  head: BoardHead;
  blocks: BoardBlock[];
  match: Match;
}

// a name as both sides compare it: colour codes out (0xRRGGBB), trimmed, any case
export function plainName(name: string | null | undefined): string {
  return (name ?? "").replace(/0x[0-9a-fA-F]{6}/g, "").trim().toLowerCase();
}

// each room team's side, or null (see the head of the file)
export function mapSides(teams: RoomTeam[], a: SideInfo | null, b: SideInfo | null): Map<string, Side | null> {
  const out = new Map<string, Side | null>();
  const rosterA = new Set((a?.roster ?? []).map(plainName));
  const rosterB = new Set((b?.roster ?? []).map(plainName));
  for (const t of teams) {
    const n = plainName(t.name);
    if (n && a && n === plainName(a.name)) out.set(t.key, "a");
    else if (n && b && n === plainName(b.name)) out.set(t.key, "b");
    else {
      let ca = 0;
      let cb = 0;
      for (const p of t.players) {
        const q = plainName(p);
        if (rosterA.has(q)) ca++;
        if (rosterB.has(q)) cb++;
      }
      out.set(t.key, ca > cb ? "a" : cb > ca ? "b" : null);
    }
  }
  // a side claimed by two room teams is said for neither
  for (const side of ["a", "b"] as Side[]) {
    const on = [...out.entries()].filter(([, s]) => s === side);
    if (on.length > 1) for (const [k] of on) out.set(k, null);
  }
  return out;
}

// the room's playing teams, by the game's team id (spectators and players with no team left out)
export function roomTeams(players: AaPlayer[]): { key: string; name: string | null; players: AaPlayer[] }[] {
  const by = new Map<string, { key: string; name: string | null; players: AaPlayer[] }>();
  for (const p of players) {
    if (p.spectating || p.teamId == null) continue;
    const key = String(p.teamId);
    const t = by.get(key) ?? { key, name: p.team, players: [] };
    t.players.push(p);
    by.set(key, t);
  }
  return [...by.values()];
}

// the game on now: the live or interrupted one, else the next to play (never past the series' length)
export function gameNow(m: Match): number | null {
  if (m.bestOf <= 1) return null;
  const on = m.games.find((g) => g.state === "live" || g.state === "interrupted");
  if (on) return on.n;
  const done = m.games.filter((g) => g.state === "done").length;
  return Math.min(m.bestOf, done + 1);
}

const sideInfo = (ref: TeamRef | null, teams: Team[]): SideInfo | null => {
  if (!ref) return null;
  const t = teams.find((x) => x.id === ref.id);
  return { name: ref.name, roster: t ? t.roster.map((r) => r.name) : [] };
};

// the order a spectator sees: the lower seed first (side a when neither has one)
export function seedOrder(m: Match, teams: Team[]): Side[] {
  const seed = (ref: TeamRef | null) => (ref ? teams.find((t) => t.id === ref.id)?.seed ?? null : null);
  const sa = seed(m.a);
  const sb = seed(m.b);
  return sb != null && (sa == null || sb < sa) ? ["b", "a"] : ["a", "b"];
}

// a team's score on the board: the team's own score from the room (in Fortress most points go to the team: a
// conquered zone, the last team riding), else (a client built before `teamScore`) the sum of its players' scores
export function teamScoreOf(players: AaPlayer[]): number {
  const own = players.find((p) => typeof p.teamScore === "number")?.teamScore;
  return typeof own === "number" ? own : players.reduce((s, p) => s + p.score, 0);
}

// the board for one match of an event: null when the event does not hold it
export function tourBoard(e: TournamentDetail, matchId: string, players: AaPlayer[], view: BoardView, myTeamId: string | null = null): BoardModel | null {
  const m = e.stages.flatMap((s) => s.matches).find((x) => x.id === matchId);
  if (!m) return null;
  const teams = roomTeams(players);
  const sides = mapSides(
    teams.map((t) => ({ key: t.key, name: t.name, players: t.players.map((p) => p.name) })),
    sideInfo(m.a, e.teams),
    sideInfo(m.b, e.teams)
  );
  const byScore = (x: AaPlayer, y: AaPlayer) => y.score - x.score || x.name.localeCompare(y.name);
  const blocks: BoardBlock[] = teams.map((t) => {
    const side = sides.get(t.key) ?? null;
    const team = side === "a" ? m.a : side === "b" ? m.b : null;
    return {
      key: t.key,
      side,
      team,
      name: team?.name ?? (t.name || "").replace(/0x[0-9a-fA-F]{6}/g, "").trim(),
      score: teamScoreOf(t.players),
      series: team && m.bestOf > 1 ? (side === "a" ? m.seriesA : m.seriesB) : null,
      players: [...t.players].sort(byScore),
      mine: t.players.some((p) => p.local && !p.bot)
    };
  });
  return { head: { event: e.name, stage: m.label, game: gameNow(m), bestOf: m.bestOf }, blocks: orderBlocks(blocks, view, m, e.teams, myTeamId), match: m };
}

// a player's own team on top (by the room's local player, else by their tournament team); a
// spectator's in seed order; then the teams without a side, in the game's team order (fixed, as
// the sides are: a board whose teams swap places as the scores move is hard to read)
export function orderBlocks(blocks: BoardBlock[], view: BoardView, m: Match, teams: Team[], myTeamId: string | null): BoardBlock[] {
  const sided = (side: Side) => blocks.filter((b) => b.side === side);
  const rest = blocks.filter((b) => !b.side).sort((x, y) => Number(x.key) - Number(y.key) || x.key.localeCompare(y.key));
  let order: BoardBlock[] = seedOrder(m, teams).flatMap(sided);
  order = [...order, ...rest];
  if (view === "spectator") return order;
  const mySide: Side | null = m.a?.id === myTeamId ? "a" : m.b?.id === myTeamId ? "b" : null;
  const top = order.find((b) => b.mine) ?? (mySide ? order.find((b) => b.side === mySide) : undefined);
  return top ? [top, ...order.filter((b) => b !== top)] : order;
}

// the spectators' score bug: the board's first two teams, left and right
export function scoreBug(model: BoardModel): [BoardBlock, BoardBlock] | null {
  return model.blocks.length >= 2 ? [model.blocks[0], model.blocks[1]] : null;
}

// ---- the home score bar (section 8) -------------------------------------------------------------

export interface FeaturedMatch {
  match: Match;
  stage: string; // "Final", "Round robin"
}

// the match a live event features: its final while that is on, else its first live match (then a
// ready one); null when none is on. (The organiser's choice and the viewer counts come with the relay.)
// mine: the visitor's own match (match day), first while it is live or ready: the bar never names
// another match than the one "Your match" calls them to
export function featuredMatch(e: TournamentDetail, mine?: string | null): FeaturedMatch | null {
  if (e.state !== "live") return null;
  if (mine)
    for (const s of e.stages)
      for (const m of s.matches)
        if (m.id === mine && (m.state === "live" || m.state === "ready") && m.a && m.b) return { match: m, stage: s.kind === "bracket" ? m.label : s.name };
  const on = (states: string[]) => {
    for (const s of [...e.stages].sort((x, y) => (x.kind === "bracket" ? -1 : 0) - (y.kind === "bracket" ? -1 : 0)))
      for (const m of s.matches) if (states.includes(m.state) && m.a && m.b) return { match: m, stage: s.kind === "bracket" ? m.label : s.name };
    return null;
  };
  return on(["live"]) ?? on(["ready"]);
}

// a match a spectator can watch: the platform's watch takes a match whose room is up, live or ready (the room open before
// its first game: the players gather and warm up there). The page asked for live alone, so a ready match had no WATCH LIVE
export function watchable(m: Match): boolean {
  return (m.state === "live" || m.state === "ready") && !!m.a && !!m.b;
}

// a match's score now: the live (or cut) game's, else the last game's, else none
export function liveScore(m: Match): [number, number] | null {
  const g = m.games.find((x) => x.state === "live" || x.state === "interrupted") ?? m.games[m.games.length - 1];
  return g ? [g.scoreA, g.scoreB] : null;
}
