// What the replay viewer knows about a match beyond the round that plays (the broadcast
// viewer): the two sides as the match has them (the saved teams' names, marks and
// colours, never the record's "Team gold"), each round's facts read from its file without playing it
// (aa.replayInfo: its deaths, zones, scores and winner), the events the feed and the timeline show,
// and the series score up to the game that plays (games after it are not told: no spoilers).
// Without replayInfo (an older client) the events come from the recording's console lines instead
// ("A core dumped B for 2 points.", "X was awarded 4 points for conquering Y's base.").
import type { ReplayState, RoundInfo } from "../../../../aa/types";
import type { ChatLine, TeamRef } from "../../../../platform/tournamentTypes";
import type { PackSide } from "../../../../platform/replayPack";
import type { ReelItem } from "../../../../platform/history";
import { nameKey } from "../../../../platform/history";
import { stripCodes } from "../../../../chat/sort";
import { cycleColour } from "../../../../platform/replay";
import { PLAIN_COLOUR } from "../marks";
import { infoColour, teamShownName } from "./pure.ts";

export { eventsOfPack, foldHoles, infoColour, leadingTeams, manyTeams, withKillPoints, posAt, recordTeamColour, shownName, teamColumns, teamShownName, teamTint, type PackEvent, type TeamLook } from "./pure.ts";

export type Side = "a" | "b";

// a side of the match as the viewer shows it
export interface SideLook {
  side: Side;
  team: TeamRef | null;
  name: string;
  tag: string;
  colour: string; // the saved team's colour; a team without one: its colour in the game
}

export interface Who {
  id: number | null;
  name: string; // without colour codes
  colour: string; // the player's cycle colour (CSS)
  side: Side | null;
}

export type EventKind = "kill" | "suicide" | "teamkill" | "conquest" | "death" | "cut" | "hole" | "center" | "win";

export interface ReplayEvent {
  key: string;
  t: number; // seconds from the round's start (replayState().time)
  kind: EventKind;
  actor: Who | null; // the killer; the conquering team's best-known player is not named
  target: Who | null; // the one who died
  team: Side | null; // conquest: the side that took the base
  lost: Side | null; // conquest: the side whose base fell
  x: number | null;
  y: number | null;
  ok?: boolean; // a center that worked; a hole that was taken
  by?: Who | null; // a hole: who went through it
  points?: number; // what the server gave for it (its console line, else tronstats'), if known
  teams?: { name: string; colour: string }[]; // tronstats' points for teams that have no side (three teams or more), at one moment
}

export interface ZoneFact {
  id: number;
  x: number;
  y: number;
  radius: number;
  side: Side | null; // whose base it is
  fell: number | null;
  radii?: number[]; // its radius over time: round time, radius, change a second, ... (a newer client)
}

export interface RoundFacts {
  length: number;
  start: number;
  winner: Side | null;
  score: Record<Side, number | null>; // the sides' scores at the round's end
  points?: { start: number; end: number }; // all teams' points together, at the round's start and end (rounds.ts)
  events: ReplayEvent[];
  zones: ZoneFact[];
  bounds: RoundInfo["bounds"];
  colours: Record<Side, string | null>; // the sides' team colours in the game
  paths?: Map<number, number[]>; // each cycle's states: t, x, y, dx, dy, speed, t, ... (replayInfo paths)
  sides?: Map<number, Side>; // each player's side
  plays?: boolean; // tronstats read the round (the pack has its events): its centers are all there were
  teamColours?: Map<number, string>; // each record team's colour in the game, by its id
  sumo?: boolean; // a sumo mode (team sumo, sumobar): the auto camera's slow orbit closing in (director.ts)
  auths?: { name: string; auth: string }[]; // the players the recording pairs with a public login (a device's recording)
}

