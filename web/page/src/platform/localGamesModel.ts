// Recent games: the rules of the player's own recordings on this device, with no
// storage and no React, so the tests run them alone (tests/localGames.test.ts). The client records a
// round when RECORD_LOCAL is 1 and gives it to the page as a `recordRound` event (web/wasm/API.md);
// platform/localGames.ts keeps the rounds in IndexedDB, grouped here into sessions, and keeps the
// whole under the size cap the player chose in Settings.
import type { ChatLine } from "./tournamentTypes";

// the client's `recordRound` event: one finished round, the file as base64 (round file version 2, compact)
export interface RecordRoundEvent {
  serial: number; // this client's round counter (the record's round serial; chat's `recordRound`)
  unixTime: number; // seconds, when the round began (the device's clock)
  map: string;
  server: string; // the server's name as the client knows it ("" if not)
  address: string; // the address the client connected to ("" if not)
  self: { id: number | null; name: string; score: number | null; team: string | null; spectating: boolean };
  start: number; // the round's game times
  end: number;
  winner: string | null; // the winning team's name, if the client could tell
  players: number;
  bytes: string;
  view?: string; // with RECORD_LOCAL_VIEW 1: the round's view file (the player's own view), base64
  // absent on older bundles, which only send whole rounds
  joined?: boolean; // the recording began in the round's middle
  ended?: boolean; // the round's end was seen; false: the player left, the connection went, or it still runs
  running?: boolean; // it still runs: a later event of the round takes this one's place
  // the page's own (platform/localGames.ts): the visit to the server the round was played in (from joining to leaving),
  // and whether the round began a match (the scores were back at 0)
  visit?: string | null;
  startsMatch?: boolean;
  // the desktop client held it while its page was closed in a game (platform/heldGame.ts): it ended some time ago
  held?: boolean;
}

// a saved game's upload facts: the round event without its file, the chat
// it never has, or the page's own fields; sentAt is this device's clock at sending (the platform's round clock comes from
// it). The platform reads the clocks, the serial and the player's id and score as whole numbers
export function savedMeta(e: RecordRoundEvent, nowMs: number): Record<string, unknown> {
  const whole = (n: number | null | undefined) => (typeof n === "number" && Number.isFinite(n) ? Math.round(n) : null);
  return {
    serial: whole(e.serial),
    unixTime: whole(e.unixTime),
    map: e.map,
    server: e.server,
    address: e.address,
    self: { id: whole(e.self?.id), name: e.self?.name ?? "", score: whole(e.self?.score), team: e.self?.team ?? null, spectating: !!e.self?.spectating },
    start: e.start,
    end: e.end,
    joined: e.joined ?? false,
    ended: e.ended ?? true,
    players: whole(e.players),
    sentAt: Math.floor(nowMs / 1000)
  };
}

export interface LocalRound {
  serial: number;
  unixTime: number;
  map: string;
  length: number; // seconds
  winner: string | null;
  score: number | null; // the player's score at the round's end
  team: string | null;
  spectating: boolean;
  players: number;
  size: number; // the file's bytes
  selfId?: number | null; // the player's own record id in the round (a device clip's view names it)
  hasView?: boolean; // the device keeps the round's view file too
  cut?: boolean; // its end was not seen
  match?: number; // the visit's match it was in, from 1; none: recorded before the matches were known
}

export interface LocalSession {
  id: string;
  server: string;
  address: string;
  mode: string | null; // the page's word for the room's mode (quick, fort, custom), else from the map
  startedAt: number; // ms
  endedAt: number; // ms: the last round's end
  self: string; // the player's name in the last round
  rounds: LocalRound[];
  chat: ChatLine[]; // public chat only (never team chat or whispers)
  keep: boolean; // the cap never deletes it
  size: number; // bytes: the round files and the chat
  visit?: string; // the visit to the server (joined to left); none: recorded before the visits were known
}

// a session is one visit to a server: leaving it, or going to another, starts a new one. Where the visit is not known (a
// recording from before), a gap longer than this between two rounds on one server does
export const SESSION_GAP_MS = 10 * 60 * 1000;

export const CAP_CHOICES_MB = [25, 50, 100, 250, 500] as const;
// the smallest cap (recording is on by default, so clips work at once; the cap was 100 before)
export const DEFAULT_CAP_MB = 25;
export const OLD_DEFAULT_CAP_MB = 100;

