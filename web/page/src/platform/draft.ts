// Fort4all: the page's pure logic for an event whose players sign up alone and whose captains draft the
// teams. The platform decides the cut, the captains and the snake; the page only reads them into what it shows:
// the sign-up list in whole teams, a rating in words, the draft board (a column per captain, a row per round), and
// whose pick it is. No DOM, no i18n: tests/draft.test.ts runs it under node.
import type { Cut, Draft, DraftPick, Rating, Signup, TournamentDetail, TournamentSummary } from "./tournamentTypes";

export function isPlayersEvent(e: Pick<TournamentSummary, "entry"> | null | undefined): boolean {
  return e?.entry === "players";
}

// the team that makes pick n (1-based) in a snake over the captains' order: round 1 left to right, round 2 back
export function snakeTeam(order: readonly string[], n: number): string | null {
  const k = order.length;
  if (k === 0 || n < 1) return null;
  const i = (n - 1) % k;
  const round = Math.floor((n - 1) / k);
  return order[round % 2 === 0 ? i : k - 1 - i] ?? null;
}

// the team ids in round-1 order
export function captainOrder(d: Draft): string[] {
  return [...d.captains].sort((a, b) => a.order - b.order).map((c) => c.teamId);
}

// "Gold II 45": the rank, its division, and the points (tronstats calls them RP); Master and Unranked have no division
export interface RatingWords {
  rank: string;
  division: string | null;
  lp: number | null; // null: Unranked (no points to show)
}
export function ratingWords(r: Rating | null | undefined): RatingWords | null {
  if (!r) return null;
  if (r.rank === "Unranked" || r.value <= 0) return { rank: "Unranked", division: null, lp: null };
  return { rank: r.rank, division: r.division, lp: r.lp };
}

// the tronstats rank's tier, for the rank's color on the page (a class name): unknown names fall back to "none"
const TIERS = ["bronze", "silver", "gold", "platinum", "diamond", "master"] as const;
export type Tier = (typeof TIERS)[number] | "unranked" | "none";
export function tierOf(r: Rating | null | undefined): Tier {
  if (!r) return "none";
  const k = r.rank.toLowerCase();
  if (k === "unranked" || r.value <= 0) return "unranked";
  return (TIERS as readonly string[]).includes(k) ? (k as Tier) : "none";
}

// The sign-up list in whole teams: each group of teamSize players who play, then the reserve. The last group
// of the reserve that is not full yet is the next team: it shows how many more sign-ups (or check-ins) make it.
export interface SignupGroup {
  n: number; // 1-based group number (a team's worth of players, not a team: the draft makes the teams)
  playing: boolean;
  rows: Signup[];
  missing: number; // places still open in this group (0 when full)
}
export function signupGroups(signups: readonly Signup[], cut: Cut | null | undefined): SignupGroup[] {
  const size = Math.max(1, cut?.teamSize ?? 6);
  const counts = (s: Signup) => cut?.basis !== "checked_in" || s.checkedIn;
  const counted = signups.filter(counts);
  const playing = counted.filter((s) => s.status === "in");
  const reserve = counted.filter((s) => s.status !== "in");
  const groups: SignupGroup[] = [];
  for (let i = 0; i < playing.length; i += size) groups.push({ n: groups.length + 1, playing: true, rows: playing.slice(i, i + size), missing: Math.max(0, size - playing.slice(i, i + size).length) });
  for (let i = 0; i < reserve.length; i += size) {
    const rows = reserve.slice(i, i + size);
    groups.push({ n: groups.length + 1, playing: false, rows, missing: size - rows.length });
  }
  // no reserve: the next team is all open places (it shows the line "6 more make a team" under the list)
  if (!reserve.length && (cut?.nextTeamAt ?? null) !== null) groups.push({ n: groups.length + 1, playing: false, rows: [], missing: size });
  return groups;
}

