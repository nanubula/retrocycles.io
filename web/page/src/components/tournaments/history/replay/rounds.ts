// The replay's rounds in groups for the bar (RoundBar.tsx): the matches of a series, or of one visit to a server.

import type { ReelItem } from "../../../../platform/history";
import type { RoundFacts } from "./model";

export interface ReelGroup {
  key: string;
  role: ReelItem["role"];
  label: string; // "Match 2", "Warm-up"
  items: { index: number; item: ReelItem }[];
}

// a recorded visit to a server is one row of rounds: where its matches begin, from the points in the rounds read so
// far. A server sets the points back as the next match's first round begins, so most of that round's recordings still
// start with the old points and end with few; others start with none, after a round that ended with some. Nothing where
// that would be most rounds: a server that counts no points from round to round, or an older recording without them.
export function matchStarts(count: number, facts: ReadonlyMap<number, Pick<RoundFacts, "points">>): number[] {
  const out: number[] = [];
  let before = 0;
  for (let i = 0; i < count; i++) {
    const p = facts.get(i)?.points;
    if (!p) continue;
    if ((p.start === 0 && before > 0) || (i > 0 && p.start >= 20 && p.end * 2 < p.start)) out.push(i);
    before = p.end;
  }
  return (out.length + 1) * 2 > count ? [] : out;
}

// one group cut at the matches' starts; label: the words of match n
export function cutGroup(g: ReelGroup, starts: number[], label: (n: number) => string): ReelGroup[] {
  if (!starts.length) return [g];
  const at = [0, ...starts];
  return at.map((from, k) => ({ ...g, key: g.key + "-m" + (k + 1), label: label(k + 1), items: g.items.slice(from, at[k + 1] ?? g.items.length) }));
}
