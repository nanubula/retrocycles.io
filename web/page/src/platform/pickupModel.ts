// Pickup matches: the rules of the public list, with no
// fetch and no React, so the tests run them alone (tests/pickupMatches.test.ts). Anyone can watch a
// pickup match, with no sign-in. The platform answers (README "Pickup replays"):
//   GET /v1/replays/pickup?mode=&player=&before=&limit=  -> { matches: [...], next }  (newest first;
//       `next` is the cursor of the next page, `before`, null at the end)
//   GET /v1/replays/pickup/{matchId}                     -> { match, rounds: [...] }
//   GET /v1/replays/pickup/{matchId}/pack                -> .rcgp (rounds, public chat, names)
// 404 on the list: the platform has pickup replays off (the section is not shown). 429: too many
// reads from this network (a calm message and TRY AGAIN; Retry-After when the platform sends it).
// A match from before the rooms recorded it is rebuilt from the tronstats match log (`source: "log"`);
// the page shows no difference.

export interface PickupTeam {
  name: string;
  score: number | null;
  won: boolean;
  players: string[]; // in-game names
  stats?: PlayerStats[]; // the details' answer only; absent for old matches
  color?: string; // "#rrggbb": a team named after its one player (sumobar), their cycle's colour as the replay draws it
}

// a player's match in numbers (GET /v1/replays/pickup/{id}: match.teams[].stats)
export interface PlayerStats {
  name: string;
  kills: number | null;
  deaths: number | null;
  points: number | null;
}

export interface PickupMatch {
  id: string;
  room: string; // the room's name
  mode: string | null; // the platform's mode: fort, tst, sbt
  startedAt: number; // unix seconds
  endedAt: number;
  rounds: number;
  teams: PickupTeam[];
  source: "log" | "recorded";
  pack: string | null; // the pack's version: its address with it is the one browsers may keep for good
}

export interface PickupPage {
  matches: PickupMatch[];
  next: string | null;
}

export interface PickupRound {
  id: string;
  round: number;
  startedAt: number;
  endedAt: number;
  winner: string | null; // the team that won the round; null: nobody, or not known
  scores: { team: string; score: number }[]; // the teams' scores after the round, in the match's team order
}

export interface PickupDetail {
  match: PickupMatch;
  rounds: PickupRound[];
}

// ---- the modes --------------------------------------------------------------------------------

export type PickupMode = "fort" | "tst" | "sbt";

// the filter's modes in their order
export const PICKUP_MODES: PickupMode[] = ["fort", "tst", "sbt"];

// a match's mode as one of the filter's, from the platform's word for it (fort, qp-fort, fortress, ...)
export function pickupModeOf(mode: string | null | undefined): PickupMode | null {
  const m = (mode ?? "").toLowerCase().replace(/^(qp|pickup)-/, "");
  if (!m) return null;
  if (m === "sbt" || m.includes("sumobar")) return "sbt";
  if (m === "tst" || m.includes("teamsumo") || m.includes("team-sumo") || m.includes("sumo")) return "tst";
  if (m.includes("fort")) return "fort";
  return null;
}

// ---- a match's link --------------------------------------------------------------------------

// the match of a match link's path (/pickup/<id>, also under /2/), else null
export function pickupIdOf(path: string): string | null {
  const m = /\/pickup\/(\d{1,18})\/?$/.exec(path);
  return m ? m[1] : null;
}

// A moment of a match in its link: ?round=<n>&t=<seconds> (round n counts from 1; t the second of that round).
// round: the viewer's round (from 0). Null when the address has no moment or a bad one.
export function pickupMomentOf(search: string): { round: number; t: number } | null {
  const q = new URLSearchParams(search);
  const r = q.get("round");
  const s = q.get("t");
  if (r === null && s === null) return null;
  const round = r === null ? 1 : /^\d{1,3}$/.test(r) ? Number(r) : 0;
  const t = s === null ? 0 : /^\d{1,5}$/.test(s) ? Number(s) : -1;
  return round >= 1 && t >= 0 ? { round: round - 1, t } : null;
}

// the link's query for a moment (round: the viewer's, from 0)
export function pickupMomentQuery(round: number, t: number): string {
  return "?round=" + (Math.max(0, Math.floor(round)) + 1) + "&t=" + Math.max(0, Math.floor(t));
}

// the address's query without a moment (the other parameters as written)
export function withoutMoment(search: string): string {
  if (!search || search === "?") return "";
  const kept = search.slice(1).split("&").filter((part) => part !== "" && !/^(round|t)(=|$)/.test(part));
  return kept.length ? "?" + kept.join("&") : "";
}

