// A double elimination as one drawing: the winners bracket, the losers bracket and the final(s) taken from the
// event's stages, and each bracket's matches as places (a column per round, a row per line of play). The archive has two
// shapes: three stages (1v1 #6), or a losers stage and a "Bracket" stage that holds the final too (Ladles 100 to 102).
// No DOM, no i18n: tests/doubleElim.test.ts runs it under node.
import type { Match, Stage, TournamentDetail } from "./tournamentTypes";
import { sideIn, winnerOf } from "./solo.ts";
import { isBye, isPlayoffStage } from "./tournamentRules.ts";

export interface Double {
  stages: string[]; // the ids of the stages it is made of
  winners: Match[];
  losers: Match[];
  finals: Match[]; // the final, and the second one where the first gave the unbeaten side its first loss
}

const isLosers = (s: Pick<Stage, "name">): boolean => /loser/i.test(s.name);
const named = (m: Match): boolean => !!(m.a || m.b) && !isBye(m);

export function doubleOf(e: Pick<TournamentDetail, "stages">): Double | null {
  const all = e.stages.filter((s) => s.kind === "bracket" && s.matches.length > 0 && !isPlayoffStage(s));
  const low = all.filter(isLosers);
  const main = all.filter((s) => !isLosers(s));
  if (!low.length || !main.length) return null;
  const own = main.length > 1 ? main.filter((s) => /^(grand )?finals?$/i.test(s.name.trim())) : [];
  const finals = own.flatMap((s) => s.matches);
  const rest = main.filter((s) => !own.includes(s)).flatMap((s) => s.matches);
  // in one stage with the winners bracket: the match of a side that has lost there before
  const lostBefore = (m: Match) =>
    [m.a, m.b].some((t) => t && rest.some((x) => x.round < m.round && sideIn(x, t.id) && winnerOf(x) && winnerOf(x)!.id !== t.id));
  const winners: Match[] = [];
  for (const m of rest) (!own.length && (/^(grand )?finals?$/i.test(m.label.trim()) || lostBefore(m)) ? finals : winners).push(m);
  finals.sort((x, y) => x.round - y.round);
  const out = { stages: all.map((s) => s.id), winners: winners.filter(named), losers: low.flatMap((s) => s.matches).filter(named), finals: finals.filter(named) };
  return out.winners.length && out.losers.length && out.finals.length ? out : null;
}

export interface Place {
  m: Match;
  col: number;
  row: number; // the middle of the box, in rows from the top (the first row's middle is 0.5)
}

export interface Lane {
  cols: { round: number; label: string }[];
  places: Place[]; // column by column, from the top
  links: { from: Place; to: Place }[]; // from a match to the next one its winner played in this bracket
  rows: number;
}

// Each match beside the ones it came from: a match with no match before it takes the next free row, every other one
// stands in the middle of its feeders. Read from the results (a losers bracket has no slots), so a gap or a round where
// new players come down is no problem
export function laneOf(matches: readonly Match[]): Lane {
  const rounds = [...new Set(matches.map((m) => m.round))].sort((a, b) => a - b);
  const cols = rounds.map((round) => ({ round, label: matches.find((m) => m.round === round)!.label }));
  const next = new Map<string, Match>();
  for (const m of matches) {
    const w = winnerOf(m);
    if (!w) continue;
    const after = matches.filter((x) => x.round > m.round && sideIn(x, w.id)).sort((x, y) => x.round - y.round)[0];
    if (after) next.set(m.id, after);
  }
  const feeders = (m: Match): Match[] => {
    const at = (f: Match) => (sideIn(m, winnerOf(f)?.id) === "b" ? 1 : 0);
    return matches.filter((f) => next.get(f.id) === m).sort((x, y) => at(x) - at(y));
  };
  const placed = new Map<string, Place>();
  let rows = 0;
  const put = (m: Match): Place => {
    const from = feeders(m).map(put);
    const row = from.length ? (from[0].row + from[from.length - 1].row) / 2 : rows++ + 0.5;
    const p = { m, col: rounds.indexOf(m.round), row };
    placed.set(m.id, p);
    return p;
  };
  // the matches that lead nowhere: the bracket's last one first, then what stands alone
  const ends = matches.filter((m) => !next.has(m.id)).sort((x, y) => y.round - x.round);
  for (const m of ends) put(m);
  const places = [...placed.values()].sort((x, y) => x.col - y.col || x.row - y.row);
  const links = places.flatMap((from) => {
    const to = next.get(from.m.id);
    return to ? [{ from, to: placed.get(to.id)! }] : [];
  });
  return { cols, places, links, rows };
}

// the round a phone opens on: the first with a match still to end, else the last
export function openColumn(lane: Lane): number {
  const open = lane.places.find((p) => p.m.state === "live" || p.m.state === "ready" || p.m.state === "scheduled");
  return open ? open.col : lane.cols.length - 1;
}
