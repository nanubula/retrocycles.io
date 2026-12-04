// Recent games: the rules of the one list, with no storage, no fetch and no React, so
// the tests run them alone (tests/recentGames.test.ts). The list holds the player's sessions that our
// rooms (and moderated community servers) recorded, read from the platform (platform/playerReplays.ts),
// and the sessions this device recorded (localGamesModel.ts), newest first. A game in both shows once:
// the room's copy, which can be shared.
import { cutMatches, type LocalSession, type SessionMatch } from "./localGamesModel";
import type { PickupMatch } from "./pickupModel";

// ---- the platform's answers (README "Player replays") -----------------------------------------

// a session: the rounds one player played in a row on one server; its id is its first round's
export interface ServerSession {
  id: number;
  serverId: string;
  server: string; // the server's name on the platform
  source: "official" | "community" | "saved" | string; // saved: from players' own recordings
  mode: string | null; // the room's platform mode (qp-ffa, qp-fort, private-sumo, ...)
  map: string | null;
  startedAt: number; // unix seconds
  endedAt: number;
  rounds: number;
  score: number | null;
  roundsWon?: number | null; // the rounds the player's team won; null: no round says who won
  kept?: boolean; // the player keeps its rounds past 7 days
  confidence?: number | null; // saved: the fewest players whose recordings agree on one of its rounds
}

export interface ServerPlayer {
  name: string;
  team: string | null;
  score: number | null;
  you: boolean;
  won?: boolean | null; // their team won the round; null: the room did not say
}

export interface ServerRound {
  id: number;
  serial: number;
  match: number | null;
  round: number | null;
  mode: string | null;
  map: string | null;
  startedAt: number;
  endedAt: number;
  score: number | null;
  winner?: string | null; // the team the room gave the round to; null: no team won, or the room did not say
  won?: boolean | null; // the player's team won it; null: the room did not say
  kept?: boolean; // kept past 7 days
  players: ServerPlayer[]; // by score, highest first
}

export interface ServerSessionDetail {
  session: ServerSession;
  rounds: ServerRound[];
}

// one of the player's live share links
export interface ReplayShare {
  token: string;
  url: string;
  kind: "session" | "round" | string;
  sessionId: number | null;
  roundId: number | null;
  serverId: string;
  server: string;
  source: string;
  mode: string | null;
  startedAt: number;
  endedAt: number;
  rounds: number;
  createdAt: number;
  expiresAt: number;
}

// ---- the list ---------------------------------------------------------------------------------

// a pickup match the player played (by the ids their account holds; the match is public, as in Pickup matches): the
// team they played in first, and whether it won the match
export interface MinePickup {
  m: PickupMatch;
  team: string | null;
  won: boolean;
}

export type RecentEntry =
  | { kind: "server"; key: string; s: ServerSession; local: LocalSession | null } // local: this device's copy of the same game, not listed
  | { kind: "local"; key: string; s: LocalSession }
  | { kind: "pickup"; key: string; p: MinePickup };

export const serverKey = (id: number) => "server-" + id;
export const localKey = (id: string) => "local-" + id;
export const pickupKey = (id: string) => "pickup-" + id;

// the room's mode in the page's words (recent.mode.*): the platform's mode ids, never shown as they are
export function serverModeOf(mode: string | null): string | null {
  const m = (mode ?? "").toLowerCase().replace(/^qp-/, "");
  if (!m) return null;
  if (m.startsWith("private") || m === "1v1" || m === "duel") return "1v1";
  if (m.includes("fort")) return "fortress";
  if (m.includes("ctf")) return "ctf";
  if (m.includes("sumo")) return "sumo";
  if (m === "ffa" || m === "test" || m.includes("deathmatch")) return "deathmatch";
  return null;
}

const CODES = /0x(?:RESETT|[0-9a-fA-F]{6})/g;

// a server's name to compare: no colour codes, no case, single spaces
export function nameKey(name: string): string {
  return name.replace(CODES, "").replace(/\s+/g, " ").trim().toLowerCase();
}

const SLACK_MS = 60 * 1000; // the two clocks (the room's, the device's) and the round edges

// Is this device's session the same game as the room's? The player plays one game at a time, so two
// sessions that overlap in time are one game when the server's names agree, or when they overlap for
// at least half of the shorter one (the page and the platform may name a room differently).
export function sameGame(server: ServerSession, local: LocalSession): boolean {
  const a0 = server.startedAt * 1000 - SLACK_MS;
  const a1 = server.endedAt * 1000 + SLACK_MS;
  const b0 = local.startedAt;
  const b1 = Math.max(local.endedAt, local.startedAt);
  const overlap = Math.min(a1, b1) - Math.max(a0, b0);
  if (overlap <= 0) return false;
  const names = [local.server].filter(Boolean).map(nameKey);
  if (names.includes(nameKey(server.server))) return true;
  const shorter = Math.min(server.endedAt * 1000 - server.startedAt * 1000, b1 - b0);
  return overlap >= Math.max(SLACK_MS, shorter / 2);
}

// The device's own round under a round of the room's copy (its view file, when the platform gives none): a round of
// a device session of the same game with the round file's own serial and start (replayInfo). A saved copy is this device's
// own file, so it matches; a room's recording counts its rounds apart
export function deviceRoundOf(server: ServerSession, local: LocalSession[], round: { serial: number; unixTime: number }): { session: string; serial: number } | null {
  for (const l of local) {
    if (!sameGame(server, l)) continue;
    const r = l.rounds.find((x) => x.serial === round.serial && x.hasView && Math.abs(x.unixTime - round.unixTime) <= 1);
    if (r) return { session: l.id, serial: r.serial };
  }
  return null;
}

