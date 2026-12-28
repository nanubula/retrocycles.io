// 1v1 tournaments: the page's pure logic for an event whose teams are one player: the player list's cut and
// the sub numbers, the single elimination bracket as a tree (from the matches' slots, or from the results where an
// archive event has none), its forecast before the draw, the parts a big bracket is shown in, and what the "Your match"
// panel says about a player's next match. No DOM, no i18n: tests/solo.test.ts runs it under node.
import type { Bracket, Match, Signup, Stage, Team, TeamRef, TournamentDetail, TournamentSummary } from "./tournamentTypes";

// one player a side: the pages say player and not team
export function isSolo(e: Pick<TournamentSummary, "teamSize" | "series"> | null | undefined): boolean {
  return !!e && (e.teamSize?.target === 1 || e.series === "1v1");
}

// a 1v1 event players sign up for (not the archive's)
export function isSoloEvent(e: Pick<TournamentSummary, "teamSize" | "series" | "entry"> | null | undefined): boolean {
  return isSolo(e) && e?.entry === "players";
}

// ---- the player list ---------------------------------------------------------------------------

export interface PlayerGroups {
  playing: Signup[];
  subs: Signup[]; // sub 1 first
  out: Signup[]; // check-in closed and not checked in
}

export function playerGroups(e: Pick<TournamentDetail, "signups" | "cut">): PlayerGroups {
  const list = [...(e.signups ?? [])].sort((a, b) => a.position - b.position);
  const counts = (s: Signup) => e.cut?.basis !== "checked_in" || s.checkedIn;
  const subs = list.filter((s) => counts(s) && s.status !== "in");
  subs.sort((a, b) => (a.subNumber ?? Infinity) - (b.subNumber ?? Infinity) || a.position - b.position);
  return { playing: list.filter((s) => counts(s) && s.status === "in"), subs, out: list.filter((s) => !counts(s)) };
}

// a sub's number: the platform's, else the place among the subs in sign-up order; null: not a sub
export function subNumberOf(s: Signup, subs: readonly Signup[]): number | null {
  if (s.subNumber != null) return s.subNumber;
  const i = subs.findIndex((x) => x.id === s.id);
  return i < 0 ? null : i + 1;
}

export interface NextPlace {
  position: number;
  sub: number | null; // the sub number a sign-up now gets; null: it gets a place
  left: number; // places still open
}

// what the next sign-up gets
export function nextPlace(e: Pick<TournamentDetail, "signups" | "signupCount" | "cut" | "maxTeams">): NextPlace {
  const count = e.signups?.length ?? e.signupCount ?? 0;
  const g = e.signups ? playerGroups(e) : null;
  // the players who count for a place now (after check-in closes: the checked-in ones)
  const counted = g ? g.playing.length + g.subs.length : count;
  const max = e.maxTeams > 0 ? e.maxTeams : Infinity;
  return { position: count + 1, sub: counted >= max ? counted - max + 1 : null, left: max === Infinity ? 0 : Math.max(0, max - counted) };
}

// by rank: the seed where there is one, then the rating, then sign-up order
export function byRank(list: readonly Signup[]): Signup[] {
  return [...list].sort((a, b) => (a.seed ?? Infinity) - (b.seed ?? Infinity) || (b.rating?.value ?? -1) - (a.rating?.value ?? -1) || a.position - b.position);
}

// ---- the bracket -------------------------------------------------------------------------------

export interface TreeNode {
  round: number; // 0-based: 0 is the first round
  slot: number; // 0-based place in the round
  match: Match | null;
  bye: TeamRef | null; // a first round place with no match: the player who goes on (null: not known yet)
  isBye: boolean;
  byeSeed: number | null;
}

export interface Tree {
  size: number; // 4, 8, 16, 32, 64
  rounds: TreeNode[][]; // rounds[0] has size / 2 places, the last one 1
  forecast: boolean;
}

const ENDED = new Set(["done", "forfeit", "walkover"]);

export function winnerOf(m: Match | null | undefined): TeamRef | null {
  if (!m || !ENDED.has(m.state) || !m.winner) return null;
  return m.winner === "a" ? m.a : m.b;
}

export const sideIn = (m: Match | null | undefined, id: string | null | undefined): "a" | "b" | null => (!m || !id ? null : m.a?.id === id ? "a" : m.b?.id === id ? "b" : null);

