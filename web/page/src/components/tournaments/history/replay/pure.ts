// The replay viewer's pure helpers (no page imports, so the tests run them): where a cycle is on its
// path, a replayInfo colour in CSS, tronstats' plays put on a round file's clock, the names the viewer
// shows (merged players, team names without their year), a player's colour in their team, a record
// team's colour by its name, and a round's teams when it has three or more (no two sides).
import type { ReplayState, RoundInfo } from "../../../../aa/types";
import { nameKey } from "../../../../platform/history.ts";
import type { NameMode } from "./prefs";
import type { ReplayEvent, Side, Who } from "./model";

const plainName = (name: string) => name.replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "");

// where a cycle is at t on its path (null before its first state)
export function posAt(path: number[], t: number): [number, number] | null {
  const n = Math.floor(path.length / 6);
  if (!n || t < path[0]) return null;
  let lo = 0;
  let hi = n - 1;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (path[mid * 6] <= t) lo = mid;
    else hi = mid - 1;
  }
  const k = lo * 6;
  const dt = Math.min(t - path[k], 4);
  return [path[k + 1] + path[k + 3] * path[k + 5] * dt, path[k + 2] + path[k + 4] * path[k + 5] * dt];
}

// a colour of replayInfo (0..255 a channel; 0..1 floats are taken too) in CSS
export function infoColour(c: readonly number[] | undefined): string {
  if (!c || c.length < 3) return "#b3bfcf";
  const unit = Math.max(c[0], c[1], c[2]) <= 1 && !Number.isInteger(c[0] + c[1] + c[2]) ? 255 : 1;
  const ch = (v: number) => Math.round(Math.max(0, Math.min(255, v * unit)));
  return "rgb(" + ch(c[0]) + "," + ch(c[1]) + "," + ch(c[2]) + ")";
}

// ---- events from tronstats (the pack's events member) -----------------------------------------

export interface PackEvent {
  t: number;
  kind: string; // "kill" (only its time and victim, to set the clock), "cut", "hole", "center", "doubleDef"
  team?: string | null; // the record's team name ("Team gold")
  x?: number | null;
  y?: number | null;
  who?: string | null; // in-game names
  target?: string | null;
  by?: string | null;
  ok?: boolean;
  converted?: boolean;
  points?: number; // a kill: what the server gave the killer for it
}

// a round's tronstats events on its clock: tronstats counts from the cycles' release, the round file
// from its start, so the shift is the kills' (their victims' deaths in the file), else none
// how far tronstats' clock is behind the round file's: the median of its kills against their victims' deaths
export function packShift(list: PackEvent[], info: RoundInfo): number {
  const byName = new Map(info.players.map((p) => [nameKey(plainName(p.name)), p]));
  const shifts: number[] = [];
  for (const e of list) {
    if (e.kind !== "kill" || !e.target) continue;
    const id = byName.get(nameKey(plainName(e.target)))?.id;
    const death = info.deaths.filter((d) => d.player === id).sort((p, q) => Math.abs(p.t - e.t) - Math.abs(q.t - e.t))[0];
    if (death && Math.abs(death.t - e.t) < 8) shifts.push(death.t - e.t);
  }
  shifts.sort((p, q) => p - q);
  return shifts.length ? shifts[shifts.length >> 1] : 0;
}

// tronstats' points on the round's own events: a kill's (the same victim within 1.5 s on the round file's clock),
// and a side's base taken (the same side within 3 s)
export function withKillPoints(events: ReplayEvent[], list: PackEvent[], info: RoundInfo, sides: Map<number, Side> = new Map()): ReplayEvent[] {
  const kills = list.filter((e) => e.kind === "kill" && e.target && typeof e.points === "number");
  const bases = list.filter((e) => e.kind === "conquest" && e.team && typeof e.points === "number");
  if (!kills.length && !bases.length) return events;
  const shift = packShift(list, info);
  const used = new Set<number>();
  const usedBase = new Set<number>();
  const sideOfTeam = (name: string) => {
    const team = info.teams.find((x) => nameKey(plainName(x.name)) === nameKey(name));
    return team ? sides.get(team.id) ?? null : null;
  };
  return events.map((e) => {
    if (e.kind === "conquest" && e.team && e.points === undefined) {
      const at = bases.findIndex((b, i) => !usedBase.has(i) && sideOfTeam(b.team as string) === e.team && Math.abs(b.t + shift - e.t) <= 3);
      if (at < 0) return e;
      usedBase.add(at);
      return { ...e, points: bases[at].points };
    }
    if ((e.kind !== "kill" && e.kind !== "teamkill") || !e.target) return e;
    const victim = nameKey(plainName(e.target.name));
    let best = -1;
    kills.forEach((k, i) => {
      if (used.has(i) || nameKey(plainName(k.target as string)) !== victim || Math.abs(k.t + shift - e.t) > 1.5) return;
      if (best < 0 || Math.abs(k.t + shift - e.t) < Math.abs(kills[best].t + shift - e.t)) best = i;
    });
    if (best < 0) return e;
    used.add(best);
    return { ...e, points: kills[best].points };
  });
}

