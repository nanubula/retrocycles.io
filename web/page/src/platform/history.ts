// Tournament history: what the record of past events, the knockout brackets, team pages
// and the replay viewer work out from the platform's answers. Pure (no imports but types;
// tests/history.test.ts).
import type { ChatLine, GameRole, HistoryEventRow, Match, ReplayIndex, ReplayRecording, ReplayRound, RoundEnd, Stage, TeamRef } from "./tournamentTypes";

// ---- the record of past events -----------------------------------------------------------------

// the year an event belongs to: the archive dates days at noon UTC, so the UTC year
export function yearOf(startsAt: number): number {
  return new Date(startsAt * 1000).getUTCFullYear();
}

export interface YearGroup {
  year: number;
  rows: HistoryEventRow[]; // newest first; empty: no event that year (a gap in the record)
}

// the rows by year, newest first; a year between the first and the last with no event is kept,
// empty, so the record shows its gap. Rows come newest first (the platform's order)
export function yearGroups(rows: HistoryEventRow[], keepGaps = true): YearGroup[] {
  const byYear = new Map<number, HistoryEventRow[]>();
  for (const r of rows) {
    const y = yearOf(r.event.startsAt);
    byYear.set(y, [...(byYear.get(y) ?? []), r]);
  }
  if (!byYear.size) return [];
  const years = [...byYear.keys()].sort((a, b) => b - a);
  const out: YearGroup[] = [];
  for (let y = years[0]; y >= years[years.length - 1]; y--) {
    const list = byYear.get(y);
    if (list) out.push({ year: y, rows: list });
    else if (keepGaps) out.push({ year: y, rows: [] });
  }
  return out;
}

// a team name as one key: case, colour codes and spaces do not count (as the platform's name key)
export function nameKey(name: string): string {
  return name
    .replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "")
    .toLowerCase()
    .replace(/\s+/g, "");
}

export interface TitleCount {
  key: string;
  name: string; // the name of its latest title
  slug: string | null; // its team page
  team: TeamRef; // the latest title's team (mark and colour)
  historical: boolean; // that title is from the archive
  titles: number;
  first: number; // the number (or year) of its first and latest title, for the line under the name
  last: number;
}

// the teams with the most titles in the rows, most first (a tie: the earlier first title first)
export function titleCounts(rows: HistoryEventRow[], top = 5): TitleCount[] {
  const by = new Map<string, TitleCount>();
  // rows are newest first: the first seen is the latest title
  for (const r of rows) {
    const c = r.event.champion;
    if (!c) continue;
    const key = r.championSlug ?? nameKey(c.name);
    const at = r.event.number ?? yearOf(r.event.startsAt);
    const x = by.get(key);
    if (x) {
      x.titles++;
      x.first = Math.min(x.first, at);
    } else by.set(key, { key, name: c.name, slug: r.championSlug ?? null, team: c, historical: r.historical, titles: 1, first: at, last: at });
  }
  return [...by.values()].sort((a, b) => b.titles - a.titles || a.first - b.first).slice(0, top);
}

// the rows a search keeps: a team (champion or runner-up) by part of its name, or the event's
// number ("183", "#183")
export function searchRows(rows: HistoryEventRow[], query: string, replaysOnly = false): HistoryEventRow[] {
  const q = query.trim().toLowerCase();
  const num = /^#?(\d{1,4})$/.exec(q);
  return rows.filter((r) => {
    if (replaysOnly && !(r.replayMatches ?? 0)) return false;
    if (!q) return true;
    if (num) return String(r.event.number ?? "") === num[1];
    const names = [r.event.champion?.name, r.runnerUp?.name, r.event.name].filter(Boolean) as string[];
    return names.some((n) => nameKey(n).includes(nameKey(q)) || n.toLowerCase().includes(q));
  });
}

// ---- knockout brackets -------------------------------------------------------------------------

