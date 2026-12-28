// Tournaments: the rules the pages read, pure (no imports but types;
// tests/tournamentRules.test.ts).
// - Team marks: the team's tag, 1 to 4 characters the captain picks, symbols allowed
//   ("Rd", "/%", "/%Rd"); no spaces. Its case stays as typed.
// - The tie rule: teams level for the final are ranked by the scores of their matches
//   against each other. With two places open the best of them goes to the final at once; the next
//   two play one match to 100 (the playoff, a match labelled "Playoff") for the last place, and
//   the rest are out. Equal scores at a cut: the organiser decides. The platform works it out and
//   sends it as the stage's tieBreak; the pages only show it.
import type { Match, Me, Stage, TournamentDetail } from "./tournamentTypes";

// ---- team rights -------------------------------------------------------------------------------

// I have the team's rights: the captain, or a manager (the same rights, not the captain shown)
export function managesTeam(me: Pick<Me, "role"> | null | undefined): boolean {
  return me?.role === "captain" || me?.role === "manager";
}

// ---- team marks --------------------------------------------------------------------------------

export const MARK_MAX = 4;

// the mark's characters (a symbol outside the Basic Multilingual Plane is one, not two)
export function markChars(tag: string): string[] {
  return Array.from(tag);
}

// a mark as the platform takes it: 1 to 4 printable characters, no spaces (the ends trimmed first)
export function markOk(tag: string): boolean {
  const chars = markChars(tag.trim());
  return chars.length >= 1 && chars.length <= MARK_MAX && chars.every((c) => !/[\s\p{C}]/u.test(c));
}

// the chip's size class by the mark's length: one character larger, four smaller
export function markFit(tag: string): "is-one" | "is-long" | "" {
  const n = markChars(tag).length;
  return n <= 1 ? "is-one" : n >= MARK_MAX ? "is-long" : "";
}

// ---- the playoff and the final -----------------------------------------------------------------

// the playoff for the last final place (the older platform called its match "Tie-break")
export function isPlayoff(m: Pick<Match, "label">): boolean {
  return m.label === "Playoff" || m.label === "Tie-break";
}

// a stage that holds only the playoff (the platform can give it a stage of its own)
export function isPlayoffStage(s: Stage): boolean {
  if (s.name.toLowerCase() === "playoff") return true;
  return s.kind === "bracket" && s.matches.length > 0 && s.matches.every(isPlayoff);
}

// the stage with the final: the last bracket stage that is not the playoff's own (as the platform's
// FinalOf; an archive's double elimination has its losers bracket first)
export function finalStageOf(e: Pick<TournamentDetail, "stages">): Stage | null {
  const all = e.stages.filter((s) => s.kind === "bracket" && !isPlayoffStage(s));
  // the losers bracket never holds the final, in whichever order the stages come
  const main = all.filter((s) => !/loser/i.test(s.name));
  const brackets = main.length ? main : all;
  return brackets[brackets.length - 1] ?? null;
}

// the final itself: the last match of the stage's last round (an archive knockout's stage holds
// every round)
export function finalMatchOf(e: Pick<TournamentDetail, "stages">): Match | null {
  const list = finalStageOf(e)?.matches.filter((m) => !isPlayoff(m)) ?? [];
  let last: Match | null = null;
  for (const m of list) if (!last || m.round >= last.round) last = m;
  return last;
}

// the event's playoff, in whichever stage it is: the one a tieBreak names, else a match labelled so
export function playoffOf(e: Pick<TournamentDetail, "stages">): Match | null {
  const all = e.stages.flatMap((s) => s.matches);
  for (const s of e.stages) {
    const id = s.tieBreak?.playoffMatchId;
    const m = id ? all.find((x) => x.id === id) : null;
    if (m) return m;
  }
  return all.find(isPlayoff) ?? null;
}

// ---- the tie in the standings ------------------------------------------------------------------