// Recording on by default on a computer (it was off by default before); a phone or tablet keeps it
// off unless the player turns it on. rc.recordGames: "1" on, "0" off, absent: this default
export function recordDefaultOn(touch: boolean): boolean {
  return !touch;
}

// The once-only change of the defaults (rc.recordDefaults): before it an absent rc.recordGames meant off and an absent
// rc.recordCapMb 100 MB. A device that records keeps its choice and its cap (an absent cap becomes an explicit 100, as
// the default is now 25). One that did not records from now on a computer, with the default (smallest) cap. Returns the
// keys to write (null: remove), none once done
export function recordDefaultsChange(s: { record: string | null; cap: string | null; done: string | null }, touch: boolean): Record<string, string | null> {
  if (s.done) return {};
  const out: Record<string, string | null> = { done: "1" };
  if (s.record === "1") {
    if (s.cap === null) out.cap = String(OLD_DEFAULT_CAP_MB);
  } else if (!touch) {
    out.record = null;
    out.cap = null;
  }
  return out;
}

// what a round's bytes and chat count against the cap
export function chatSize(lines: ChatLine[]): number {
  let n = 0;
  for (const l of lines) n += 48 + l.text.length * 2;
  return n;
}

export function sessionSize(rounds: LocalRound[], chat: ChatLine[]): number {
  return rounds.reduce((a, r) => a + r.size, 0) + chatSize(chat);
}

// the decoded length of a base64 text
export function base64Size(b64: string): number {
  const clean = b64.replace(/\s/g, "");
  const pad = clean.endsWith("==") ? 2 : clean.endsWith("=") ? 1 : 0;
  return Math.max(0, Math.floor((clean.length * 3) / 4) - pad);
}

// the room's mode in a word: the page's own mode when it put the player there, else a guess from the map's path
export function modeOf(pageMode: string | null, map: string): string | null {
  if (pageMode === "quick") return "deathmatch";
  if (pageMode === "fort") return "fortress";
  if (pageMode === "custom") return "1v1";
  const m = map.toLowerCase();
  if (m.includes("fortress") || m.includes("fort")) return "fortress";
  if (m.includes("sumo")) return "sumo";
  if (m.includes("ctf")) return "ctf";
  return null;
}

// does the round belong to this session: the same server, and soon enough after its last round
export function continues(s: Pick<LocalSession, "server" | "address" | "endedAt">, e: Pick<RecordRoundEvent, "server" | "address" | "unixTime">): boolean {
  if (s.address !== e.address || s.server !== e.server) return false;
  const at = e.unixTime * 1000;
  return at >= s.endedAt - 60 * 1000 && at - s.endedAt <= SESSION_GAP_MS;
}

// the round as the session keeps it
export function roundOf(e: RecordRoundEvent): LocalRound {
  const length = Math.max(0, (Number(e.end) || 0) - (Number(e.start) || 0));
  return {
    serial: e.serial,
    unixTime: e.unixTime,
    map: e.map || "",
    length,
    winner: e.winner ?? null,
    score: e.self?.score ?? null,
    team: e.self?.team ?? null,
    spectating: !!e.self?.spectating,
    players: e.players || 0,
    size: base64Size(e.bytes || "") + base64Size(e.view || ""),
    selfId: e.self?.id ?? null,
    ...(e.view ? { hasView: true } : {}),
    ...(e.ended === false ? { cut: true } : {})
  };
}

// the match a visit's next round is in
function matchAfter(before: LocalRound[], starts: boolean, was?: number): number | undefined {
  const last = before[before.length - 1]?.match;
  return last === undefined ? was : starts ? last + 1 : last;
}