// how many players start round r (0-based) of a bracket: 64, 32, 16, 8, 4, 2
export const placesIn = (size: number, round: number): number => size >> round;

// the order of the seeds down the first round of a full bracket: seed 1 and seed 2 can only meet in the final
export function seedOrder(size: number): number[] {
  let order = [1];
  while (order.length < size) {
    const sum = order.length * 2 + 1;
    order = order.flatMap((s) => [s, sum - s]);
  }
  return order;
}

// A stage's matches as a tree. The rounds are counted from the final back, so a stage that names its rounds otherwise
// still reads. Places come from the matches' slots; an archive event without them gets its places from the results
// (a match's sides are the winners of the two before it). null: the matches are not one single elimination (a losers
// bracket, a final played twice)
export function treeOf(stage: Pick<Stage, "matches">, size?: number | null): Tree | null {
  const byRound = new Map<number, Match[]>();
  for (const m of stage.matches) byRound.set(m.round, [...(byRound.get(m.round) ?? []), m]);
  const keys = [...byRound.keys()].sort((a, b) => a - b);
  if (!keys.length) return null;
  const n = Math.max(keys.length, size ? Math.round(Math.log2(size)) : 0);
  const rounds: TreeNode[][] = Array.from({ length: n }, (_, r) => Array.from({ length: 1 << (n - 1 - r) }, (_, slot) => ({ round: r, slot, match: null, bye: null, isBye: false, byeSeed: null })));
  const first = n - keys.length;
  const lists = keys.map((k) => byRound.get(k)!);
  const slotted = stage.matches.every((m) => Number.isInteger(m.slot));
  for (let i = lists.length - 1; i >= 0; i--) {
    const row = rounds[first + i];
    if (lists[i].length > row.length) return null;
    const left = [...lists[i]];
    const put = (m: Match, slot: number) => {
      if (slot < 0 || slot >= row.length || row[slot].match) return false;
      row[slot].match = m;
      left.splice(left.indexOf(m), 1);
      return true;
    };
    if (slotted) {
      for (const m of [...left]) if (!put(m, m.slot!)) return null;
      continue;
    }
    for (const after of rounds[first + i + 1] ?? [])
      for (const s of ["a", "b"] as const) {
        const id = after.match?.[s]?.id;
        const from = id ? left.find((m) => winnerOf(m)?.id === id) : undefined;
        if (from && !put(from, after.slot * 2 + (s === "b" ? 1 : 0))) return null;
      }
    // a match that leads nowhere (not played, no result): the first place still free
    for (const m of [...left]) {
      const free = row.findIndex((x) => !x.match && !knownFeeder(rounds, first + i, x.slot));
      if (free < 0 || !put(m, free)) return null;
    }
  }
  // read from the results, every place after the first round has its match: a gap there means another kind of bracket
  if (!slotted && rounds.slice(1).some((row) => row.some((x) => !x.match))) return null;
  // the first round's places with no match: the player is a side of the next match already
  for (const x of rounds[0]) {
    if (x.match) continue;
    const next = rounds[1]?.[x.slot >> 1]?.match ?? null;
    x.isBye = true;
    x.bye = (x.slot % 2 ? next?.b : next?.a) ?? null;
    x.byeSeed = (x.slot % 2 ? next?.seedB : next?.seedA) ?? null;
  }
  return { size: 1 << n, rounds, forecast: false };
}

// is the side this place feeds known already (then a match that feeds nothing does not belong here: it is a bye)?
function knownFeeder(rounds: TreeNode[][], round: number, slot: number): boolean {
  const next = rounds[round + 1]?.[slot >> 1]?.match;
  return !!(slot % 2 ? next?.b : next?.a);
}