// a tied team's note in the standings: went to the final on head-to-head, plays the playoff, out on
// head-to-head, or still tied (the organiser decides)
export type TieNote = "advanced" | "playoff" | "out" | "tied";

export function tieNotes(stage: Stage, matches: Match[] = stage.matches): Map<string, TieNote> {
  const notes = new Map<string, TieNote>();
  const tb = stage.tieBreak;
  if (!tb) return notes;
  const playoff = tb.playoffMatchId ? matches.find((m) => m.id === tb.playoffMatchId) ?? null : null;
  const inPlayoff = new Set([playoff?.a?.id, playoff?.b?.id].filter((x): x is string => !!x));
  for (const id of tb.teamIds) {
    if (id === tb.autoAdvancedId) notes.set(id, "advanced");
    else if (tb.eliminatedIds.includes(id)) notes.set(id, "out");
    else if (inPlayoff.has(id)) notes.set(id, "playoff");
    else if (inPlayoff.size === 2) notes.set(id, "out"); // the playoff's sides are known: the rest were cut
    else notes.set(id, tb.needsOrganiser ? "tied" : "playoff");
  }
  return notes;
}

// the teams in the playoff as the tie says (the match's sides once it has them), in standings order
export function playoffTeams(stage: Stage, matches: Match[] = stage.matches): string[] {
  const notes = tieNotes(stage, matches);
  return (stage.tieBreak?.teamIds ?? []).filter((id) => notes.get(id) === "playoff");
}

/** A match of a set number of games (an even bestOf: Fort4all's two games), not a best of: "2 games to 100". */
export function isGamesMatch(m: Pick<Match, "bestOf">): boolean {
  return m.bestOf > 1 && m.bestOf % 2 === 0;
}

/** A bye: a walkover with one team only. Nothing was played and nothing will be. */
export function isBye(m: Match): boolean {
  return m.state === "walkover" && (!m.a || !m.b);
}

/** A match that closed with no game: a bye, a walkover, a forfeit, a cancelled match. It has no format to show. */
export function closedUnplayed(m: Match): boolean {
  return (m.state === "walkover" || m.state === "forfeit" || m.state === "cancelled") && m.games.length === 0 && m.seriesA + m.seriesB === 0;
}

// ---- a place in the final ---------------------------------------------------------------------

// a round robin row's mark: "in" once the team has its place for sure (the
// stage is done, or not enough teams can still reach its wins), "now" while it only stands in a
// qualifying place, null otherwise. Level wins count as a threat (the tie rule may go either way).
// With two-game matches (an even bestOf, or standings with `drawn`) `won` counts games, so an open
// match is worth the games it has still to play, not one win
export type PlaceMark = "in" | "now" | null;

const OPEN_STATES = new Set(["scheduled", "ready", "live"]);

// the wins a team can still add from an open match
function winsLeft(m: Match, gamesCount: boolean): number {
  if (!gamesCount && m.bestOf % 2 !== 0) return 1;
  const done = m.games.filter((g) => g.state === "done").length;
  return Math.max(0, Math.max(1, m.bestOf) - done);
}

export function placeMarks(stage: Stage): Map<string, PlaceMark> {
  const rows = stage.standings ?? [];
  const marks = new Map<string, PlaceMark>();
  if (!rows.some((r) => r.played > 0)) return marks;
  const places = rows.filter((r) => r.qualifies).length;
  const gamesCount = rows.some((r) => r.drawn != null);
  const left = new Map<string, number>();
  for (const m of stage.matches)
    if (OPEN_STATES.has(m.state))
      for (const id of [m.a?.id, m.b?.id]) if (id) left.set(id, (left.get(id) ?? 0) + winsLeft(m, gamesCount));
  const done = stage.state === "done" || left.size === 0;
  for (const r of rows) {
    if (!r.qualifies) continue;
    const threats = rows.filter((o) => o.teamId !== r.teamId && o.won + (left.get(o.teamId) ?? 0) >= r.won).length;
    marks.set(r.teamId, done || threats < places ? "in" : "now");
  }
  return marks;
}
