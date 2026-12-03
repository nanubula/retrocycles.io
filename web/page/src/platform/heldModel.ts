// What the desktop client held while its page was closed in a game (DESKTOP_CLOSE_PAGE_IN_GAME, gBrowserDesktop.cpp):
// the rules with no storage and no React, so the tests run them alone (tests/heldGame.test.ts). heldGame.ts keeps them.
// - While a game the page can clip plays, the page gives the game the clip key and what a press needs that only the
//   page knows (ClipGame, with host_clip_key). With the page closed, a press is a mark the game makes itself (HeldMark):
//   the press's time, what getState() says then, and the round that ended last.
// - When the page is back it asks (host_held). The game sends its rounds first (_heldRound, kept as a recordRound
//   event), then the marks with the ids of all the rounds (_heldMarks). A mark becomes a draft as a press does
//   (clipsModel.ts clipPress); the page says what it took (host_held_taken), and only that leaves the game.
// - Every round and mark has an id. The page remembers the ids it took: the same again (a page that loaded again
//   before the game heard it) makes no second draft and no second round.
import { clipPress, type ClipDraft, type NotRecording } from "./clipsModel";
import type { PickupMode } from "./pickupModel";

// what the page knows of the game it can clip (App.tsx)
export interface ClipGame {
  serverId: string | null; // the platform's room
  server: string; // its name
  room: boolean; // one of our rooms records the game
  device: boolean; // this device records it (Recent games)
  pickup?: PickupMode | null; // a pickup server's mode (clipsModel.ts pickupServerMode)
  seconds: number; // SECONDS KEPT
}

export interface HeldMark {
  id: string;
  at: number; // ms, the press (the game's wall clock, as Date.now())
  gameTime: number | null;
  recordSince: number | null;
  recordUnix: number | null;
  recordWhy: NotRecording | null;
  address: string;
  self: string | null; // the game's names (colour codes still in)
  follow: string | null;
  ended: { unixTime: number; start: number; end: number; at: number } | null;
  game: ClipGame;
}

export const SEEN_MAX = 200; // the ids the page remembers

const num = (v: unknown): number | null => (typeof v === "number" && Number.isFinite(v) ? v : null);
const str = (v: unknown): string | null => (typeof v === "string" ? v : null);

// a mark as the game sends it; null for one of the wrong shape
export function readHeldMark(v: unknown): HeldMark | null {
  if (!v || typeof v !== "object") return null;
  const o = v as Record<string, unknown>;
  const id = str(o.id);
  const at = num(o.at);
  const g = o.game && typeof o.game === "object" ? (o.game as Record<string, unknown>) : null;
  const seconds = g ? num(g.seconds) : null;
  if (!id || at === null || !g || seconds === null || seconds <= 0) return null;
  const e = o.ended && typeof o.ended === "object" ? (o.ended as Record<string, unknown>) : null;
  const ended = e && num(e.unixTime) !== null && num(e.start) !== null && num(e.end) !== null && num(e.at) !== null ? { unixTime: num(e.unixTime)!, start: num(e.start)!, end: num(e.end)!, at: num(e.at)! } : null;
  const why = o.recordWhy === "off" || o.recordWhy === "between" || o.recordWhy === "dropped" ? o.recordWhy : null;
  return {
    id,
    at,
    gameTime: num(o.gameTime),
    recordSince: num(o.recordSince),
    recordUnix: num(o.recordUnix),
    recordWhy: why,
    address: str(o.address) ?? "",
    self: str(o.self),
    follow: str(o.follow),
    ended,
    game: { serverId: str(g.serverId), server: str(g.server) ?? "", room: g.room === true, device: g.device === true, pickup: g.pickup === "fort" || g.pickup === "tst" || g.pickup === "sbt" ? g.pickup : null, seconds }
  };
}

// the mark's draft, as a press at its time makes it, under the mark's id; null where the press kept none (no round
// recorded then, or too young)
export function heldMarkDraft(m: HeldMark, strip: (name: string) => string = (s) => s): ClipDraft | null {
  const { draft } = clipPress(
    {
      now: m.at,
      gt: m.gameTime,
      room: m.game.room,
      device: m.game.device,
      pickup: m.game.pickup ?? null,
      seconds: m.game.seconds,
      ended: m.ended,
      recordSince: m.recordSince,
      recordUnix: m.recordUnix,
      recordWhy: m.recordWhy,
      offBefore: false
    },
    {
      serverId: m.game.serverId,
      server: strip(m.game.server),
      address: m.address,
      self: m.self === null ? null : strip(m.self),
      follow: m.follow === null ? null : strip(m.follow)
    }
  );
  return draft ? { id: m.id, ...draft } : null;
}

// a _heldMarks message against the ids taken before: the drafts of the new marks (oldest first), every id the game may
// let go (the ids it sent, new or not), and the ids to remember (the newest SEEN_MAX)
export function takeHeld(v: unknown, seen: readonly string[], strip?: (name: string) => string): { drafts: ClipDraft[]; taken: string[]; seen: string[] } {
  const o = v && typeof v === "object" ? (v as Record<string, unknown>) : {};
  const rounds = Array.isArray(o.rounds) ? o.rounds.filter((x): x is string => typeof x === "string" && x.length > 0) : [];
  const marks = (Array.isArray(o.marks) ? o.marks : []).map(readHeldMark).filter((m): m is HeldMark => m !== null);
  const drafts: ClipDraft[] = [];
  for (const m of [...marks].sort((a, b) => a.at - b.at)) {
    if (seen.includes(m.id)) continue;
    const d = heldMarkDraft(m, strip);
    if (d) drafts.push(d);
  }
  const taken = [...rounds, ...marks.map((m) => m.id)];
  const fresh = taken.filter((id) => !seen.includes(id));
  return { drafts, taken, seen: [...seen, ...fresh].slice(-SEEN_MAX) };
}

// a _heldRound message: the round as a recordRound event (the room's name as the page said it, where the game has
// none), its id; null for one of the wrong shape or one taken before
export function heldRoundEvent(v: unknown, seen: readonly string[]): { id: string; round: Record<string, unknown> } | null {
  if (!v || typeof v !== "object") return null;
  const o = v as Record<string, unknown>;
  const id = str(o.id);
  const r = o.round && typeof o.round === "object" ? (o.round as Record<string, unknown>) : null;
  if (!id || !r || seen.includes(id)) return null;
  return { id, round: { ...r, server: str(r.server) || str(o.server) || "", held: true } };
}
