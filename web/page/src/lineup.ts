// The next round's lineup: a room with LINEUP 1 sends it (the API's `lineup` event, src/tron/gLineup.h) to
// clients that show it, on every change; the LINEUP view (components/Lineup.tsx) draws it and moves players with the
// room's /lineup command. The columns are the teams in the room's order, then the spectators (index `teams.length`).
//   a move   a swap of two players (teams and places), or a player put in at a place of a column (the places after it
//            move down; a team with no room takes nobody this way: a swap is the way in)
//   who      a player at the room's ACCESS_LEVEL_LINEUP (canManage) moves every player; any other only their own row,
//            and swaps only team player for team player (never a spectator into a team player's place, gLineup::Check)
//   changes  the rows a new lineup moved (they flash once): those that changed column, and in a column those out of
//            the longest run that kept its order
export interface LineupTeam {
  id: number; // the team's network id (AaTeam.id)
  max: number; // TEAM_MAX_PLAYERS; 0: no limit
  players: number[]; // network ids by place
}

export interface Lineup {
  on: boolean;
  canManage: boolean;
  revision: number;
  teams: LineupTeam[];
  spectators: number[];
  leaders: number[];
}

export const NO_LINEUP: Lineup = { on: false, canManage: false, revision: 0, teams: [], spectators: [], leaders: [] };

// the columns' players: teams first, the spectators last
export type Columns = number[][];

export type LineupTarget = { type: "swap"; id: number; with: number } | { type: "insert"; id: number; col: number; idx: number };

const ids = (v: unknown): number[] | null => (Array.isArray(v) && v.every((x) => Number.isInteger(x) && x >= 0) ? (v as number[]) : null);

// the event as the client sends it; null when it is not one
export function readLineup(raw: unknown): Lineup | null {
  if (!raw || typeof raw !== "object") return null;
  const r = raw as Record<string, unknown>;
  if (typeof r.on !== "boolean") return null;
  const teams: LineupTeam[] = [];
  if (Array.isArray(r.teams))
    for (const t of r.teams) {
      const team = t as Record<string, unknown>;
      const players = ids(team?.players);
      if (!players || typeof team.id !== "number" || typeof team.max !== "number") return null;
      teams.push({ id: team.id, max: team.max, players });
    }
  return {
    on: r.on,
    canManage: r.canManage === true,
    revision: typeof r.revision === "number" ? r.revision : 0,
    teams,
    spectators: ids(r.spectators) ?? [],
    leaders: ids(r.leaders) ?? []
  };
}

export function columnsOf(l: Lineup): Columns {
  return [...l.teams.map((t) => [...t.players]), [...l.spectators]];
}

export function specCol(l: Lineup): number {
  return l.teams.length;
}

export function where(cols: Columns, id: number): { col: number; idx: number } | null {
  for (let c = 0; c < cols.length; c++) {
    const i = cols[c].indexOf(id);
    if (i >= 0) return { col: c, idx: i };
  }
  return null;
}

// the columns after the move (the move as it is, no check)
export function applyTarget(cols: Columns, t: LineupTarget | null): Columns {
  const n = cols.map((c) => [...c]);
  if (!t) return n;
  const a = where(n, t.id);
  if (!a) return n;
  if (t.type === "swap") {
    const b = where(n, t.with);
    if (!b) return n;
    n[a.col][a.idx] = t.with;
    n[b.col][b.idx] = t.id;
    return n;
  }
  if (t.col < 0 || t.col >= n.length) return n;
  n[a.col].splice(a.idx, 1);
  n[t.col].splice(Math.min(Math.max(0, t.idx), n[t.col].length), 0, t.id);
  return n;
}

// whether the player can be put in at a place of the column: their own column, the spectators, a team with room
export function roomFor(l: Lineup, cols: Columns, id: number, col: number): boolean {
  if (col === specCol(l)) return true;
  const w = where(cols, id);
  const max = l.teams[col]?.max ?? 0;
  return !!w && (w.col === col || max <= 0 || cols[col].length < max);
}

// a swap of the two players the room takes from this client: a leader swaps anyone; any other player one team player
// for another (a swap with a spectator sends a team player to the spectators: the leaders' move)
export function swapAllowed(l: Lineup, cols: Columns, a: number, b: number): boolean {
  const wa = where(cols, a);
  const wb = where(cols, b);
  if (!wa || !wb || a === b || (wa.col === specCol(l) && wb.col === specCol(l))) return false;
  return l.canManage || (wa.col !== specCol(l) && wb.col !== specCol(l));
}

// the move is one the room takes now (the same rules as gLineup::Check)
export function targetValid(l: Lineup, cols: Columns, t: LineupTarget): boolean {
  const a = where(cols, t.id);
  if (!a) return false;
  if (t.type === "swap") return swapAllowed(l, cols, t.id, t.with);
  return t.col >= 0 && t.col <= specCol(l) && roomFor(l, cols, t.id, t.col);
}

export function canMove(l: Lineup, id: number, mine: readonly number[]): boolean {
  return l.on && (l.canManage || mine.includes(id));
}

// the room's command for the move, made on revision `l.revision`; null when it changes nothing
export function commandOf(l: Lineup, cols: Columns, t: LineupTarget): string | null {
  const next = applyTarget(cols, t);
  if (same(cols, next)) return null;
  if (t.type === "swap") return `/lineup swap #${t.id} #${t.with} @${l.revision}`;
  if (t.col === specCol(l)) return `/lineup move #${t.id} spec @${l.revision}`;
  const place = next[t.col].indexOf(t.id) + 1;
  return `/lineup move #${t.id} #${l.teams[t.col].id} ${place} @${l.revision}`;
}

export function same(a: Columns, b: Columns): boolean {
  return a.length === b.length && a.every((c, i) => c.length === b[i].length && c.every((id, j) => id === b[i][j]));
}

// the longest run of `a` that `b` keeps in the same order (both without repeats); of runs as long, the one with the
// most players on the same place (a swap of two keeps the ones between them)
function keptInOrder(a: number[], b: number[]): Set<number> {
  const m = a.length;
  const n = b.length;
  const len: number[][] = Array.from({ length: m + 1 }, () => new Array<number>(n + 1).fill(0));
  for (let i = m - 1; i >= 0; i--)
    for (let j = n - 1; j >= 0; j--) len[i][j] = a[i] === b[j] ? len[i + 1][j + 1] + 100 + (i === j ? 1 : 0) : Math.max(len[i + 1][j], len[i][j + 1]);
  const kept = new Set<number>();
  for (let i = 0, j = 0; i < m && j < n; ) {
    if (a[i] === b[j]) {
      kept.add(a[i]);
      i++;
      j++;
    } else if (len[i + 1][j] >= len[i][j + 1]) i++;
    else j++;
  }
  return kept;
}

// the players a change of the lineup moved (not the ones it only pushed along); a player who came or went is not one
export function movedBy(before: Columns, after: Columns): number[] {
  const out: number[] = [];
  for (let c = 0; c < after.length; c++) {
    const col = after[c];
    const old = before[c] ?? [];
    const stayed = col.filter((id) => old.includes(id));
    const kept = keptInOrder(old.filter((id) => col.includes(id)), stayed);
    for (const id of col) {
      const was = where(before, id);
      if (!was) continue;
      if (was.col !== c || !kept.has(id)) out.push(id);
    }
  }
  return out;
}
