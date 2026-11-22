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
}

// a gap longer than this between two rounds on one server starts a new session
export const SESSION_GAP_MS = 10 * 60 * 1000;

export const CAP_CHOICES_MB = [25, 50, 100, 250, 500] as const;
export const DEFAULT_CAP_MB = 100;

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
    size: base64Size(e.bytes || "")
  };
}

// a new round into the list (newest session last or first, any order): the session it continues
// (the newest one only), else a new one. Returns the session changed or made (`sessions` is not changed) and the
// serial the round is stored under: the client counts its rounds from 1 again after a restart, so a round that
// continues a session with a round of the same number takes the next free number there (its chat lines too)
export function placeRound(sessions: LocalSession[], e: RecordRoundEvent, chat: ChatLine[], pageMode: string | null, newId: () => string): { session: LocalSession; isNew: boolean; serial: number } {
  let round = roundOf(e);
  const at = e.unixTime * 1000;
  const end = at + round.length * 1000;
  let newest: LocalSession | null = null;
  for (const s of sessions) if (!newest || s.endedAt > newest.endedAt) newest = s;
  if (newest && continues(newest, e)) {
    // the same round twice (the event again after a reload of the client) is kept once
    const again = newest.rounds.find((r) => r.unixTime === round.unixTime && r.map === round.map && r.length === round.length);
    if (!again && newest.rounds.some((r) => r.serial === round.serial)) {
      const next = Math.max(...newest.rounds.map((r) => r.serial)) + 1;
      chat = chat.map((l) => (l.round === round.serial ? { ...l, round: next } : l));
      round = { ...round, serial: next };
    }
    const rounds = again ? newest.rounds : [...newest.rounds, round];
    const lines = again ? newest.chat : [...newest.chat, ...chat];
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
      rounds: [round],
      chat,
      keep: false,
      size: sessionSize([round], chat)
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

// the session's own summary: rounds, the player's last score, the time played
export function summaryOf(s: LocalSession): { rounds: number; score: number | null; seconds: number } {
  const scored = [...s.rounds].reverse().find((r) => r.score !== null);
  return { rounds: s.rounds.length, score: scored ? scored.score : null, seconds: Math.max(0, Math.round((s.endedAt - s.startedAt) / 1000)) };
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