// a new round into the list (newest session last or first, any order): the session of its
// visit (no visit known: the newest one only, where it continues that), else a new one. Returns the session changed or made (`sessions` is not changed) and the
// serial the round is stored under: the client counts its rounds from 1 again after a restart, so a round that
// continues a session with a round of the same number takes the next free number there (its chat lines too). kept: the
// session has more of this round already, nothing is written
export function placeRound(sessions: LocalSession[], e: RecordRoundEvent, chat: ChatLine[], pageMode: string | null, newId: () => string): { session: LocalSession; isNew: boolean; serial: number; kept?: boolean } {
  let round = roundOf(e);
  const at = e.unixTime * 1000;
  const end = at + round.length * 1000;
  const visit = e.visit || null;
  let newest: LocalSession | null = null;
  for (const s of sessions) if (visit ? s.visit === visit : !newest || s.endedAt > newest.endedAt) newest = s;
  if (newest && (visit || (!newest.visit && continues(newest, e)))) {
    // the same round twice (the event again after a reload of the client, or more of a round that still ran) is kept
    // once: the longer one
    const again = newest.rounds.find((r) => r.unixTime === round.unixTime && r.map === round.map && (r.cut || r.length === round.length));
    if (again && round.length < again.length) return { session: newest, isNew: false, serial: again.serial, kept: true };
    if (!again && newest.rounds.some((r) => r.serial === round.serial)) {
      const next = Math.max(...newest.rounds.map((r) => r.serial)) + 1;
      chat = chat.map((l) => (l.round === round.serial ? { ...l, round: next } : l));
      round = { ...round, serial: next };
    }
    const at = again?.serial ?? round.serial;
    const match = matchAfter(again ? newest.rounds.slice(0, newest.rounds.indexOf(again)) : newest.rounds, !!e.startsMatch, again?.match);
    if (match !== undefined) round = { ...round, match };
    const rounds = again ? newest.rounds.map((r) => (r === again ? { ...round, serial: at } : r)) : [...newest.rounds, round];
    const lines = again && !chat.length ? newest.chat : [...newest.chat.filter((l) => !again || l.round !== at), ...chat.map((l) => ({ ...l, round: at }))];
    return {
      session: {
        ...newest,
        endedAt: Math.max(newest.endedAt, end),
        self: e.self?.name || newest.self,
        mode: newest.mode ?? modeOf(pageMode, round.map),
        rounds,
        chat: lines,
        size: sessionSize(rounds, lines)
      },
      isNew: false,
      serial: again ? again.serial : round.serial
    };
  }
  return {
    session: {
      id: newId(),
      server: e.server || "",
      address: e.address || "",
      mode: modeOf(pageMode, round.map),
      startedAt: at,
      endedAt: end,
      self: e.self?.name || "",
      rounds: [visit ? { ...round, match: 1 } : round],
      chat,
      keep: false,
      size: sessionSize([round], chat),
      ...(visit ? { visit } : {})
    },
    isNew: true,
    serial: round.serial
  };
}

// the sessions the cap deletes, oldest first: until the rest fits in capBytes. A kept session and
// the one being recorded (current) stay, even when the rest does not fit then.
export function overCap(sessions: LocalSession[], capBytes: number, current: string | null): string[] {
  let total = sessions.reduce((a, s) => a + s.size, 0);
  const out: string[] = [];
  const oldest = [...sessions].sort((a, b) => a.endedAt - b.endedAt);
  for (const s of oldest) {
    if (total <= capBytes) break;
    if (s.keep || s.id === current) continue;
    out.push(s.id);
    total -= s.size;
  }
  return out;
}

// the player's team won the round: the winning team is the player's own (colour codes aside); never
// for a round the player only watched
const CODE = /0x(?:[0-9a-fA-F]{6}|RESETT)/g;
export function youWon(r: LocalRound): boolean {
  if (r.spectating || !r.winner || !r.team) return false;
  return r.winner.replace(CODE, "") === r.team.replace(CODE, "");
}

// ---- a session's matches ------------------------------------------------------------------------

// a match of a session: rounds in a row. `first` is its first round's place in the session
export interface SessionMatch {
  n: number; // from 1
  first: number;
  rounds: number;
  at: number; // ms
  seconds: number;
  score: number | null; // the player's score at its end
  won: number | null; // the rounds the player's team won; null: none says who won
  watched: boolean; // the player only watched
  cut: boolean; // its last round's end was not seen
  players: number; // the most in one of its rounds
}

// the rounds of a list cut where a match begins: [first, count]
export function cutMatches<T>(rounds: T[], begins: (r: T, before: T) => boolean): [number, number][] {
  const out: [number, number][] = [];
  rounds.forEach((r, i) => {
    if (i === 0 || begins(r, rounds[i - 1])) out.push([i, 1]);
    else out[out.length - 1][1]++;
  });
  return out;
}