// The one list, newest first: each server session, each device session that no server session holds, each
// pickup match. A device session goes to the server session it overlaps most.
export function mergeSessions(server: ServerSession[], local: LocalSession[], pickup: MinePickup[] = []): RecentEntry[] {
  const held = new Map<string, LocalSession>(); // server key -> the device's copy shown under it
  const hidden = new Set<string>();
  for (const l of local) {
    let best: ServerSession | null = null;
    let most = 0;
    for (const s of server) {
      if (!sameGame(s, l)) continue;
      const overlap = Math.min(s.endedAt * 1000, l.endedAt) - Math.max(s.startedAt * 1000, l.startedAt);
      if (!best || overlap > most) {
        best = s;
        most = overlap;
      }
    }
    if (best) {
      hidden.add(l.id);
      if (!held.has(serverKey(best.id))) held.set(serverKey(best.id), l);
    }
  }
  const out: { at: number; e: RecentEntry }[] = [];
  for (const s of server) out.push({ at: s.startedAt * 1000, e: { kind: "server", key: serverKey(s.id), s, local: held.get(serverKey(s.id)) ?? null } });
  for (const l of local) if (!hidden.has(l.id)) out.push({ at: l.startedAt, e: { kind: "local", key: localKey(l.id), s: l } });
  for (const p of pickup) out.push({ at: p.m.startedAt * 1000, e: { kind: "pickup", key: pickupKey(p.m.id), p } });
  return out.sort((a, b) => b.at - a.at).map((x) => x.e);
}

// ---- sessions of pickup matches, and the matches of a room's session ------------------------------

// pickup matches played in a row in one room: one row, its matches under it. Their log says nothing of leaving, so the
// session ends at a game elsewhere or at a longer pause (the teams are picked between two matches)
export interface PickupVisit {
  kind: "visit";
  key: string; // of its first match: it stays when the next match comes
  items: Extract<RecentEntry, { kind: "pickup" }>[]; // in the order played
}

export type RecentRow = RecentEntry | PickupVisit;

export const PICKUP_GAP_S = 30 * 60;

// the list's rows: the entries (newest first) with each run of pickup matches in one room as one row
export function recentRows(entries: RecentEntry[]): RecentRow[] {
  const out: RecentRow[] = [];
  let run: PickupVisit["items"] = []; // newest first
  const flush = () => {
    if (run.length > 1) out.push({ kind: "visit", key: "visit-" + run[run.length - 1].p.m.id, items: [...run].reverse() });
    else out.push(...run);
    run = [];
  };
  for (const e of entries) {
    const before = run[run.length - 1];
    if (e.kind === "pickup") {
      if (before && !(before.p.m.room === e.p.m.room && before.p.m.mode === e.p.m.mode && before.p.m.startedAt - e.p.m.endedAt <= PICKUP_GAP_S)) flush();
      run.push(e);
    } else {
      flush();
      out.push(e);
    }
  }
  flush();
  return out;
}

// the matches of a room's session: the room numbers them; in Quick Play a round is a whole match
export function serverMatches(rounds: ServerRound[], mode: string | null): SessionMatch[] {
  const each = serverModeOf(mode) === "deathmatch";
  return cutMatches(rounds, (r, b) => each || r.match !== b.match || (r.round !== null && b.round !== null && r.round <= b.round)).map(([first, count], i) => {
    const rs = rounds.slice(first, first + count);
    const last = rs[rs.length - 1];
    const scored = [...rs].reverse().find((r) => r.score !== null);
    const told = rs.some((r) => typeof r.won === "boolean");
    return {
      n: i + 1,
      first,
      rounds: count,
      at: rs[0].startedAt * 1000,
      seconds: Math.max(0, last.endedAt - rs[0].startedAt),
      score: scored ? scored.score : null,
      won: told ? rs.filter((r) => r.won).length : null,
      watched: false,
      cut: false,
      players: Math.max(...rs.map((r) => r.players.length))
    };
  });
}

// how many device sessions the list shows as the room's copy
export function heldCount(entries: RecentEntry[]): number {
  return entries.filter((e) => e.kind === "server" && e.local).length;
}

// what a round's row says: the player's team won, another team won, or (rooms from before the winner,
// and rounds that nobody won) the player's place by score; null: nothing to say
export type RoundResult = { kind: "you" } | { kind: "team"; team: string } | { kind: "place"; place: number; of: number };

export function roundResult(round: ServerRound): RoundResult | null {
  if (round.won) return { kind: "you" };
  if (round.winner) return { kind: "team", team: round.winner };
  const place = placeOf(round);
  return place ? { kind: "place", ...place } : null;
}

// the player's place in a round by score (1 = the highest; a tie shares the place); null: no score
export function placeOf(round: ServerRound): { place: number; of: number } | null {
  const me = round.players.find((p) => p.you);
  if (!me || me.score === null || round.players.length < 2) return null;
  const above = round.players.filter((p) => p.score !== null && p.score > (me.score as number)).length;
  return { place: above + 1, of: round.players.length };
}

// a session's whole length in seconds
export function serverSeconds(s: ServerSession): number {
  return Math.max(0, s.endedAt - s.startedAt);
}

// the newest first; the links left after a delete
export function withoutShare(list: ReplayShare[], token: string): ReplayShare[] {
  return list.filter((s) => s.token !== token);
}
