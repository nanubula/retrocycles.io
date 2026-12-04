// A recording's pack: every published round
// of the recording, each a record file in the compact public form (web/wasm/API.md "Replays"), and
// its chat, in one file, so the viewer fetches a match in one request and jumps to any round at once.
//   "RCGP", u16 version 1, u16 members; per member: u8 kind (1 a round, 2 the chat as zlib-deflated
//   JSON lines, 3 the recording's info as zlib-deflated JSON: its sides, and "names", its in-game names
//   linked to the archive's merged players; 4 the rounds' events from tronstats as zlib-deflated JSON:
//   {"source", "rounds": {<round file name>: [{t, kind, team, x, y, who, target, by, ok, converted}]}}),
//   u16 name length, name (UTF-8), u32 offset, u32 length; then the members' bytes. Other kinds are skipped.
// A player replay's pack has the same members; its info is
// {"kind": "player-replay", "rounds": [{file, id, serial, match, round, mode, map, startedAt, endedAt, server,
// source, players: [{recordId, name, team, score, nick}], you}]}, oldest first (`played` below); `nick` is the player's
// tronstats nickname, tied to their login (null: none), which the viewer shows when it does not use the recorded names.
// A pickup match's pack has the same info with "kind": "pickup", and "names" when the platform links them.
import type { ChatLine } from "./tournamentTypes";
import type { PackEvent } from "../components/tournaments/history/replay/model";
import { chatLines } from "./history";

export interface ReplayPack {
  rounds: Map<string, ArrayBuffer>; // by the round file's name (the last part of its fileUrl)
  chat: ChatLine[] | null; // null: the pack holds no chat
  // which of the record's teams played each side of a match the recording holds (the match's a and b)
  sides: PackSide[];
  names: Record<string, string> | null; // an in-game name (no colour codes) -> the merged player's name
  events: Record<string, PackEvent[]> | null; // tronstats' events by the round file's name
  played?: PackRound[] | null; // a player replay's rounds, oldest first (none in a tournament's pack)
  nicks?: Record<string, string> | null; // a recorded name (no colour codes) -> the player's tronstats nickname (a name with the same one in every round it is in)
  roundNicks?: Record<string, Record<string, string>> | null; // the same by the round file's name: each round's own players
}

export interface PackRound {
  file: string; // the round's member name
  id: number;
  serial: number; // the record's round serial (the chat lines' `round`)
  mode: string | null;
  server: string;
  source: string;
  startedAt: number; // unix seconds
  endedAt: number;
  players: { recordId: number; name: string; team: string | null; score: number | null; nick?: string | null }[];
  views?: number[]; // the record ids whose own view this viewer may load
  you?: number | null; // the signed-in player's record id in the round; null: not theirs (or a link's pack)
}

export interface PackSide {
  ladle: number;
  match: number; // the match's index in its Ladle
  a: string[]; // the record's team names
  b: string[];
}

const ROUND = 1;
const CHAT = 2;
const INFO = 3;
const EVENTS = 4;

// the pack's members; throws for a file that is no pack (the viewer then reads the round files one by one)
export async function readPack(buf: ArrayBuffer): Promise<ReplayPack> {
  const v = new DataView(buf);
  const magic = buf.byteLength >= 8 ? String.fromCharCode(v.getUint8(0), v.getUint8(1), v.getUint8(2), v.getUint8(3)) : "";
  if (magic !== "RCGP" || v.getUint16(4, true) !== 1) throw new Error("not a replay pack");
  const n = v.getUint16(6, true);
  const text8 = new TextDecoder();
  const rounds = new Map<string, ArrayBuffer>();
  let chat: ChatLine[] | null = null;
  let sides: PackSide[] = [];
  let names: Record<string, string> | null = null;
  let events: Record<string, PackEvent[]> | null = null;
  let played: PackRound[] | null = null;
  let nicks: Record<string, string> | null = null;
  let roundNicks: Record<string, Record<string, string>> | null = null;
  let pos = 8;
  for (let i = 0; i < n; i++) {
    if (pos + 3 > buf.byteLength) throw new Error("short pack directory");
    const kind = v.getUint8(pos);
    const len = v.getUint16(pos + 1, true);
    pos += 3;
    if (pos + len + 8 > buf.byteLength) throw new Error("short pack directory");
    const name = text8.decode(new Uint8Array(buf, pos, len));
    pos += len;
    const off = v.getUint32(pos, true);
    const size = v.getUint32(pos + 4, true);
    pos += 8;
    if (off < 8 || off + size > buf.byteLength) throw new Error("pack member outside the file");
    if (kind === ROUND) rounds.set(name, buf.slice(off, off + size));
    else if (kind === CHAT) chat = chatLines(await inflate(new Uint8Array(buf, off, size)));
    else if (kind === INFO) {
      const text = await inflate(new Uint8Array(buf, off, size));
      sides = packSides(text);
      names = packNames(text);
      played = packPlayed(text);
      ({ nicks, roundNicks } = packNicks(played));
    } else if (kind === EVENTS) events = packEvents(await inflate(new Uint8Array(buf, off, size)));
  }
  return { rounds, chat, sides, names, events, played, nicks, roundNicks };
}