// the match's two sides; a saved team without a colour of its own takes its colour in the game
export function sidesOf(a: TeamRef | null | undefined, b: TeamRef | null | undefined, gameColour: Partial<Record<Side, string>>): Record<Side, SideLook> {
  const look = (side: Side, team: TeamRef | null | undefined): SideLook => ({
    side,
    team: team ?? null,
    name: team ? teamShownName(team.name) : side === "a" ? "Side A" : "Side B",
    tag: team?.tag ?? "",
    colour: team && team.colour !== PLAIN_COLOUR ? team.colour : gameColour[side] ?? (side === "a" ? "#e8b13a" : "#3e9bf5")
  });
  return { a: look("a", a), b: look("b", b) };
}

// which side each of the record's teams played (by its name), from the pack's sides; a recording
// without them: the match's team names, then the record's first team as side a
export function sideMap(packSides: PackSide[] | undefined, teams: { id: number; name: string }[], a: TeamRef | null | undefined, b: TeamRef | null | undefined): Map<number, Side> {
  const out = new Map<number, Side>();
  const one = packSides && packSides.length === 1 ? packSides[0] : null;
  const keyA = new Set((one?.a ?? []).map((n) => nameKey(stripCodes(n))));
  const keyB = new Set((one?.b ?? []).map((n) => nameKey(stripCodes(n))));
  for (const team of teams) {
    const k = nameKey(stripCodes(team.name));
    if (keyA.has(k)) out.set(team.id, "a");
    else if (keyB.has(k)) out.set(team.id, "b");
    else if (a && nameKey(a.name) === k) out.set(team.id, "a");
    else if (b && nameKey(b.name) === k) out.set(team.id, "b");
  }
  if (out.size === 0 && teams.length === 2) {
    const [x, y] = [...teams].sort((p, q) => p.id - q.id);
    out.set(x.id, "a");
    out.set(y.id, "b");
  }
  return out;
}

// a round's facts from replayInfo
export function factsOfInfo(info: RoundInfo, sides: Map<number, Side>): RoundFacts {
  const players = new Map(info.players.map((p) => [p.id, p]));
  const auths = info.players.flatMap((p) => (typeof p.auth === "string" && p.auth ? [{ name: p.name, auth: p.auth }] : []));
  const who = (id: number | null): Who | null => {
    if (id === null || id === undefined) return null;
    const p = players.get(id);
    if (!p) return null;
    return { id, name: stripCodes(p.name), colour: infoColour(p.color), side: p.team !== null ? sides.get(p.team) ?? null : null };
  };
  const events: ReplayEvent[] = [];
  const playerSides = new Map<number, Side>();
  for (const p of info.players) {
    const side = p.team !== null ? sides.get(p.team) : undefined;
    if (side) playerSides.set(p.id, side);
  }
  const paths = new Map<number, number[]>();
  for (const [id, list] of Object.entries(info.paths ?? {})) if (Array.isArray(list)) paths.set(Number(id), list);
  info.deaths.forEach((d, i) => {
    const target = who(d.player);
    const actor = d.cause === "frag" || d.cause === "teamkill" ? who(d.killer) : null;
    const kind: EventKind = d.cause === "frag" && actor ? "kill" : d.cause === "teamkill" ? "teamkill" : d.cause === "suicide" ? "suicide" : "death";
    events.push({ key: "d" + i, t: d.t, kind, actor, target, team: null, lost: null, x: d.x, y: d.y });
  });
  const zones: ZoneFact[] = info.zones
    .filter((z) => z.effect !== "deathzone" && z.effect !== "death")
    .map((z) => ({ id: z.id, x: z.x, y: z.y, radius: z.radius, side: z.team !== null ? sides.get(z.team) ?? null : null, fell: z.fell, ...(z.radii?.length ? { radii: z.radii } : {}) }));
  for (const z of zones) {
    if (z.fell === null) continue;
    const lost = z.side;
    events.push({ key: "z" + z.id, t: z.fell, kind: "conquest", actor: null, target: null, team: lost ? (lost === "a" ? "b" : "a") : null, lost, x: z.x, y: z.y });
  }
  events.sort((p, q) => p.t - q.t);
  const score: Record<Side, number | null> = { a: null, b: null };
  for (const team of info.teams) {
    const side = sides.get(team.id);
    if (side) score[side] = (score[side] ?? 0) + team.scoreEnd;
  }
  const sum = (of: (x: RoundInfo["teams"][number]) => number) => info.teams.reduce((n, x) => n + Math.abs(of(x) || 0), 0);
  const colours: Record<Side, string | null> = { a: null, b: null };
  for (const team of info.teams) {
    const side = sides.get(team.id);
    if (side && !colours[side]) colours[side] = infoColour(team.color);
  }
  return {
    colours,
    teamColours: new Map(info.teams.map((team) => [team.id, infoColour(team.color)] as const)),
    length: info.length,
    start: info.start,
    winner: info.winner !== null ? sides.get(info.winner) ?? null : null,
    score,
    points: { start: sum((x) => x.scoreStart), end: sum((x) => x.scoreEnd) },
    events,
    zones,
    bounds: info.bounds,
    paths,
    sides: playerSides,
    ...(auths.length ? { auths } : {})
  };
}