// the matches of a session on this device. Recorded before the matches were known: in Quick Play a round is a whole
// match; else all of it is shown as one
export function localMatches(s: Pick<LocalSession, "rounds" | "mode">): SessionMatch[] {
  const begins = (r: LocalRound, before: LocalRound) => (r.match !== undefined && before.match !== undefined ? r.match !== before.match : s.mode === "deathmatch");
  return cutMatches(s.rounds, begins).map(([first, count], i) => {
    const rs = s.rounds.slice(first, first + count);
    const last = rs[rs.length - 1];
    const scored = [...rs].reverse().find((r) => r.score !== null);
    const told = rs.some((r) => !r.spectating && r.winner && r.team);
    return {
      n: i + 1,
      first,
      rounds: count,
      at: rs[0].unixTime * 1000,
      seconds: Math.max(0, Math.round(last.unixTime + last.length - rs[0].unixTime)),
      score: scored ? scored.score : null,
      won: told ? rs.filter(youWon).length : null,
      watched: rs.every((r) => r.spectating),
      cut: !!last.cut,
      players: Math.max(...rs.map((r) => r.players))
    };
  });
}

// the score over matches: each one's last (a match begins at 0); null: none is known
export function scoreOver(matches: Pick<SessionMatch, "score">[]): number | null {
  const known = matches.filter((m) => m.score !== null);
  return known.length ? known.reduce((a, m) => a + (m.score as number), 0) : null;
}

// does every match have one round (Quick Play): then the matches are what is counted and won, not the rounds
export function oneRoundEach(matches: Pick<SessionMatch, "rounds">[]): boolean {
  return matches.length > 1 && matches.every((m) => m.rounds === 1);
}

type Scored = { id?: number; score?: number | null; teamScore?: number | null };
const hasScore = (p: Scored) => !!p.score || !!p.teamScore;
const anyScore = (players: Scored[]) => players.some(hasScore);

// Does a round begin a match? The client is not told of one (web/wasm/API.md, players): the scores are all back at 0 in
// the round's first seconds, and some were not before. The server's reset comes a moment after the round came into play,
// and nobody scores in the countdown. After a round in which nobody scored the match goes on, and so it does when the
// players who had points left (the ones still here had none: nothing was reset)
export const MATCH_LOOK_MS = 5000;

export class MatchWatch {
  private scored = false; // since the match began
  private scorers = new Set<number>(); // the players with points, by id, as the scores last had them
  private since = -Infinity; // when the round came into play
  starts = false; // the round that runs began a match
  // the scores now
  scores(players: Scored[], now: number) {
    if (anyScore(players)) {
      this.scored = true;
      this.scorers = new Set(players.filter((p) => hasScore(p) && typeof p.id === "number").map((p) => p.id as number));
    } else if (this.scored && players.length && now - this.since <= MATCH_LOOK_MS) {
      // a player with no id (an older client): the scores went back to 0, as before
      const reset = !this.scorers.size || players.some((p) => typeof p.id !== "number" || this.scorers.has(p.id));
      if (reset) this.starts = true;
      this.scored = false;
      this.scorers.clear();
    }
  }
  // a round comes into play
  round(players: Scored[], now: number) {
    this.since = now;
    this.starts = false;
    this.scores(players, now);
  }
  // a new visit: nothing is known of the room
  reset() {
    this.scored = false;
    this.scorers.clear();
    this.since = -Infinity;
    this.starts = false;
  }
}

// the session's own summary: rounds, the player's score over its matches, the time played
export function summaryOf(s: LocalSession): { rounds: number; score: number | null; seconds: number } {
  return { rounds: s.rounds.length, score: scoreOver(localMatches(s)), seconds: Math.max(0, Math.round((s.endedAt - s.startedAt) / 1000)) };
}

// a `chat` event while the client records: a public line of a round, as the viewer's chat reads it.
// null for what is not kept: no round being recorded, no player, a team line or a whisper
export function chatLineOf(kind: string, e: { line?: string; text?: string; playerId?: number | null; gameTime?: number; recordRound?: number | null }, clock: number): ChatLine | null {
  if (kind !== "say") return null;
  if (typeof e.recordRound !== "number" || typeof e.gameTime !== "number" || !Number.isFinite(e.gameTime)) return null;
  if (typeof e.playerId !== "number") return null;
  const text = (typeof e.text === "string" ? e.text : "").replace(/\n+$/, "");
  if (!text) return null;
  return { session: 0, clock, round: e.recordRound, t: e.gameTime, kind: "chat", text, player: e.playerId };
}
