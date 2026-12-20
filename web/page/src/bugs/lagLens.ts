// The lag lens in a bug report: the game's last 30 s of the player's own cycle (API.md getLagRing,
// src/tron/gLagLensRing.h has the rows) and the snapshots it kept at a death the client did not expect or on the
// LAG_SNAPSHOT key. Pure (tests/bugLagLens.test.ts): watch.ts keeps the snapshots on the device (localStorage, at most
// LAG_SAVED_MAX), send.ts puts them into the report.
//
// The platform keeps an event's small data up to 2 KiB and drops fields of the body it does not know, so a snapshot
// travels as events: one "lag lens" note with the snapshot's header, then notes of its rows, each under LAG_DATA_MAX.
import type { BugEvent } from "./recorder";

// one row: kind, age in ms before "at", game time, then the kind's fields (null: not known)
export type LagRow = Array<number | null>;

export interface LagSnapshot {
  v: number;
  why: string; // "now", "death", "key"
  at: number; // the device's clock (ms), as Date.now
  gameTime: number;
  client: number; // the client's number on the server (sn_myNetID)
  player: number; // the own player's network id, 0 without one
  rubberMax: number;
  roundStem: string | null; // the server's name for the round: no server sends one yet
  rounds: Array<[number, number]>; // (device clock ms, game time) at each recent round's start
  rows: LagRow[];
}

export interface LagRing {
  now: LagSnapshot | null;
  saved: LagSnapshot[];
}

// what the report's context says of the game (BugContext.game)
export interface LagContext {
  gameTime: number | null;
  client: number | null;
  player: number | null;
  roundStem: string | null;
  rounds: Array<[number, number]>;
}

export const LAG_DATA_MAX = 1900; // bytes of one event's data (the platform takes 2048)
export const LAG_ROWS_MAX = 2048;
export const LAG_SAVED_MAX = 2;
export const LAG_STORE_MAX = 160 * 1024; // characters of the snapshots kept on the device
export const LAG_STORE_DAYS = 7;
export const LAG_STORE_KEY = "rc.lagSnapshots";

const isNum = (x: unknown): x is number => typeof x === "number" && Number.isFinite(x);

export function isSnapshot(x: unknown): x is LagSnapshot {
  if (!x || typeof x !== "object") return false;
  const s = x as Record<string, unknown>;
  return (
    isNum(s.at) &&
    typeof s.why === "string" &&
    Array.isArray(s.rows) &&
    s.rows.every((r) => Array.isArray(r) && r.every((v) => v === null || isNum(v)))
  );
}

// a snapshot as the report takes it: the known fields, at most LAG_ROWS_MAX rows (the newest)
function clean(s: LagSnapshot): LagSnapshot {
  const num = (x: unknown) => (isNum(x) ? x : 0);
  return {
    v: num(s.v) || 1,
    why: String(s.why).slice(0, 20),
    at: s.at,
    gameTime: num(s.gameTime),
    client: num(s.client),
    player: num(s.player),
    rubberMax: num(s.rubberMax),
    roundStem: typeof s.roundStem === "string" ? s.roundStem.slice(0, 120) : null,
    rounds: (Array.isArray(s.rounds) ? s.rounds : []).filter((r) => Array.isArray(r) && isNum(r[0]) && isNum(r[1])).slice(-4) as Array<[number, number]>,
    rows: s.rows.slice(-LAG_ROWS_MAX)
  };
}

// getLagRing()'s answer (an object, or its JSON text); null for anything else
export function parseLagRing(value: unknown): LagRing | null {
  let v = value;
  if (typeof v === "string") {
    try {
      v = JSON.parse(v);
    } catch {
      return null;
    }
  }
  if (!v || typeof v !== "object") return null;
  const r = v as { now?: unknown; saved?: unknown };
  const now = isSnapshot(r.now) ? clean(r.now) : null;
  const saved = Array.isArray(r.saved) ? r.saved.filter(isSnapshot).map(clean) : [];
  return { now, saved };
}

const key = (s: LagSnapshot) => `${s.why}-${s.at}`;

// the saved snapshots of both lists, each once, oldest first, the newest LAG_SAVED_MAX; none sent before (at <= sentUpTo)
export function mergeSaved(a: LagSnapshot[], b: LagSnapshot[], sentUpTo = 0): LagSnapshot[] {
  const seen = new Map<string, LagSnapshot>();
  for (const s of a.concat(b)) if (s.at > sentUpTo && !seen.has(key(s))) seen.set(key(s), s);
  return [...seen.values()].sort((x, y) => x.at - y.at).slice(-LAG_SAVED_MAX);
}

// ---- the device's copy (localStorage) ----------------------------------------------------------------------------------