const KILL = /^(.+?) core dumped (.+?) for (-?\d+) points?\.?$/;
const CONQUEST = /^(.+?) (?:was|were) awarded (-?\d+) points? for conquering (.+?)'s? base\.?$/;
// a round won: the base held to the end, or the last team still driving ("being last active team")
const HOLD = /^(.+?) (?:was|were) awarded (-?\d+) points? for (?:holding (?:the|their|its) base|being (?:the )?last active team)\.?$/;
const SUICIDE = /^(.+?) committed suicide\.?$/;

// the round's events from the recording's console lines (an older client, without replayInfo): the
// round's lines by its serial, times from its start
export function eventsOfChat(lines: ChatLine[], serial: number, start: number, players: ReplayState["players"], sides: Map<number, Side>, teamNames: { id: number; name: string }[]): ReplayEvent[] {
  const byName = new Map(players.map((p) => [nameKey(stripCodes(p.name)), p]));
  const who = (name: string): Who => {
    const p = byName.get(nameKey(name));
    return {
      id: p?.id ?? null,
      name,
      colour: p ? cycleColour(p.color) : "#b3bfcf",
      side: p && p.team !== null ? sides.get(p.team) ?? null : null
    };
  };
  const teamSide = (name: string): Side | null => {
    const k = nameKey(name);
    const hit = teamNames.find((x) => nameKey(stripCodes(x.name)) === k || nameKey(stripCodes(x.name)).startsWith(k.replace(/:\d+$/, "")));
    return hit ? sides.get(hit.id) ?? null : null;
  };
  const out: ReplayEvent[] = [];
  lines.forEach((l, i) => {
    if (l.round !== serial || l.kind !== "console") return;
    const text = stripCodes(l.text).trim();
    const kill = KILL.exec(text);
    if (kill) {
      const actor = who(kill[1]);
      const target = who(kill[2]);
      const kind: EventKind = actor.side && actor.side === target.side ? "teamkill" : "kill";
      out.push({ key: "c" + i, t: l.t - start, kind, actor, target, team: null, lost: null, x: null, y: null, points: Number(kill[3]) });
      return;
    }
    const conq = CONQUEST.exec(text);
    if (conq) {
      const team = teamSide(conq[1]);
      const lost = teamSide(conq[3]) ?? (team ? (team === "a" ? "b" : "a") : null);
      out.push({ key: "c" + i, t: l.t - start, kind: "conquest", actor: null, target: null, team, lost, x: null, y: null, points: Number(conq[2]) });
      return;
    }
    const hold = HOLD.exec(text);
    if (hold) {
      out.push({ key: "c" + i, t: l.t - start, kind: "win", actor: null, target: null, team: teamSide(hold[1]), lost: null, x: null, y: null, points: Number(hold[2]) });
      return;
    }
    const crash = SUICIDE.exec(text);
    if (crash) out.push({ key: "c" + i, t: l.t - start, kind: "suicide", actor: null, target: who(crash[1]), team: null, lost: null, x: null, y: null });
  });
  return out;
}