export interface BracketColumn {
  round: number;
  label: string; // "Quarter Finals"
  matches: Match[]; // top to bottom
  // how this column's matches lead into the next column's: "pairs" (two into one: the classic
  // bracket, elbow lines), "straight" (one into one), or "none" (the data does not say)
  next: "pairs" | "straight" | "none";
}

function sideIds(m: Match): string[] {
  return [m.a?.id, m.b?.id].filter((x): x is string => !!x);
}

function winnerId(m: Match): string | null {
  if (m.winner === "a") return m.a?.id ?? null;
  if (m.winner === "b") return m.b?.id ?? null;
  return null;
}

// does `feeder` lead into `m`: its winner (or, undecided, either side) plays in m
function feeds(feeder: Match, m: Match): boolean {
  const into = sideIds(m);
  const w = winnerId(feeder);
  return w ? into.includes(w) : sideIds(feeder).some((id) => into.includes(id));
}

// a bracket stage as columns, one per round (by `round`), each match placed beside the matches it
// came from: built from the last round back, so a round's order follows the one after it (the
// archive's order inside a round is the wiki's, not always the tree's)
export function bracketColumns(stage: Stage): BracketColumn[] {
  const rounds = new Map<number, Match[]>();
  for (const m of stage.matches) rounds.set(m.round, [...(rounds.get(m.round) ?? []), m]);
  const keys = [...rounds.keys()].sort((a, b) => a - b);
  const cols: BracketColumn[] = keys.map((r) => ({ round: r, label: rounds.get(r)![0].label, matches: [...rounds.get(r)!], next: "none" }));
  for (let i = cols.length - 2; i >= 0; i--) {
    const here = cols[i];
    const after = cols[i + 1];
    const left = [...here.matches];
    const ordered: Match[] = [];
    let linked = 0;
    for (const m of after.matches) {
      // the feeders of m, its side a's first
      const mine = left.filter((f) => feeds(f, m));
      mine.sort((x, y) => (sideOf(x, m) === "a" ? -1 : 0) - (sideOf(y, m) === "a" ? -1 : 0));
      for (const f of mine) {
        ordered.push(f);
        left.splice(left.indexOf(f), 1);
      }
      linked += mine.length;
    }
    here.matches = [...ordered, ...left];
    const n = here.matches.length;
    const k = after.matches.length;
    // the tree's shape only when every match of this round leads where its place says
    const pairs = n === 2 * k && here.matches.every((f, j) => feeds(f, after.matches[Math.floor(j / 2)]));
    const straight = n === k && here.matches.every((f, j) => feeds(f, after.matches[j]));
    here.next = pairs ? "pairs" : straight ? "straight" : "none";
    void linked;
  }
  return cols;
}

// the side of m that `feeder`'s winner plays on
function sideOf(feeder: Match, m: Match): "a" | "b" | null {
  const w = winnerId(feeder) ?? sideIds(feeder)[0] ?? null;
  if (!w) return null;
  if (m.a?.id === w) return "a";
  if (m.b?.id === w) return "b";
  return null;
}

// ---- replays -----------------------------------------------------------------------------------

// one round of a match's replays, in the order they play: recording by recording (the platform
// sends them by recording time), each recording's rounds by their serial
export interface ReelItem {
  rec: number; // the recording's index in the replay index
  round: number; // the round's index in its recording
  n: number; // the round serial (chat.jsonl's `round`)
  game: number;
  fileUrl: string | null;
  partial: boolean;
  end: RoundEnd | null; // how the round ended (null: the archive does not say)
  role: GameRole | null; // what its game was (null: the archive does not say)
  matchGame: number | null; // its game of the match when role is "match"
}

export function reelOf(index: ReplayIndex): ReelItem[] {
  const out: ReelItem[] = [];
  index.recordings.forEach((r, rec) => {
    [...r.rounds]
      .map((x, round) => ({ x, round }))
      .sort((p, q) => p.x.n - q.x.n)
      .forEach(({ x, round }) =>
        out.push({
          rec,
          round,
          n: x.n,
          game: x.game,
          fileUrl: x.fileUrl,
          partial: x.partial,
          end: x.end ?? null,
          role: x.role ?? null,
          matchGame: x.role === "match" ? x.matchGame ?? null : null
        })
      );
  });
  return out;
}