// The bracket as it would be now: the seeds on their places, the byes that go to seeds; every other place is by lot
export function forecastTree(b: Pick<Bracket, "size" | "seeds" | "byes">, signups: readonly Signup[]): Tree {
  const n = Math.max(1, Math.round(Math.log2(b.size)));
  const size = 1 << n;
  const seeded = new Map<number, Signup>();
  for (const s of signups) if (s.seed != null && s.seed <= b.seeds) seeded.set(s.seed, s);
  const ref = (s: Signup | undefined): TeamRef | null => (s ? { id: s.id, name: s.name, tag: "", colour: "#2b333f" } : null);
  const order = seedOrder(size);
  const rounds: TreeNode[][] = Array.from({ length: n }, (_, r) =>
    Array.from({ length: 1 << (n - 1 - r) }, (_, slot) => {
      const node: TreeNode = { round: r, slot, match: null, bye: null, isBye: false, byeSeed: null };
      const seedAt = (line: number) => (r === 0 && order[line] <= b.seeds ? order[line] : null);
      const seedA = seedAt(slot * 2);
      const seedB = seedAt(slot * 2 + 1);
      const seed = seedA ?? seedB;
      if (seed !== null && seed <= b.byes) return { ...node, isBye: true, bye: ref(seeded.get(seed)), byeSeed: seed };
      const match: Match = {
        id: "forecast-" + r + "-" + slot,
        stageId: "forecast",
        round: r + 1,
        label: "",
        bestOf: 3,
        scoreLimit: 0,
        startsAt: null,
        state: "scheduled",
        a: seedA !== null ? ref(seeded.get(seedA)) : null,
        b: seedB !== null ? ref(seeded.get(seedB)) : null,
        placeholderA: null,
        placeholderB: null,
        seriesA: 0,
        seriesB: 0,
        winner: null,
        games: [],
        slot,
        seedA,
        seedB
      };
      return { ...node, match };
    })
  );
  return { size, rounds, forecast: true };
}

// the bracket's stage of a 1v1 event (null before the draw)
export function bracketStage(e: Pick<TournamentDetail, "stages">): Stage | null {
  const all = e.stages.filter((s) => s.kind === "bracket" && s.matches.length > 0);
  return all.find((s) => !/loser/i.test(s.name)) ?? all[0] ?? null;
}

// the event's bracket: drawn, else its forecast; null: neither (no sign-ups yet, a double elimination)
export function bracketTree(e: Pick<TournamentDetail, "stages" | "bracket" | "signups">): Tree | null {
  const s = bracketStage(e);
  if (s) return treeOf(s, e.bracket?.drawn ? e.bracket.size : null);
  return e.bracket && !e.bracket.drawn && e.bracket.size >= 4 ? forecastTree(e.bracket, e.signups ?? []) : null;
}

// ---- the parts of a big bracket ----------------------------------------------------------------

// A bracket of 32 or 64 does not fit a screen: it is shown in parts of 8 first round places (2 halves of 32, 4 quarters
// of 64), each played down to one match, and the final stages from the quarterfinals on. 16 and less: one part
export interface Section {
  key: string; // "all", "p0".."p3", "finals"
  kind: "all" | "half" | "quarter" | "finals";
  n: number; // 1-based (the half's or the quarter's number)
  columns: TreeNode[][];
}

const PART = 8;

export function sectionsOf(tree: Tree): Section[] {
  const first = tree.rounds[0].length;
  if (first <= PART) return [{ key: "all", kind: "all", n: 1, columns: tree.rounds }];
  const parts = first / PART;
  const depth = Math.log2(PART) + 1;
  const out: Section[] = Array.from({ length: parts }, (_, i) => ({
    key: "p" + i,
    kind: parts === 2 ? "half" : "quarter",
    n: i + 1,
    columns: tree.rounds.slice(0, depth).map((row, r) => row.slice((i * PART) >> r, ((i + 1) * PART) >> r))
  }));
  out.push({ key: "finals", kind: "finals", n: parts + 1, columns: tree.rounds.slice(-3) });
  return out;
}

// the seeds that start in a part, best first
export function seedsIn(columns: TreeNode[][]): number[] {
  const out: number[] = [];
  for (const x of columns[0]) for (const s of [x.byeSeed, x.match?.seedA, x.match?.seedB]) if (s != null) out.push(s);
  return [...new Set(out)].sort((a, b) => a - b);
}

export const liveIn = (columns: TreeNode[][]): number => columns.flat().filter((x) => x.match?.state === "live").length;

// the place a player is at now: their open match, else the last one they played (or their bye)
export function placeOfPlayer(tree: Tree, id: string | null | undefined): TreeNode | null {
  if (!id) return null;
  for (let r = tree.rounds.length - 1; r >= 0; r--) for (const x of tree.rounds[r]) if (sideIn(x.match, id) || x.bye?.id === id) return x;
  return null;
}