// the round's events from the record with what the console adds: each kill's and conquest's points (the
// console line of its kind nearest in time, within 2 s) and the round's win; with no console line for the win,
// the record's winner at the round's last event (the feed shows an event once its time is reached, and the reel
// moves on at the round's end, so a win put at the end itself was never seen)
export function withConsole(facts: ReplayEvent[], chat: ReplayEvent[], winner: Side | null, end: number | null): ReplayEvent[] {
  const used = new Set<string>();
  const out = facts.map((e) => {
    const same = (c: ReplayEvent) => (e.kind === "conquest" ? c.kind === "conquest" : (e.kind === "kill" || e.kind === "teamkill") && (c.kind === "kill" || c.kind === "teamkill"));
    let best: ReplayEvent | null = null;
    for (const c of chat)
      if (!used.has(c.key) && same(c) && Math.abs(c.t - e.t) <= 2 && (!best || Math.abs(c.t - e.t) < Math.abs(best.t - e.t))) best = c;
    if (!best || best.points === undefined) return e;
    used.add(best.key);
    return { ...e, points: best.points };
  });
  const wins = chat.filter((c) => c.kind === "win");
  if (wins.length) out.push(...wins);
  else if (winner && end !== null) out.push({ key: "win", t: Math.min(end, out.reduce((last, e) => Math.max(last, e.t), 0) || end), kind: "win", actor: null, target: null, team: winner, lost: null, x: null, y: null });
  return out.sort((p, q) => p.t - q.t);
}

// ---- the series ---------------------------------------------------------------------------------

export interface SeriesView {
  need: number; // games to win the match (bo3: 2); a match of a set number of games (two): that number
  wins: Record<Side, number>; // games won before the one that plays (and that one once its end shows)
  game: number | null; // the game of the match that plays
}

// the games won so far: each game of the match before the one that plays, by its last round's
// scores; the one that plays once its deciding round is at its end. Two-game matches (an even bestOf) have no
// games to win: each side can win every game, so the pips are the match's games
export function seriesOf(bestOf: number, reel: ReelItem[], facts: Map<number, RoundFacts>, cur: number | null, rs: ReplayState | null): SeriesView {
  const need = bestOf > 1 && bestOf % 2 === 0 ? bestOf : Math.max(1, Math.ceil(Math.max(1, bestOf) / 2));
  const wins: Record<Side, number> = { a: 0, b: 0 };
  const item = cur !== null ? reel[cur] : null;
  const game = item?.role === "match" ? item.matchGame ?? null : null;
  // the last round of each game of the match, in reel order
  const lastOf = new Map<number, number>();
  reel.forEach((x, i) => {
    if (x.role === "match" && x.matchGame) lastOf.set(x.matchGame, i);
  });
  for (const [g, i] of lastOf) {
    const done = game !== null ? g < game : cur !== null && i < cur;
    const deciding = cur === i && !!rs?.atEnd && (reel[i].end === "match" || reel[i].end === "win");
    if (!done && !deciding) continue;
    const f = facts.get(i);
    if (!f) continue;
    const winner = gameWinner(f);
    if (winner) wins[winner]++;
  }
  return { need, wins: { a: Math.min(need, wins.a), b: Math.min(need, wins.b) }, game };
}

function gameWinner(f: RoundFacts): Side | null {
  const { a, b } = f.score;
  if (a !== null && b !== null && a !== b) return a > b ? "a" : "b";
  return f.winner;
}

// the live score of each side: the record's teams of that side summed
export function liveScore(rs: ReplayState | null, sides: Map<number, Side>): Record<Side, number | null> {
  const out: Record<Side, number | null> = { a: null, b: null };
  for (const team of rs?.teams ?? []) {
    const side = sides.get(team.id);
    if (side) out[side] = (out[side] ?? 0) + team.score;
  }
  return out;
}
