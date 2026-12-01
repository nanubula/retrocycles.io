// The Esc menu's room panel (GameMenu.tsx; the game-drawn menu has the same in src/tron/gHudMenuSort.cpp): the players
// grouped by team, and the groups set in columns so a room of 8 teams and 32 players fits on a 1280 x 720 screen with
// no scroll.
//   groups   a team game: one group a team, the player's own team first, then the game's team order; in a group the
//            people by name, then the bots; the players on no team last. Not a team game (every player on a team of
//            their own): one group with no head, the players as before
//   columns  the rows (a team's head, a player) cut into 1 to 3 columns, the fewest whose tallest column fits the
//            height; a cut falls between two teams where it can, else between two players, never just after a head
import type { AaPlayer, AaTeam } from "./aa/types";

export interface RoomTeam {
  id: number | null; // null: the players on no team
  name: string;
  color: [number, number, number] | null; // the game's 0-15 colour; null on no team
  count: number; // players on it
  own: boolean; // the local player's team
  score: number | null; // the team's score where the game sends it
  team: AaTeam | null; // the game's team, for JOIN
}

export interface RoomGroup {
  team: RoomTeam | null; // null: no head (not a team game)
  players: AaPlayer[];
}

export type RoomRow = { kind: "head"; group: RoomGroup } | { kind: "player"; player: AaPlayer; group: RoomGroup };

// the rows' heights in the page's unit u (first-minute.css .rm-head, .rm-row): the head with its gap above
export const ROOM_HEAD_U = 44;
export const ROOM_ROW_U = 32;

const byName = (a: AaPlayer, b: AaPlayer) =>
  Number(!!a.bot) - Number(!!b.bot) || a.name.localeCompare(b.name, undefined, { sensitivity: "base" });

// the people by name, then the bots: a stable order for the arrows (the game's own order changes between rounds)
export function sortPlayers(players: AaPlayer[]): AaPlayer[] {
  return players.slice().sort(byName);
}

// `teams`: the game's teams (may be empty: Training, a room before its first list); `joinable`: a team choice is up, so
// the joinable teams with no player are rows too
export function roomGroups(players: AaPlayer[], teams: AaTeam[], joinable = false): RoomGroup[] {
  const shared = new Map<number, number>();
  for (const p of players) if (p.teamId !== null) shared.set(p.teamId, (shared.get(p.teamId) ?? 0) + 1);
  // a team game: a team of two or more (a game of teams of one is every player for themselves), or a team choice
  const grouped = joinable || teams.some((t) => t.players > 1) || [...shared.values()].some((n) => n > 1);
  if (!grouped) return players.length ? [{ team: null, players: sortPlayers(players) }] : [];
  const me = players.find((p) => p.local);
  const mine = me ? me.teamId : null;
  const ids: number[] = [];
  for (const t of teams) if (!ids.includes(t.id)) ids.push(t.id);
  for (const p of players) if (p.teamId !== null && !ids.includes(p.teamId)) ids.push(p.teamId);
  const groups: RoomGroup[] = [];
  for (const id of ids) {
    const on = players.filter((p) => p.teamId === id);
    const team = teams.find((t) => t.id === id) ?? null;
    // an empty team is a row only where it can be joined
    if (!on.length && !(joinable && team && team.joinable)) continue;
    const scores = on.map((p) => p.teamScore).filter((s): s is number => typeof s === "number");
    groups.push({
      team: {
        id,
        name: team ? team.name : on[0].team ?? "",
        color: team ? team.color : on[0].color,
        count: on.length,
        own: id === mine,
        score: scores.length ? Math.max(...scores) : null,
        team
      },
      players: sortPlayers(on)
    });
  }
  // the player's own team first
  groups.sort((a, b) => Number(!!b.team?.own) - Number(!!a.team?.own));
  const none = players.filter((p) => p.teamId === null);
  if (none.length) groups.push({ team: { id: null, name: "", color: null, count: none.length, own: false, score: null, team: null }, players: sortPlayers(none) });
  return groups;
}

export function roomRows(groups: RoomGroup[]): RoomRow[] {
  const rows: RoomRow[] = [];
  for (const group of groups) {
    if (group.team) rows.push({ kind: "head", group });
    for (const player of group.players) rows.push({ kind: "player", player, group });
  }
  return rows;
}

const heightOf = (row: RoomRow) => (row.kind === "head" ? ROOM_HEAD_U : ROOM_ROW_U);

// the rows cut into `count` columns at the allowed cuts, the tallest column as low as it can be (in u)
function cut(rows: RoomRow[], count: number, allowed: (i: number) => boolean): { cols: RoomRow[][]; tallest: number } | null {
  const n = rows.length;
  const pre = [0];
  for (const r of rows) pre.push(pre[pre.length - 1] + heightOf(r));
  // best[k][i]: the lowest tallest column for the first i rows in k columns
  const best: number[][] = [];
  const from: number[][] = [];
  for (let k = 0; k <= count; k++) {
    best.push(new Array(n + 1).fill(Infinity));
    from.push(new Array(n + 1).fill(-1));
  }
  best[0][0] = 0;
  for (let k = 1; k <= count; k++)
    for (let i = 1; i <= n; i++)
      for (let j = k - 1; j < i; j++) {
        if (j > 0 && !allowed(j)) continue;
        const h = Math.max(best[k - 1][j], pre[i] - pre[j]);
        if (h < best[k][i]) {
          best[k][i] = h;
          from[k][i] = j;
        }
      }
  if (best[count][n] === Infinity) return null;
  const cols: RoomRow[][] = [];
  let i = n;
  for (let k = count; k > 0; k--) {
    const j = from[k][i];
    cols.unshift(rows.slice(j, i));
    i = j;
  }
  return { cols, tallest: best[count][n] };
}

// the columns for a list `fit` u high at most (3 at most): the fewest that fit, cut between teams where that fits;
// none fits: the most columns, and the list scrolls
export function roomColumns(rows: RoomRow[], fit: number, most = 3): RoomRow[][] {
  if (!rows.length) return [];
  const teamCut = (i: number) => rows[i].kind === "head";
  const rowCut = (i: number) => rows[i - 1].kind !== "head";
  let last: RoomRow[][] = [rows];
  for (let count = 1; count <= Math.min(most, rows.length); count++) {
    const byTeam = cut(rows, count, teamCut);
    if (byTeam && byTeam.tallest <= fit) return byTeam.cols;
    const byRow = cut(rows, count, rowCut);
    if (byRow) {
      last = byRow.cols;
      if (byRow.tallest <= fit) return byRow.cols;
    }
  }
  return last;
}