// the part that opens: the one with my match, else the final stages once a quarterfinal is on or played, else the first
// part with a live match
export function openSection(tree: Tree, sections: Section[], mine: string | null | undefined): string {
  if (sections.length === 1) return sections[0].key;
  const finals = sections[sections.length - 1];
  const at = placeOfPlayer(tree, mine);
  const holds = (s: Section) => !!at && s.columns.some((c) => c.includes(at));
  if (at) return (holds(finals) ? finals : sections.find(holds) ?? sections[0]).key;
  const moved = finals.columns.flat().some((x) => x.match && x.match.state !== "scheduled" && x.match.state !== "ready");
  if (moved) return finals.key;
  return (sections.find((s) => liveIn(s.columns) > 0) ?? sections[0]).key;
}

// the round that opens on a phone: mine, else the first one with a match still to end, else the final
export function openRound(tree: Tree, mine: string | null | undefined): number {
  const at = placeOfPlayer(tree, mine);
  if (at) return at.round;
  const open = tree.rounds.findIndex((row) => row.some((x) => x.match && !ENDED.has(x.match.state) && x.match.state !== "cancelled"));
  return open < 0 ? tree.rounds.length - 1 : open;
}

// ---- a player's way ----------------------------------------------------------------------------

// is this place on the player's way, and did the player go on from it?
export function wayOf(x: TreeNode, id: string | null | undefined): { on: boolean; through: boolean } {
  if (!id) return { on: false, through: false };
  if (x.isBye) return { on: x.bye?.id === id, through: x.bye?.id === id };
  const on = sideIn(x.match, id) !== null;
  return { on, through: on && winnerOf(x.match)?.id === id };
}

// the match that decides a side of m (null: the side came with the draw, or the bracket is not a tree)
export function feederOf(e: Pick<TournamentDetail, "stages" | "bracket" | "signups">, m: Match, side: "a" | "b"): Match | null {
  const tree = bracketTree(e);
  if (!tree || tree.forecast) return null;
  for (const row of tree.rounds)
    for (const x of row)
      if (x.match?.id === m.id) return tree.rounds[x.round - 1]?.[x.slot * 2 + (side === "b" ? 1 : 0)]?.match ?? null;
  return null;
}

// how a player's event stands: out (the label of the match lost), won, or still in
export function soloEnd(e: Pick<TournamentDetail, "stages">, id: string): { out: Match | null; won: boolean } {
  const mine = e.stages.flatMap((s) => s.matches).filter((m) => sideIn(m, id) && ENDED.has(m.state) && m.winner);
  const last = mine.sort((a, b) => a.round - b.round)[mine.length - 1] ?? null;
  if (!last) return { out: null, won: false };
  if (winnerOf(last)?.id !== id) return { out: last, won: false };
  const top = Math.max(...e.stages.flatMap((s) => s.matches.map((m) => m.round)));
  return { out: null, won: last.round === top };
}

// a round's kind from its label ("Round of 64", "Quarterfinal"), null: another label
export function roundOf(label: string): number | null {
  const l = label.trim().toLowerCase();
  const of = /^round of (\d{1,3})$/.exec(l);
  if (of) return Number(of[1]);
  if (l === "final") return 2;
  if (l === "semifinal" || l === "semifinals") return 4;
  if (l === "quarterfinal" || l === "quarterfinals") return 8;
  return null;
}

// the players' pictures: under the id of the player's team of one (its sign-up id, so a new name changes nothing), and
// under the name in lower case for a platform that does not name the sign-up
export function playerFaces(signups: readonly Signup[] | null | undefined, teams: readonly Team[] | null | undefined): ReadonlyMap<string, string> {
  const faces = new Map<string, string>();
  const byId = new Map<string, string>();
  for (const s of signups ?? []) {
    if (!s.avatarUrl) continue;
    byId.set(s.id, s.avatarUrl);
    faces.set(s.name.toLowerCase(), s.avatarUrl);
  }
  for (const team of teams ?? []) {
    if (!team.signupId) continue;
    const url = byId.get(team.signupId);
    if (url) faces.set(team.id, url);
  }
  return faces;
}
