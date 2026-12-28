// The winners message, pure (tests/winners.test.ts; types and tournamentRules): for 72 hours after an
// event's final, the home screen shows its champion once per visitor (localStorage rc.winnersSeen),
// with the roster, the final's series and game scores, WATCH THE FINAL and BRACKET. It stands in the
// "Your match" corner and gives way to it, and to a duel (homeCorner).
// The end of an event: the platform's finishedAt (the organiser set it finished) when it sends one;
// until then the final's start time, else the event's (no game carries a time of its own).
import type { Match, TeamRef, TournamentDetail, TournamentList, TournamentSummary } from "./tournamentTypes";
import { finalStageOf, isPlayoff } from "./tournamentRules.ts";
import { isSolo, playerFaces } from "./solo.ts";

export const WINNERS_WINDOW = 72 * 3600; // seconds after the final
// a list entry has no final: an event without finishedAt is a candidate this long after its start
// (its final starts a few hours in), and the event's own read decides
const EVENT_LENGTH = 12 * 3600;

export interface Winners {
  slug: string;
  event: string; // "Ladle 183"
  champion: TeamRef;
  roster: { name: string; sub: boolean }[]; // none for a player who plays alone
  faces: ReadonlyMap<string, string> | null; // a 1v1 event: the players' pictures (solo.ts playerFaces); null: teams
  opponent: TeamRef | null; // the final's other side
  series: [number, number] | null; // the champion's first: [2, 1]
  games: [number, number][]; // each game, the champion's score first
  finalTab: string; // the event page's tab with the final (its stage id)
  bracketTab: string; // BRACKET: the event page's first stage (Ladle's round robin), the final's cell beside it
  recordId: string | null; // the final's first recorded game; no viewer on the page yet
  until: number; // when the message stops (Unix seconds)
}

// the final: the final stage's last match that is done with a winner (never the playoff before it)
export function finalOf(e: TournamentDetail): Match | null {
  const stage = finalStageOf(e);
  const done = stage?.matches.filter((m) => m.state === "done" && m.winner && !isPlayoff(m)) ?? [];
  return done.length ? done[done.length - 1] : null;
}

// when the event ended, as near as the contract tells it
export function endOf(e: TournamentSummary | TournamentDetail): number {
  if (e.finishedAt) return e.finishedAt;
  const fin = "stages" in e ? finalOf(e) : null;
  return fin?.startsAt ?? e.startsAt;
}

// the event whose winners the home may show now: the newest finished one with a champion, inside
// the window, not seen on this browser before
export function winnersCandidate(list: TournamentList | null | undefined, now: number, seen: readonly string[]): string | null {
  for (const p of list?.past ?? []) {
    if (p.state !== "finished" || !p.champion) continue;
    const end = p.finishedAt ?? p.startsAt;
    const slack = p.finishedAt ? 0 : EVENT_LENGTH;
    if (now < end + WINNERS_WINDOW + slack && !seen.includes(p.slug)) return p.slug;
    return null; // only the newest: an older event's moment has passed with it
  }
  return null;
}

// the message for a finished event, or null outside its window
export function winnersOf(e: TournamentDetail, now: number): Winners | null {
  if (e.state !== "finished" || !e.champion) return null;
  const until = endOf(e) + WINNERS_WINDOW;
  if (now >= until) return null;
  const c = e.champion;
  const team = e.teams.find((x) => x.id === c.id) ?? null;
  const fin = finalOf(e);
  const first = fin ? (fin.a?.id === c.id ? "a" : fin.b?.id === c.id ? "b" : fin.winner) : null;
  const mine = (a: number, b: number): [number, number] => (first === "a" ? [a, b] : [b, a]);
  return {
    slug: e.slug,
    event: e.name,
    champion: c,
    faces: isSolo(e) ? playerFaces(e.signups, e.teams) : null,
    roster: team && !isSolo(e) ? [...team.roster].sort((x, y) => Number(x.role === "sub") - Number(y.role === "sub")).map((r) => ({ name: r.name, sub: r.role === "sub" })) : [],
    opponent: fin ? (first === "a" ? fin.b : fin.a) : null,
    series: fin ? mine(fin.seriesA, fin.seriesB) : null,
    games: fin ? fin.games.filter((g) => g.state === "done").map((g) => mine(g.scoreA, g.scoreB)) : [],
    finalTab: fin?.stageId ?? finalStageOf(e)?.id ?? "overview",
    bracketTab: e.stages[0]?.id ?? "overview",
    recordId: fin?.games.find((g) => g.recordId)?.recordId ?? null,
    until
  };
}

// the home screen's corner: "Your match" first, then a duel, then the winners; one at a time
export type Corner = "match" | "duel" | "winners" | null;

export function homeCorner(match: boolean, duel: boolean, winners: boolean): Corner {
  if (match) return "match";
  if (duel) return "duel";
  return winners ? "winners" : null;
}

// ---- once per visitor ---------------------------------------------------------------------------

export const SEEN_KEY = "rc.winnersSeen";
const SEEN_MAX = 20;

export function parseSeen(raw: string | null): string[] {
  try {
    const v: unknown = JSON.parse(raw ?? "[]");
    return Array.isArray(v) ? v.filter((x): x is string => typeof x === "string").slice(-SEEN_MAX) : [];
  } catch {
    return [];
  }
}

export function markSeen(seen: readonly string[], slug: string): string[] {
  return seen.includes(slug) ? [...seen] : [...seen, slug].slice(-SEEN_MAX);
}