// the reel item after `at` that has a file (null: the end of the match)
export function nextPlayable(reel: ReelItem[], at: number): number | null {
  for (let i = at + 1; i < reel.length; i++) if (reel[i].fileUrl) return i;
  return null;
}

// where the viewer opens a recording: its first round of the match's games that has a file, not
// the first warm-up; else the recording's first round with a file; else the reel's first. rec -1:
// the match, wherever it starts (the first recording that holds a game of it)
export function startItem(reel: ReelItem[], rec: number): number | null {
  const match = reel.findIndex((x) => (rec < 0 || x.rec === rec) && x.role === "match" && x.fileUrl);
  if (match >= 0) return match;
  const any = reel.findIndex((x) => x.rec === rec && x.fileUrl);
  return any >= 0 ? any : nextPlayable(reel, -1);
}

// how the strip and the match name a recorded game: a game of the match by its number, else by
// its role; a game the archive says nothing about by its place in the recording
export type GameName = { kind: "match"; n: number } | { kind: "warmup" | "restart" | "after" | "other" } | { kind: "game"; n: number };

export function gameName(role: GameRole | null | undefined, matchGame: number | null | undefined, game: number): GameName {
  if (role === "match") return matchGame ? { kind: "match", n: matchGame } : { kind: "game", n: game };
  if (role === "warmup" || role === "restart" || role === "after" || role === "other") return { kind: role };
  return { kind: "game", n: game };
}

// a game that is not part of the match (the strip shows it quieter)
export function asideRole(role: GameRole | null | undefined): boolean {
  return role === "warmup" || role === "restart" || role === "after" || role === "other";
}

// does a recording's late start or early stop cut the match? With the archive's roles only where it
// does: not a warm-up the recorder joined late, not the games after the match it did not keep. A late
// start cuts the recording's round 1 (or the rounds of its game before it): when round 1 is not in the
// index (a warm-up or a game played again, which the archive does not publish), the late start was
// before the match. lateGame: the game of the match whose start is not in the recording
export function recordingCuts(r: ReplayRecording): { startsLate: boolean; lateGame: number | null; endsEarly: boolean } {
  const first = [...r.rounds].sort((a, b) => a.n - b.n)[0];
  const cutsFirst = r.startsLate && first?.n === 1;
  if (!r.rounds.some((x) => x.role)) return { startsLate: cutsFirst, lateGame: null, endsEarly: r.endsEarly };
  const hasMatch = r.rounds.some((x) => x.role === "match");
  const late = cutsFirst && first.role === "match";
  return { startsLate: late, lateGame: late ? (first.matchGame ?? null) : null, endsEarly: r.endsEarly && hasMatch && !r.complete };
}

// the games of the match no recording holds, up to the last one a recording holds (a game after it
// is the "stops before the match ended" note's)
export function gamesNotRecorded(recordings: ReplayRecording[]): number[] {
  const held = new Set(recordings.flatMap((r) => r.rounds.filter((x) => x.role === "match" && x.matchGame).map((x) => x.matchGame as number)));
  if (!held.size) return [];
  const out: number[] = [];
  for (let n = 1; n < Math.max(...held); n++) if (!held.has(n)) out.push(n);
  return out;
}

export interface RecordingGames {
  match: number[]; // the match's games the recording holds, in order (their numbers in the match)
  aside: Partial<Record<"warmup" | "restart" | "after" | "other", number>>; // other games, counted by role
  unknown: number[]; // games the archive says nothing about (their place in the recording)
}

// the games of one recording, as the match view lists them
export function recordingGames(rounds: ReplayRound[]): RecordingGames {
  const seen = new Map<number, ReplayRound>();
  for (const r of rounds) if (!seen.has(r.game)) seen.set(r.game, r);
  const out: RecordingGames = { match: [], aside: {}, unknown: [] };
  [...seen.entries()]
    .sort((a, b) => a[0] - b[0])
    .forEach(([game, r]) => {
      if (r.role === "match" && r.matchGame) out.match.push(r.matchGame);
      else if (r.role && r.role !== "match") out.aside[r.role] = (out.aside[r.role] ?? 0) + 1;
      else out.unknown.push(game);
    });
  return out;
}