// A cycle's colour for text on the dark page: its light lifted to where the darkest reads (4.5 to 1 and
// more on the page's night), the hue as it is. A colour that is light enough stays.
export function inkOf(color: string): string {
  const n = parseInt(color.slice(1), 16);
  const rgb = [(n >> 16) & 255, (n >> 8) & 255, n & 255];
  const lin = (v: number) => (v / 255 <= 0.04045 ? v / 255 / 12.92 : ((v / 255 + 0.055) / 1.055) ** 2.4);
  const light = (c: number[]) => 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2]);
  let c = rgb;
  for (let f = 0.05; light(c) < 0.24 && f <= 1; f += 0.05) c = rgb.map((v) => Math.round(v + (255 - v) * f));
  return "#" + c.map((v) => v.toString(16).padStart(2, "0")).join("");
}

// ---- the request ------------------------------------------------------------------------------

export const PICKUP_PAGE = 30; // matches a page (the platform takes at most 50)

export interface PickupFilter {
  mode: PickupMode | null;
  player: string; // a player's name, or part of it; "" for all
}

// the player search as sent: trimmed, single spaces; under 2 letters it is no search
export function playerQuery(player: string): string {
  const p = player.replace(/\s+/g, " ").trim();
  return p.length >= 2 ? p.slice(0, 32) : "";
}

export function filterKey(f: PickupFilter): string {
  return (f.mode ?? "") + "|" + playerQuery(f.player).toLowerCase();
}

// the list's query string
export function pickupQuery(f: PickupFilter, before: string | null, limit = PICKUP_PAGE): string {
  const q = new URLSearchParams();
  if (f.mode) q.set("mode", f.mode);
  const p = playerQuery(f.player);
  if (p) q.set("player", p);
  if (before) q.set("before", before);
  q.set("limit", String(Math.max(1, Math.min(50, limit))));
  return "?" + q.toString();
}

// ---- the answers, read with care --------------------------------------------------------------

const str = (v: unknown): string | null => (typeof v === "string" ? v : typeof v === "number" ? String(v) : null);
const num = (v: unknown): number | null => (typeof v === "number" && Number.isFinite(v) ? v : null);
const obj = (v: unknown): Record<string, unknown> => (v && typeof v === "object" ? (v as Record<string, unknown>) : {});