// the players' tronstats nicknames by their recorded names (colour codes left out), each round's for its own players; for
// the whole pack only a name that has the same nickname in every round it is in (the rounds of a pack can come from other
// servers, where another player may use the name); null when the pack names none
function packNicks(played: PackRound[] | null): { nicks: Record<string, string> | null; roundNicks: Record<string, Record<string, string>> | null } {
  const byRound: Record<string, Record<string, string>> = {};
  const seen = new Map<string, Set<string | null>>();
  const plain = (name: string) => name.replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "").trim();
  for (const r of played ?? []) {
    const count = new Map<string, number>();
    for (const p of r.players) count.set(plain(p.name), (count.get(plain(p.name)) ?? 0) + 1);
    const own: Record<string, string> = {};
    for (const p of r.players) {
      const name = plain(p.name);
      // a name two players of the round have: nobody's nickname
      const nick = (count.get(name) ?? 0) > 1 ? null : p.nick;
      if (!seen.has(name)) seen.set(name, new Set());
      seen.get(name)!.add(nick ?? null);
      if (nick) own[name] = nick;
    }
    if (Object.keys(own).length) byRound[r.file] = own;
  }
  const all: Record<string, string> = {};
  for (const [name, set] of seen) {
    const [only] = [...set];
    if (set.size === 1 && only) all[name] = only;
  }
  return { nicks: Object.keys(all).length ? all : null, roundNicks: Object.keys(byRound).length ? byRound : null };
}

// a player replay's rounds from the info member; null for any other pack
function packPlayed(text: string): PackRound[] | null {
  try {
    const x = JSON.parse(text) as { kind?: unknown; rounds?: unknown };
    if ((x.kind !== "player-replay" && x.kind !== "pickup") || !Array.isArray(x.rounds)) return null;
    const str = (v: unknown) => (typeof v === "string" ? v : null);
    const n = (v: unknown) => (typeof v === "number" && Number.isFinite(v) ? v : null);
    return x.rounds
      .filter((r: Record<string, unknown>) => r && typeof r.file === "string")
      .map((r: Record<string, unknown>) => ({
        file: r.file as string,
        id: n(r.id) ?? 0,
        serial: n(r.serial) ?? 0,
        mode: str(r.mode),
        server: str(r.server) ?? "",
        source: str(r.source) ?? "official",
        startedAt: n(r.startedAt) ?? 0,
        endedAt: n(r.endedAt) ?? 0,
        players: (Array.isArray(r.players) ? r.players : []).map((p: Record<string, unknown>) => ({
          recordId: n(p?.recordId) ?? 0,
          name: str(p?.name) ?? "",
          team: str(p?.team),
          score: n(p?.score),
          nick: str(p?.nick)?.trim() || null
        })),
        views: Array.isArray(r.views) ? r.views.filter((v): v is number => Number.isInteger(v) && v >= 0) : [],
        you: Number.isInteger(r.you) && (r.you as number) >= 0 ? (r.you as number) : null
      }));
  } catch {
    return null;
  }
}

// the info member's sides; anything else in it is ignored, and bad JSON gives none
function packSides(text: string): PackSide[] {
  try {
    const x = JSON.parse(text) as { sides?: unknown };
    const names = (v: unknown) => (Array.isArray(v) ? v.filter((n): n is string => typeof n === "string") : []);
    return (Array.isArray(x.sides) ? x.sides : []).map((s: Record<string, unknown>) => ({
      ladle: Number(s.ladle),
      match: Number(s.match),
      a: names(s.a),
      b: names(s.b)
    }));
  } catch {
    return [];
  }
}

// the info member's name links; none when it has none
function packNames(text: string): Record<string, string> | null {
  try {
    const x = JSON.parse(text) as { names?: unknown };
    if (!x.names || typeof x.names !== "object") return null;
    const out: Record<string, string> = {};
    for (const [k, v] of Object.entries(x.names as Record<string, unknown>)) if (typeof v === "string" && v.trim()) out[k] = v.trim();
    return out;
  } catch {
    return null;
  }
}

// the events member's rounds; an event without a time or a kind is left out
function packEvents(text: string): Record<string, PackEvent[]> | null {
  try {
    const x = JSON.parse(text) as { rounds?: unknown };
    if (!x.rounds || typeof x.rounds !== "object") return null;
    const out: Record<string, PackEvent[]> = {};
    for (const [file, list] of Object.entries(x.rounds as Record<string, unknown>))
      if (Array.isArray(list)) out[file] = list.filter((e): e is PackEvent => !!e && typeof e.t === "number" && typeof e.kind === "string");
    return out;
  } catch {
    return null;
  }
}

// zlib-deflated bytes as text (DecompressionStream "deflate" is the zlib format)
async function inflate(bytes: Uint8Array): Promise<string> {
  const stream = new Blob([bytes as BlobPart]).stream().pipeThrough(new DecompressionStream("deflate"));
  return new Response(stream).text();
}

// a round's name in a pack: the last part of its fileUrl
export function packName(fileUrl: string): string {
  return decodeURIComponent(fileUrl.slice(fileUrl.lastIndexOf("/") + 1));
}