// a recording's chat lines up to now: every line of the rounds before this one, and this round's
// up to its game time (a line before the round's start is the wait before it). Lines come in the
// recording's order (its clock)
export function chatUpTo(lines: ChatLine[], serial: number, gameTime: number): ChatLine[] {
  return lines.filter((l) => l.round < serial || (l.round === serial && l.t <= gameTime + 1e-6));
}

// a recording's chat (JSON lines); a line that does not read is left out
export function chatLines(text: string): ChatLine[] {
  const out: ChatLine[] = [];
  for (const line of text.split(/\r?\n/)) {
    if (!line.trim()) continue;
    try {
      const x = JSON.parse(line) as ChatLine;
      if (x && typeof x.text === "string" && typeof x.t === "number" && typeof x.round === "number") out.push(x);
    } catch {
      /* a damaged line */
    }
  }
  return out.sort((a, b) => (a.clock ?? 0) - (b.clock ?? 0));
}

// a chat line's speaker and words ("Name: words"); the speaker is the text before the first ": "
// when the line names a player, else null (a /me line, a server line)
export function chatSpeaker(line: ChatLine): { name: string | null; words: string } {
  if (line.kind !== "chat" || line.player === undefined) return { name: null, words: line.text };
  const at = line.text.indexOf(": ");
  if (at <= 0) return { name: null, words: line.text };
  return { name: line.text.slice(0, at), words: line.text.slice(at + 2) };
}

// seconds as the viewer's clock writes them: "3:07", "1:02:45"
export function clockText(seconds: number): string {
  const s = Math.max(0, Math.floor(seconds + 1e-6));
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const ss = String(s % 60).padStart(2, "0");
  return h ? h + ":" + String(m).padStart(2, "0") + ":" + ss : m + ":" + ss;
}

// the speeds the viewer steps through (- and = one step down or up), tronstats' replay's ladder
export const SPEEDS = [0.25, 0.5, 0.75, 1, 1.5, 2, 2.5, 4, 8];

// the next speed down or up; a speed off the ladder first goes to its nearest step
export function speedStep(speed: number, up: boolean): number {
  let at = 0;
  for (let i = 1; i < SPEEDS.length; i++) if (Math.abs(SPEEDS[i] - speed) < Math.abs(SPEEDS[at] - speed)) at = i;
  if (Math.abs(SPEEDS[at] - speed) > 1e-6) return SPEEDS[at];
  return SPEEDS[Math.max(0, Math.min(SPEEDS.length - 1, at + (up ? 1 : -1)))];
}

// ---- team marks for teams with none ------------------------------------------------------------

// an archive team chose no mark: its initials (up to 3), or its first 2 characters
export function initialsOf(name: string): string {
  const plain = name.replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "").trim();
  const words = plain.split(/[\s_\-.]+/).filter((w) => /[\p{L}\p{N}]/u.test(w));
  if (words.length >= 2) return words.slice(0, 3).map((w) => [...w.replace(/[^\p{L}\p{N}]/gu, "")][0] ?? "").join("").toUpperCase();
  const one = [...(words[0] ?? plain).replace(/[^\p{L}\p{N}]/gu, "")];
  return (one.slice(0, 2).join("") || "?").replace(/^./, (c) => c.toUpperCase());
}

// "1st", "2nd", ... in English; the page's own words come from its catalogue (ordinal rules)
export function placeKind(place: number): "one" | "two" | "few" | "other" {
  const t = place % 100;
  if (t >= 11 && t <= 13) return "other";
  if (place % 10 === 1) return "one";
  if (place % 10 === 2) return "two";
  if (place % 10 === 3) return "few";
  return "other";
}