export function eventsOfPack(list: PackEvent[], info: RoundInfo, sides: Map<number, Side>): ReplayEvent[] {
  const byName = new Map(info.players.map((p) => [nameKey(plainName(p.name)), p]));
  const who = (name: string | null | undefined): Who | null => {
    if (!name) return null;
    const p = byName.get(nameKey(plainName(name)));
    return { id: p?.id ?? null, name: p ? plainName(p.name) : name, colour: p ? infoColour(p.color) : "#b3bfcf", side: p && p.team !== null ? sides.get(p.team) ?? null : null };
  };
  const shift = packShift(list, info);
  const teamSide = (name: string | null | undefined): Side | null => {
    if (!name) return null;
    const team = info.teams.find((x) => nameKey(plainName(x.name)) === nameKey(name));
    return team ? sides.get(team.id) ?? null : null;
  };
  const out: ReplayEvent[] = [];
  // tronstats' points for teams (a base taken, a sumo zone held): one line for the teams that got the same points at
  // one moment; a side's base taken is the round file's own conquest (withPackPoints puts the points on it)
  const teamLook = (name: string) => {
    const team = info.teams.find((x) => nameKey(plainName(x.name)) === nameKey(name));
    // a team of one player (sumobar) is named as its player, as the score bar names it
    const members = team ? info.players.filter((p) => p.team === team.id) : [];
    const shown = members.length === 1 ? plainName(members[0].name) : team ? plainName(team.name) : name;
    return { name: shown, colour: team ? infoColour(team.color) : "#b3bfcf", side: team ? sides.get(team.id) ?? null : null };
  };
  list.forEach((e, i) => {
    if (e.kind !== "conquest" || !e.team) return;
    const t = e.t + shift;
    if (t < 0 || t > info.length + 1) return;
    const look = teamLook(e.team);
    if (look.side) return;
    const last = out[out.length - 1];
    if (last && last.kind === "conquest" && last.teams && Math.abs(last.t - t) < 0.05 && last.points === e.points) {
      last.teams.push({ name: look.name, colour: look.colour });
      return;
    }
    out.push({ key: "q" + i, t, kind: "conquest", actor: null, target: null, team: null, lost: null, x: null, y: null, points: e.points, teams: [{ name: look.name, colour: look.colour }] });
  });
  list.forEach((e, i) => {
    if (e.kind !== "cut" && e.kind !== "hole" && e.kind !== "center") return;
    const t = e.t + shift;
    if (t < 0 || t > info.length + 1) return;
    out.push({
      key: "x" + i,
      t,
      kind: e.kind,
      actor: who(e.who),
      target: who(e.target),
      by: who(e.by),
      team: teamSide(e.team),
      lost: null,
      x: e.x ?? null,
      y: e.y ?? null,
      ok: e.kind === "center" ? !!e.ok : e.kind === "hole" ? !!e.converted : undefined
    });
  });
  return out;
}

// ---- names ----------------------------------------------------------------------------------------


const TAG_SPLIT = /[|[\]/\\:]+/;

// a player's name as the viewer shows it: their tronstats nickname (tied to their login, the pack's nicks), else the
// archive's merged player (the pack's links, else the name without its clan tag when that is a roster name of its side),
// or as the recording has it
export function shownName(name: string, mode: NameMode, links: Record<string, string> | null, roster: string[], nicks?: Record<string, string> | null): string {
  const plain = plainName(name).trim();
  if (mode === "recording") return plain;
  const nick = nicks?.[plain];
  if (nick) return nick;
  const linked = links?.[plain];
  if (linked) return linked;
  const keys = new Map(roster.map((r) => [nameKey(r), r]));
  const direct = keys.get(nameKey(plain));
  if (direct) return direct;
  // a clan tag before or after a separator ("ct|kestrel", "kestrel|ct", "[ct]kestrel")
  for (const part of plain.split(TAG_SPLIT)) {
    if (part.length < 2) continue;
    const hit = keys.get(nameKey(part));
    if (hit) return hit;
  }
  return plain;
}

// a team's name without the year it carries in the archive ("Driftglass 2022": "Driftglass")
export function teamShownName(name: string): string {
  const cut = name.replace(/\s*[([]?(?:19|20)\d\d[)\]]?\s*$/, "").trim();
  return cut || name;
}

// a player's colour as the game draws their cycle in a team: the team's colour with a little of their own
// (ePlayerNetID::Color: 5 parts team to 2 red, 1 green, 2 blue of their own). own: 0..15 a channel
export function teamTint(own: readonly number[] | undefined, team: string): string {
  const base = cssRgb(team);
  if (!base || !own || own.length < 3) return team;
  const w = [2, 1, 2];
  const ch = (i: number) => {
    const o = Math.max(0, Math.min(15, own[i])) / 15;
    return Math.round(((w[i] * o + 5 * (base[i] / 255)) / (5 + w[i])) * 255);
  };
  return "rgb(" + ch(0) + "," + ch(1) + "," + ch(2) + ")";
}