function readTeam(v: unknown): PickupTeam | null {
  const t = obj(v);
  const name = str(t.name);
  if (name === null) return null;
  const players = Array.isArray(t.players) ? t.players.map((p) => (typeof p === "string" ? p : str(obj(p).name))).filter((p): p is string => !!p) : [];
  const team: PickupTeam = { name, score: num(t.score), won: t.won === true, players };
  const color = str(t.color);
  if (color && /^#[0-9a-f]{6}$/i.test(color)) team.color = color;
  if (Array.isArray(t.stats)) {
    const stats = t.stats
      .map((x): PlayerStats | null => {
        const o = obj(x);
        const who = str(o.name);
        return who ? { name: who, kills: num(o.kills), deaths: num(o.deaths), points: num(o.points) } : null;
      })
      .filter((x): x is PlayerStats => !!x);
    if (stats.length) team.stats = stats;
  }
  return team;
}

export function readMatch(v: unknown): PickupMatch | null {
  const m = obj(v);
  const id = str(m.id);
  if (id === null) return null;
  const startedAt = num(m.startedAt) ?? 0;
  return {
    id,
    room: str(m.room) ?? "",
    mode: str(m.mode),
    startedAt,
    endedAt: Math.max(startedAt, num(m.endedAt) ?? startedAt),
    rounds: Math.max(0, num(m.rounds) ?? 0),
    teams: (Array.isArray(m.teams) ? m.teams : []).map(readTeam).filter((t): t is PickupTeam => !!t),
    source: m.source === "log" ? "log" : "recorded",
    pack: str(m.pack)
  };
}

export function readPage(v: unknown): PickupPage {
  const p = obj(v);
  const matches = (Array.isArray(p.matches) ? p.matches : []).map(readMatch).filter((m): m is PickupMatch => !!m);
  const next = str(p.next);
  return { matches, next: next && matches.length ? next : null };
}

// a round's scores: [{team, score}] or {team: score}, put in the match's team order
function readScores(v: unknown, teams: PickupTeam[]): PickupRound["scores"] {
  let list: { team: string; score: number }[] = [];
  if (Array.isArray(v)) {
    list = v
      .map((x) => {
        const o = obj(x);
        const team = str(o.team) ?? str(o.name);
        const score = num(o.score);
        return team !== null && score !== null ? { team, score } : null;
      })
      .filter((x): x is { team: string; score: number } => !!x);
  } else if (v && typeof v === "object") {
    list = Object.entries(v as Record<string, unknown>)
      .filter(([, s]) => num(s) !== null)
      .map(([team, s]) => ({ team, score: s as number }));
  }
  const at = (name: string) => {
    const i = teams.findIndex((t) => t.name === name);
    return i < 0 ? teams.length : i;
  };
  return list.sort((a, b) => at(a.team) - at(b.team));
}

export function readDetail(v: unknown, fallback: PickupMatch | null = null): PickupDetail | null {
  const d = obj(v);
  const match = readMatch(d.match) ?? fallback;
  if (!match) return null;
  const rounds = (Array.isArray(d.rounds) ? d.rounds : [])
    .map((x, i): PickupRound | null => {
      const r = obj(x);
      const startedAt = num(r.startedAt) ?? 0;
      return {
        id: str(r.id) ?? String(i),
        round: num(r.round) ?? i + 1,
        startedAt,
        endedAt: Math.max(startedAt, num(r.endedAt) ?? startedAt),
        winner: str(r.winner),
        scores: readScores(r.scores, match.teams)
      };
    })
    .filter((r): r is PickupRound => !!r)
    .sort((a, b) => a.round - b.round || a.startedAt - b.startedAt);
  return { match, rounds };
}

// ---- the list and its pages -------------------------------------------------------------------

export type PickupError = "off" | "limited" | "failed";

// what a failed read means: 404 the section is off, 429 too many reads, else it did not load
export function errorOf(status: number): PickupError {
  if (status === 404) return "off";
  if (status === 429) return "limited";
  return "failed";
}

export interface PickupList {
  key: string; // filterKey of the list shown
  status: "idle" | "loading" | "ready" | PickupError;
  matches: PickupMatch[];
  next: string | null;
  more: "idle" | "loading" | "limited" | "failed"; // the next page's read
  retryAfter: number | null; // seconds, with "limited"
}

export const EMPTY_LIST: PickupList = { key: "", status: "idle", matches: [], next: null, more: "idle", retryAfter: null };

export type PickupAction =
  | { type: "start"; key: string } // a new filter: the first page is read
  | { type: "more"; key: string } // the next page is read
  | { type: "page"; key: string; page: PickupPage; append: boolean }
  | { type: "fail"; key: string; error: PickupError; retryAfter: number | null; append: boolean };

// the list's state from one read to the next; an answer for another filter than the one shown is dropped
export function pickupReducer(s: PickupList, a: PickupAction): PickupList {
  if (a.type === "start") {
    // the same filter again (TRY AGAIN, a return to the page): the rows stay while it reads
    const same = s.key === a.key && s.status === "ready";
    return { key: a.key, status: same ? "ready" : "loading", matches: same ? s.matches : [], next: same ? s.next : null, more: "idle", retryAfter: null };
  }
  if (a.key !== s.key) return s;
  if (a.type === "more") return s.next && s.more !== "loading" ? { ...s, more: "loading", retryAfter: null } : s;
  if (a.type === "page") {
    const matches = a.append ? mergePages(s.matches, a.page.matches) : a.page.matches;
    return { ...s, status: "ready", matches, next: a.page.next, more: "idle", retryAfter: null };
  }
  // a failed next page keeps the rows; "off" there still hides the section
  if (a.append && a.error !== "off") return { ...s, more: a.error, retryAfter: a.retryAfter };
  return { ...s, status: a.error, more: "idle", retryAfter: a.retryAfter, ...(a.error === "off" ? { matches: [], next: null } : {}) };
}

// the next page after the rows shown: a match already there once (a new match pushes the pages along)
export function mergePages(have: PickupMatch[], page: PickupMatch[]): PickupMatch[] {
  const seen = new Set(have.map((m) => m.id));
  return [...have, ...page.filter((m) => !seen.has(m.id) && (seen.add(m.id), true))];
}

// ---- what a row shows -------------------------------------------------------------------------

export function matchSeconds(m: { startedAt: number; endedAt: number }): number {
  return Math.max(0, m.endedAt - m.startedAt);
}

export function winnerOf(m: PickupMatch): PickupTeam | null {
  const won = m.teams.filter((t) => t.won);
  return won.length === 1 ? won[0] : null;
}

const CODES = /0x(?:RESETT|[0-9a-fA-F]{6})/g;
const plain = (name: string) => name.replace(CODES, "");

// does a name hold the search (no colour codes, no case)
export function nameHas(name: string, query: string): boolean {
  const q = playerQuery(query).toLowerCase();
  return !!q && plain(name).toLowerCase().includes(q);
}

// the first page to show at first: My games when the player has games, else Pickup matches; a section
// the player chose in this session stays (CLIPS too)
export type Section = "mine" | "pickup" | "clips";

export function firstSection(remembered: string | null, hasGames: boolean, pickupOn: boolean): Section {
  if (!pickupOn) return "mine";
  if (remembered === "mine" || remembered === "pickup" || remembered === "clips") return remembered;
  return hasGames ? "mine" : "pickup";
}

// the section shown: the one wanted while the platform has it on, else My games
export function shownSection(want: Section, on: { pickup: boolean; clips: boolean }): Section {
  if (want === "pickup" && !on.pickup) return "mine";
  if (want === "clips" && !on.clips) return "mine";
  return want;
}

// ---- how a match reads (the Replays page's list and details) ------------------------------------

// The rows under a day each: the newest day first, as the list comes (newest first). `rel` is 0 for
// today and 1 for yesterday in the player's own time, else null (the date names the day).
export interface DayGroup<T> {
  day: number; // ms: the day's local midnight
  rel: 0 | 1 | null;
  items: T[];
}

function localDay(ms: number): number {
  const d = new Date(ms);
  return new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime();
}

export function dayGroups<T>(items: T[], at: (x: T) => number, now = Date.now()): DayGroup<T>[] {
  const today = localDay(now);
  const out: DayGroup<T>[] = [];
  for (const x of items) {
    const day = localDay(at(x));
    const last = out[out.length - 1];
    if (last && last.day === day) last.items.push(x);
    else {
      const days = Math.round((today - day) / 86400000);
      out.push({ day, rel: days === 0 ? 0 : days === 1 ? 1 : null, items: [x] });
    }
  }
  return out;
}

// the teams in finishing order: the winner first, then by score (a team without a score last); the
// match's order where they tie
export function finishOrder(teams: PickupTeam[]): PickupTeam[] {
  return teams
    .map((t, i) => ({ t, i }))
    .sort((a, b) => Number(b.t.won) - Number(a.t.won) || (b.t.score ?? -Infinity) - (a.t.score ?? -Infinity) || a.i - b.i)
    .map((x) => x.t);
}

// A close match, worth watching: two teams, the loser within 10% of the winner's score; three teams or
// more, the first two within 5%. A match without the scores is not close.
export function isClose(teams: PickupTeam[]): boolean {
  if (teams.length < 2 || teams.some((t) => t.score === null)) return false;
  const [a, b] = finishOrder(teams);
  const top = a.score as number;
  const next = b.score as number;
  if (top <= 0) return false;
  return top - next <= top * (teams.length === 2 ? 0.1 : 0.05);
}

// The momentum strip: each round's part of the strip's width, in proportion to its length; a short
// round keeps at least `least` of an even share, so it stays a cell that a finger can find.
export function stripShares(lengths: number[], least = 0.35): number[] {
  if (!lengths.length) return [];
  const even = 1 / lengths.length;
  const total = lengths.reduce((a, s) => a + Math.max(0, s), 0);
  if (total <= 0) return lengths.map(() => even);
  const raw = lengths.map((s) => Math.max(0, s) / total);
  // the short rounds take their floor; the rest share what is left in proportion
  const floor = even * least;
  const small = raw.map((r) => r < floor);
  const bigTotal = raw.reduce((a, r, i) => a + (small[i] ? 0 : r), 0);
  const left = 1 - floor * small.filter(Boolean).length;
  return raw.map((r, i) => (small[i] ? floor : bigTotal > 0 ? (r / bigTotal) * left : floor));
}

// How a row lays its teams out: two teams a line each with all their players; three teams or more a
// column each; a free for all (sumobar: no team has more than one player) the players by place.
export type RowShape = "lines" | "columns" | "places";

export function rowShape(teams: PickupTeam[]): RowShape {
  if (teams.length <= 2) return "lines";
  return teams.every((t) => t.players.length <= 1) ? "places" : "columns";
}

// the places of teams in finishing order; equal scores share a place (the winner keeps the first)
export function placesOf(order: PickupTeam[]): number[] {
  const out: number[] = [];
  order.forEach((t, i) => {
    const prev = order[i - 1];
    out.push(prev && !prev.won && t.score !== null && t.score === prev.score ? out[i - 1] : i + 1);
  });
  return out;
}

// a team's players in the details: by points, the most first (no points: last, in the team's order)
export function statsOrder(stats: PlayerStats[]): PlayerStats[] {
  return stats
    .map((s, i) => ({ s, i }))
    .sort((a, b) => (b.s.points ?? -Infinity) - (a.s.points ?? -Infinity) || a.i - b.i)
    .map((x) => x.s);
}

// the match's top scorer: the one player with the most points (a tie, or no points: nobody)
export function topScorer(teams: PickupTeam[]): string | null {
  const all = teams.flatMap((t) => t.stats ?? []).filter((s) => s.points !== null);
  if (!all.length) return null;
  const best = Math.max(...all.map((s) => s.points as number));
  const at = all.filter((s) => s.points === best);
  return at.length === 1 && best > 0 ? at[0].name : null;
}