// after check-in closes, the sign-ups who did not check in: out (listed apart, in sign-up order)
export function notCounted(signups: readonly Signup[], cut: Cut | null | undefined): Signup[] {
  return cut?.basis === "checked_in" ? signups.filter((s) => !s.checkedIn) : [];
}

// how many more players make one more team (null: no more teams, at the event's cap)
export function moreForNextTeam(cut: Cut | null | undefined): number | null {
  if (!cut || cut.nextTeamAt === null) return null;
  return Math.max(0, cut.nextTeamAt - cut.counted);
}

// ---- the draft --------------------------------------------------------------------------------

export interface BoardColumn {
  teamId: string;
  captain: string; // the captain's sign-up id
  cells: DraftPick[]; // the team's picks by round (round 1 first), made or not
}
// the board: a column per captain in round-1 order, each with its picks by round
export function boardColumns(d: Draft): BoardColumn[] {
  return [...d.captains]
    .sort((a, b) => a.order - b.order)
    .map((c) => ({
      teamId: c.teamId,
      captain: c.signupId,
      cells: d.picks.filter((p) => p.teamId === c.teamId).sort((a, b) => a.round - b.round)
    }));
}

export function rounds(d: Draft): number {
  return d.picks.reduce((m, p) => Math.max(m, p.round), 0);
}

export function picksMade(d: Draft): number {
  return d.picks.filter((p) => p.signupId !== null).length;
}

// the pick on the clock, from the draft's own field, else the first not made (a paused draft: the one it waits on)
export function nextPick(d: Draft): DraftPick | null {
  if (d.state === "done") return null;
  const n = d.onClock?.n ?? null;
  return (n !== null ? d.picks.find((p) => p.n === n) : undefined) ?? d.picks.find((p) => p.signupId === null) ?? null;
}

// the picks after the one on the clock, for the "next up" line (count of them)
export function upcomingPicks(d: Draft, count: number): DraftPick[] {
  const now = nextPick(d);
  if (!now) return [];
  return d.picks.filter((p) => p.n > now.n && p.signupId === null).slice(0, count);
}

// the round a pick's direction: round 1 goes left to right on the board, round 2 back
export function roundGoesBack(round: number): boolean {
  return round % 2 === 0;
}

// it is my pick now: I captain the team on the clock and the draft is live
export function myPickNow(e: Pick<TournamentDetail, "draft" | "me">): boolean {
  const d = e.draft;
  if (!d || d.state !== "live" || !d.onClock || !e.me?.draftCaptain) return false;
  return d.onClock.teamId === e.me.draftTeamId;
}

// my picks still to come before mine: how many picks until my turn (0: mine now; null: no more picks of mine)
export function picksUntilMine(e: Pick<TournamentDetail, "draft" | "me">): number | null {
  const d = e.draft;
  const mine = e.me?.draftTeamId;
  if (!d || !mine || !e.me?.draftCaptain) return null;
  const now = nextPick(d);
  if (!now) return null;
  const next = d.picks.find((p) => p.n >= now.n && p.signupId === null && p.teamId === mine);
  return next ? next.n - now.n : null;
}

// who picked whom, for the line under a name: the pick number, else null (the captain, or not picked)
export function pickOf(d: Draft, signupId: string): DraftPick | null {
  return d.picks.find((p) => p.signupId === signupId) ?? null;
}

// seconds since the captain on the clock started, for "on the clock for 1:12"
export function clockText(sinceSec: number, nowMs: number): string {
  const s = Math.max(0, Math.floor(nowMs / 1000 - sinceSec));
  const m = Math.floor(s / 60);
  const r = s % 60;
  return m + ":" + (r < 10 ? "0" : "") + r;
}

// the time left before the platform picks for the captain on the clock ("0:42"), and the seconds; null with no limit
export function clockLeft(deadline: number | null | undefined, nowMs: number): { text: string; seconds: number } | null {
  if (!deadline) return null;
  const s = Math.max(0, Math.ceil(deadline - nowMs / 1000));
  return { text: Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + (s % 60), seconds: s };
}