function cssRgb(c: string): [number, number, number] | null {
  const hex = /^#([0-9a-f]{6})$/i.exec(c.trim());
  if (hex) {
    const n = parseInt(hex[1], 16);
    return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
  }
  const rgb = /^rgb\((\d+),\s*(\d+),\s*(\d+)\)$/.exec(c.trim());
  return rgb ? [Number(rgb[1]), Number(rgb[2]), Number(rgb[3])] : null;
}

// the events as the feed and the timeline show them: a hole's own death (its maker crashed into their own
// team's wall or a wall of no one's: no points) is the hole's line, not a second one
export function foldHoles(events: ReplayEvent[]): ReplayEvent[] {
  const holes = events.filter((e) => e.kind === "hole" && e.actor?.id != null);
  if (!holes.length) return events;
  return events.filter(
    (e) =>
      !((e.kind === "suicide" || e.kind === "teamkill" || e.kind === "death") && e.target?.id != null && holes.some((h) => h.actor?.id === e.target?.id && Math.abs(h.t - e.t) <= 1))
  );
}

// a record team's colour by the word in its name ("Team gold"), the game's team colours, toned for
// the page (gold kept apart from the page's winner gold, blue and cyan apart from the trail)
const TEAM_WORDS: [RegExp, string][] = [
  [/gold|yellow/i, "#e3b024"],
  [/blue/i, "#3f7ff2"],
  [/red/i, "#e5484d"],
  [/green/i, "#3dbd6a"],
  [/violet|purple/i, "#9a6cf2"],
  [/orange/i, "#ef8a2e"],
  [/cyan|teal|ugly/i, "#25b0a3"],
  [/pink|magenta/i, "#e05bb4"],
  [/white/i, "#d9dee6"],
  [/grey|gray/i, "#8995a6"]
];

export function recordTeamColour(name: string): string | null {
  const plain = plainName(name);
  for (const [word, colour] of TEAM_WORDS) if (word.test(plain)) return colour;
  return null;
}

// ---- three teams or more ----------------------------------------------------------------------

// a record team as the viewer shows it when the round has three teams or more (team sumo, sumobar):
// no two sides, every team in its own colour
export interface TeamLook {
  id: number;
  name: string;
  short: string; // for a narrow screen: "Team gold" as "gold"
  colour: string;
  score: number;
  players: ReplayState["players"];
}

// The round's teams when there are three or more and no side holds them (a match of two sides never
// comes here): in the record's order (by id, so a team keeps its place as the scores change), each
// team's colour from the round file, else the word in its name, else its first player's cycle.
export function manyTeams(rs: ReplayState | null, sides: Map<number, Side>, colours: Map<number, string> | undefined, cycle: (c: [number, number, number]) => string): TeamLook[] | null {
  const teams = rs?.teams ?? [];
  if (teams.length < 3 || teams.some((team) => sides.has(team.id))) return null;
  return [...teams]
    .sort((p, q) => p.id - q.id)
    .map((team) => {
      const players = rs!.players.filter((p) => p.team === team.id).sort((p, q) => p.id - q.id);
      const first = players.find((p) => p.color?.length >= 3);
      const colour = colours?.get(team.id) ?? recordTeamColour(team.name) ?? (first ? cycle(first.color) : "#8995a6");
      const name = plainName(team.name);
      return { id: team.id, name, short: name.replace(/^team\s+/i, "") || name, colour, score: team.score, players };
    });
}

// The teams the score bar names: up to four in the record's order; of more (a free for all, sumobar) the four in the
// lead at the time, first place first (equal points: the team with more players alive, then the record's order).
export const BAR_TEAMS = 4;
export function leadingTeams(teams: TeamLook[]): TeamLook[] {
  if (teams.length <= BAR_TEAMS) return teams;
  const alive = (x: TeamLook) => x.players.filter((p) => p.alive).length;
  return [...teams].sort((p, q) => q.score - p.score || alive(q) - alive(p) || p.id - q.id).slice(0, BAR_TEAMS);
}

// a round the client built but cannot play (its arena's size is not known): the viewer says so, it does not play it
export const cannotBuild = (s: ReplayState | null): boolean => !!s && !s.loading && s.wrongArena === true;

// the teams in two columns for the edges: the first half at the left, the rest at the right
export function teamColumns<T>(teams: T[]): [T[], T[]] {
  const half = Math.ceil(teams.length / 2);
  return [teams.slice(0, half), teams.slice(half)];
}

// what Esc does in the viewer, the first that applies: the CLIP panel, the video sheet, the menu, the chat closes, the
// layers hidden with H come back; with nothing open, the leave question opens (Esc never leaves at
// once). A held Esc opens no question
export type EscapeStep = "clip" | "video" | "menu" | "chat" | "clean" | "ask" | "none";
export function escapeStep(s: { clipOpen: boolean; videoOpen: boolean; menu: boolean; chatOpen: boolean; clean: boolean; repeat: boolean }): EscapeStep {
  if (s.clipOpen) return "clip";
  if (s.videoOpen) return "video";
  if (s.menu) return "menu";
  if (s.chatOpen) return "chat";
  if (s.clean) return "clean";
  return s.repeat ? "none" : "ask";
}