export interface LagStore {
  saved: LagSnapshot[];
  sentUpTo: number; // the newest snapshot a report took: it goes in no other
}

export function readStore(text: string | null, now = Date.now()): LagStore {
  try {
    const v = JSON.parse(text ?? "") as { saved?: unknown; sentUpTo?: unknown };
    const sentUpTo = isNum(v.sentUpTo) ? v.sentUpTo : 0;
    const oldest = now - LAG_STORE_DAYS * 24 * 3600 * 1000;
    const saved = Array.isArray(v.saved) ? v.saved.filter(isSnapshot).map(clean).filter((s) => s.at >= oldest) : [];
    return { saved: mergeSaved(saved, [], sentUpTo), sentUpTo };
  } catch {
    return { saved: [], sentUpTo: 0 };
  }
}

// the store as text, under LAG_STORE_MAX: the oldest snapshots go first, then rows of the oldest one left
export function storeText(store: LagStore): string {
  let saved = store.saved.slice(-LAG_SAVED_MAX);
  let text = JSON.stringify({ saved, sentUpTo: store.sentUpTo });
  while (text.length > LAG_STORE_MAX && saved.length > 1) {
    saved = saved.slice(1);
    text = JSON.stringify({ saved, sentUpTo: store.sentUpTo });
  }
  while (text.length > LAG_STORE_MAX && saved.length === 1 && saved[0].rows.length > 0) {
    const s = saved[0];
    saved = [{ ...s, rows: s.rows.slice(Math.ceil(s.rows.length / 4)) }];
    text = JSON.stringify({ saved, sentUpTo: store.sentUpTo });
  }
  return text;
}

// ---- into the report ---------------------------------------------------------------------------------------------------

const bytes = (x: unknown) => new TextEncoder().encode(JSON.stringify(x)).length;

const WHY_WORDS: Record<string, string> = {
  now: "the last 30 s",
  death: "saved at a death the client did not expect (its meter showed rubber left)",
  key: "saved with the lag snapshot key"
};

// a snapshot as events: its header, then its rows in parts under LAG_DATA_MAX. All at the snapshot's time
export function lagEvents(s: LagSnapshot): BugEvent[] {
  const id = key(s);
  const parts: LagRow[][] = [];
  let part: LagRow[] = [];
  let size = bytes({ lag: id, part: 9999, rows: [] });
  for (const row of s.rows) {
    const rowSize = bytes(row) + 1;
    if (part.length > 0 && size + rowSize > LAG_DATA_MAX) {
      parts.push(part);
      part = [];
      size = bytes({ lag: id, part: 9999, rows: [] });
    }
    part.push(row);
    size += rowSize;
  }
  if (part.length > 0) parts.push(part);
  const head: BugEvent = {
    t: s.at,
    k: "note",
    m: `lag lens: ${WHY_WORDS[s.why] ?? s.why}, ${s.rows.length} rows, game time ${s.gameTime.toFixed(2)}`,
    d: {
      lag: id,
      v: s.v,
      why: s.why,
      at: s.at,
      gameTime: s.gameTime,
      client: s.client,
      player: s.player,
      rubberMax: s.rubberMax,
      roundStem: s.roundStem,
      rounds: s.rounds,
      parts: parts.length
    }
  };
  return [head, ...parts.map((rows, i) => ({ t: s.at, k: "note" as const, m: `lag lens: rows ${i + 1}/${parts.length}`, d: { lag: id, part: i + 1, rows } }))];
}

export function isLagEvent(e: BugEvent): boolean {
  return !!e.d && typeof e.d.lag === "string";
}

// the report's events of the ring now (when it holds rows) and of the snapshots kept
export function ringEvents(ring: LagRing | null, saved: LagSnapshot[]): BugEvent[] {
  const all = [...saved];
  if (ring?.now && ring.now.rows.length > 0) all.push(ring.now);
  return all.flatMap(lagEvents);
}

// the context's game fields: from the ring now, else the newest snapshot
export function lagContext(ring: LagRing | null, saved: LagSnapshot[]): LagContext | null {
  const s = ring?.now ?? saved[saved.length - 1] ?? null;
  if (!s) return null;
  return { gameTime: s.gameTime, client: s.client || null, player: s.player || null, roundStem: s.roundStem, rounds: s.rounds };
}

// the newest kept snapshot (not the ring now) a report's events hold: the store's sentUpTo once it is sent
export function sentUpTo(events: BugEvent[]): number {
  let newest = 0;
  for (const e of events) if (isLagEvent(e) && e.d?.why !== "now" && isNum(e.d?.at) && (e.d.at as number) > newest) newest = e.d.at as number;
  return newest;
}
