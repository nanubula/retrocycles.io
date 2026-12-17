// Recent games: the player's own games, recorded by the client on this device, kept in IndexedDB.
// On by default on a computer (clips work as soon as the game is installed),
// with the smallest cap; off by default on a phone or tablet. Settings turns it off.
// - The choice and the size cap are page settings in localStorage (rc.recordGames, rc.recordCapMb):
//   a device's choice, not the account's. The page gives it to the client as RECORD_LOCAL (never
//   saved by the client) when the client is ready and whenever it changes; with 0 the client does
//   no capture work at all.
// - The client gives each round as a `recordRound` event (localGamesModel.ts) when it ends or when the player leaves it,
//   and what there is of it when the page hides (recordFlush: the tab may be closed next). While it
//   records, each `chat` event says the round and its game time. Only public lines are kept
//   (chat/sort.ts "say"), as the replay viewer's chat lines; team lines and whispers never.
// - A signed-in player's rounds (not the chat) also go to the platform (savedGames.ts).
// - Database rc-local-games: store `sessions` (LocalSession, without the files, so the list reads
//   small) and store `rounds` (the round files, key "<session id>/<serial>").
// - After each round the oldest sessions go until the whole fits in the cap; a kept session (KEEP)
//   and the one being recorded never go.
// - A write tells the other pages of this browser profile (BroadcastChannel rc.localGames): the desktop client's clip
//   viewer, a second copy of the game that shares the page's storage, lists a round as soon as it ends.
import { useEffect, useRef, useState, useSyncExternalStore } from "react";
import type { Aa } from "../aa/types";
import type { ChatLine } from "./tournamentTypes";
import { sortChat, type ChatEvent } from "../chat/sort";
import { decodeGameText } from "../chat/text";
import { saveRound } from "./savedGames";
import { touchPrimary } from "../compact";
import { CAP_CHOICES_MB, DEFAULT_CAP_MB, MatchWatch, recordDefaultOn, recordDefaultsChange, chatLineOf, overCap, placeRound, sessionSize, type LocalSession, type RecordRoundEvent } from "./localGamesModel";

export type { LocalSession, LocalRound } from "./localGamesModel";

// ---- the settings --------------------------------------------------------------------------

export const RECORD_KEY = "rc.recordGames";
export const CAP_KEY = "rc.recordCapMb";
const DEFAULTS_KEY = "rc.recordDefaults";

function readKey(key: string): string | null {
  try {
    return window.localStorage.getItem(key);
  } catch {
    return memo.get(key) ?? null;
  }
}

const memo = new Map<string, string | null>(); // when storage is blocked: for this page load
const prefListeners = new Set<() => void>();
let prefVersion = 0;

function writeKey(key: string, value: string | null) {
  memo.set(key, value);
  try {
    if (value === null) window.localStorage.removeItem(key);
    else window.localStorage.setItem(key, value);
  } catch {
    // blocked storage: memo holds it
  }
  prefVersion++;
  for (const fn of prefListeners) fn();
}

export function recordOnByDefault(): boolean {
  return recordDefaultOn(touchPrimary());
}

// the change of the recording defaults, once per device, before anything reads the two settings (recordDefaultsChange)
let defaultsChecked = false;
function checkDefaults() {
  if (defaultsChecked) return;
  defaultsChecked = true;
  const w = recordDefaultsChange({ record: readKey(RECORD_KEY), cap: readKey(CAP_KEY), done: readKey(DEFAULTS_KEY) }, touchPrimary());
  if ("record" in w) writeKey(RECORD_KEY, w.record);
  if ("cap" in w) writeKey(CAP_KEY, w.cap);
  if ("done" in w) writeKey(DEFAULTS_KEY, w.done);
}

export function recordOn(): boolean {
  checkDefaults();
  const v = readKey(RECORD_KEY);
  return v === "1" ? true : v === "0" ? false : recordOnByDefault();
}

export function setRecordOn(on: boolean) {
  checkDefaults();
  writeKey(RECORD_KEY, on === recordOnByDefault() ? null : on ? "1" : "0");
}

export function capMb(): number {
  checkDefaults();
  const n = Number(readKey(CAP_KEY));
  return (CAP_CHOICES_MB as readonly number[]).includes(n) ? n : DEFAULT_CAP_MB;
}

export function setCapMb(mb: number) {
  writeKey(CAP_KEY, mb === DEFAULT_CAP_MB ? null : String(mb));
  void enforceCap();
}

// the two settings, read again when either changes
export function useRecordPrefs(): { on: boolean; capMb: number } {
  useSyncExternalStore(
    (fn) => {
      prefListeners.add(fn);
      return () => prefListeners.delete(fn);
    },
    () => prefVersion
  );
  return { on: recordOn(), capMb: capMb() };
}

// ---- the database --------------------------------------------------------------------------

const DB_NAME = "rc-local-games";
const SESSIONS = "sessions";
const ROUNDS = "rounds";

let dbPromise: Promise<IDBDatabase> | null = null;

function db(): Promise<IDBDatabase> {
  if (!dbPromise)
    dbPromise = new Promise((resolve, reject) => {
      if (typeof indexedDB === "undefined") return reject(new Error("no IndexedDB"));
      const req = indexedDB.open(DB_NAME, 1);
      req.onupgradeneeded = () => {
        const d = req.result;
        if (!d.objectStoreNames.contains(SESSIONS)) d.createObjectStore(SESSIONS, { keyPath: "id" });
        if (!d.objectStoreNames.contains(ROUNDS)) d.createObjectStore(ROUNDS);
      };
      req.onsuccess = () => resolve(req.result);
      req.onerror = () => reject(req.error);
    });
  dbPromise.catch(() => (dbPromise = null));
  return dbPromise;
}

function done(tx: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error);
    tx.onabort = () => reject(tx.error ?? new Error("aborted"));
  });
}

function asked<T>(req: IDBRequest<T>): Promise<T> {
  return new Promise((resolve, reject) => {
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
}

const roundKey = (session: string, serial: number) => session + "/" + serial;

// the writes, one after another (a round, a KEEP and the cap never cross)
let queue: Promise<unknown> = Promise.resolve();
function serial<T>(fn: () => Promise<T>): Promise<T> {
  const next = queue.then(fn, fn);
  queue = next.catch(() => undefined);
  return next;
}

const listeners = new Set<() => void>();
let version = 0;
function bump() {
  version++;
  for (const fn of listeners) fn();
}

// the other pages' writes (made once a page lists or writes; never in tests without a window)
let channel: BroadcastChannel | null | undefined;
function otherPages(): BroadcastChannel | null {
  if (channel !== undefined) return channel;
  channel = typeof window !== "undefined" && typeof BroadcastChannel !== "undefined" ? new BroadcastChannel("rc.localGames") : null;
  channel?.addEventListener("message", bump);
  return channel;
}

function changed() {
  bump();
  otherPages()?.postMessage(version);
}

// the session of the last round recorded in this page load: the cap never deletes it
let current: string | null = null;

export async function listSessions(): Promise<LocalSession[]> {
  const d = await db();
  const all = await asked(d.transaction(SESSIONS).objectStore(SESSIONS).getAll() as IDBRequest<LocalSession[]>);
  return all.sort((a, b) => b.endedAt - a.endedAt);
}

// the round's view file, kept beside its round under the round's key and ".view"; null: none
export async function roundView(session: string, serialNo: number): Promise<ArrayBuffer | null> {
  const d = await db();
  const v = await asked(d.transaction(ROUNDS).objectStore(ROUNDS).get(roundKey(session, serialNo) + ".view"));
  return v instanceof ArrayBuffer ? v : null;
}

export async function roundBytes(session: string, serialNo: number): Promise<ArrayBuffer | null> {
  const d = await db();
  const v = await asked(d.transaction(ROUNDS).objectStore(ROUNDS).get(roundKey(session, serialNo)));
  return v instanceof ArrayBuffer ? v : v instanceof Uint8Array ? (v.buffer.slice(v.byteOffset, v.byteOffset + v.byteLength) as ArrayBuffer) : null;
}

export function setKeep(id: string, keep: boolean): Promise<void> {
  return serial(async () => {
    const d = await db();
    const tx = d.transaction(SESSIONS, "readwrite");
    const store = tx.objectStore(SESSIONS);
    const s = (await asked(store.get(id))) as LocalSession | undefined;
    if (s) store.put({ ...s, keep });
    await done(tx);
    if (!keep) await capNow();
    changed();
  });
}

async function remove(ids: string[]) {
  if (!ids.length) return;
  const d = await db();
  const tx = d.transaction([SESSIONS, ROUNDS], "readwrite");
  for (const id of ids) {
    const s = (await asked(tx.objectStore(SESSIONS).get(id))) as LocalSession | undefined;
    for (const r of s?.rounds ?? []) {
      tx.objectStore(ROUNDS).delete(roundKey(id, r.serial));
      tx.objectStore(ROUNDS).delete(roundKey(id, r.serial) + ".view");
    }
    tx.objectStore(SESSIONS).delete(id);
  }
  await done(tx);
}

export function deleteSession(id: string): Promise<void> {
  return serial(async () => {
    await remove([id]);
    if (current === id) current = null;
    changed();
  });
}

export function deleteAll(): Promise<void> {
  return serial(async () => {
    const d = await db();
    const tx = d.transaction([SESSIONS, ROUNDS], "readwrite");
    tx.objectStore(SESSIONS).clear();
    tx.objectStore(ROUNDS).clear();
    await done(tx);
    current = null;
    changed();
  });
}

async function capNow() {
  const all = await listSessions();
  await remove(overCap(all, capMb() * 1024 * 1024, current));
}

function enforceCap(): Promise<void> {
  return serial(async () => {
    await capNow();
    changed();
  }).catch(() => undefined);
}

function decode(b64: string): Uint8Array<ArrayBuffer> | null {
  try {
    const bin = atob(b64);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  } catch {
    return null;
  }
}

function newId(): string {
  try {
    return crypto.randomUUID();
  } catch {
    return Date.now().toString(36) + Math.random().toString(36).slice(2);
  }
}

// a recorded round into its session, then the cap
export function keepRound(e: RecordRoundEvent, chat: ChatLine[], pageMode: string | null): Promise<void> {
  return serial(async () => {
    const bytes = decode(e.bytes);
    if (!bytes || bytes.length < 8) return;
    const view = e.view ? decode(e.view) : null;
    // signed in: to the platform too, rounds only (and the player's own view, kept only with their setting on)
    saveRound(e, bytes, view);
    const all = await listSessions();
    // a round after a reload of the page starts a session of its own only if it does not continue the last
    const { session, serial: stored, kept } = placeRound(all, e, chat, pageMode, newId);
    if (kept) return;
    const d = await db();
    const tx = d.transaction([SESSIONS, ROUNDS], "readwrite");
    tx.objectStore(ROUNDS).put(bytes.buffer, roundKey(session.id, stored));
    if (view && view.length >= 8) tx.objectStore(ROUNDS).put(view.buffer, roundKey(session.id, stored) + ".view");
    else tx.objectStore(ROUNDS).delete(roundKey(session.id, stored) + ".view");
    tx.objectStore(SESSIONS).put({ ...session, size: sessionSize(session.rounds, session.chat) });
    await done(tx);
    current = session.id;
    await capNow();
    changed();
  });
}

// the sessions on this device, newest first; null while they are read, "failed" without IndexedDB
export function useLocalSessions(): LocalSession[] | null | "failed" {
  const v = useSyncExternalStore(
    (fn) => {
      otherPages();
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    () => version
  );
  const [list, setList] = useState<LocalSession[] | null | "failed">(null);
  useEffect(() => {
    let gone = false;
    listSessions().then(
      (x) => !gone && setList(x),
      () => !gone && setList("failed")
    );
    return () => {
      gone = true;
    };
  }, [v]);
  return list;
}

// how many sessions the device holds, remembered for the home menu's line (it is there from the
// first paint when the device holds some)
export const HAS_GAMES_KEY = "rc.hasRecentGames";

// ---- the recorder --------------------------------------------------------------------------

// the last round that ended while this page recorded: the clip key in the countdown after it means its end
export interface EndedRound {
  unixTime: number;
  start: number; // the round's game times
  end: number;
  at: number; // ms: when it ended
}

let endedRound: EndedRound | null = null;

export function lastEndedRound(): EndedRound | null {
  return endedRound;
}

// the visit to the server: from joining it to leaving it (a reload of the page leaves). A session in the list is one visit
let visit: string | null = null;
let visiting = false;

interface RecorderContext {
  pageMode(): string | null; // the page's mode that put the player in the room (quick, fort, custom), else null
  // the room as the page joined it: its name (the client does not know it) and its address (the
  // desktop's UDP rooms have no signalling URL in the event); null: not known
  room(): { name: string; address: string } | null;
}

// App's part: RECORD_LOCAL to the client, and the client's rounds and public chat into the database
export function useLocalRecorder(aa: Aa | null, ready: boolean, ctx: RecorderContext) {
  const { on } = useRecordPrefs();
  const ctxRef = useRef(ctx);
  ctxRef.current = ctx;

  useEffect(() => {
    if (!aa || !ready) return;
    try {
      if (aa.getConfig("RECORD_LOCAL")) aa.setConfig("RECORD_LOCAL", on ? "1" : "0");
      // the player's own view (camera mode, settings, glances and camera keys) in a view file beside each
      // recorded round: the viewer's PLAYER'S VIEW and a clip's VIEW. Without it a device round had no view at all. The
      // view stays on the device; an upload keeps it private to the player unless they show it
      if (aa.getConfig("RECORD_LOCAL_VIEW")) aa.setConfig("RECORD_LOCAL_VIEW", "1");
    } catch {
      // an older client: nothing records
    }
  }, [aa, ready, on]);

  // the visit is followed with the recording off too: turned on in a game, it records the visit that runs
  useEffect(() => {
    if (!aa || !ready) return;
    const follow = (s: { state?: string } | null) => {
      if (s?.state === "playing") {
        if (!visiting) visit = newId();
        visiting = true;
      } else if (s?.state === "disconnected" || s?.state === "idle" || s?.state === "connecting") visiting = false;
    };
    try {
      follow(aa.getState());
    } catch {
      // not yet: the first state event says it
    }
    return aa.on("state", follow as never);
  }, [aa, ready]);

  useEffect(() => {
    if (!aa || !ready || !on) return;
    // public lines by the round they came in; a round that never comes is dropped with the next one
    const lines = new Map<number, ChatLine[]>();
    let clock = 0;
    // the room of the game that runs: a round the player leaves comes when the page has left the room already
    let lastRoom = ctxRef.current.room();
    const offState = aa.on("state", ((s: { state?: string }) => {
      if (s?.state === "playing") lastRoom = ctxRef.current.room();
    }) as never);
    // which rounds begin a match, from the scores
    const matches = new MatchWatch();
    let matchVisit = visit;
    const scoresNow = () => {
      try {
        return aa.getState().players;
      } catch {
        return [];
      }
    };
    matches.scores(scoresNow(), Date.now());
    const offPlayers = aa.on("players", ((e: { players?: { score?: number | null; teamScore?: number | null }[] }) => {
      if (Array.isArray(e?.players)) matches.scores(e.players, Date.now());
    }) as never);
    const offRounds = aa.on("round", ((e: { state?: string }) => {
      if (e?.state !== "started") {
        matches.scores(scoresNow(), Date.now()); // a short round ends between two `players` events
        return;
      }
      if (matchVisit !== visit) {
        matchVisit = visit;
        matches.reset();
      }
      matches.round(scoresNow(), Date.now());
    }) as never);
    // the page hides or closes with a round running: what there is of it
    const flush = () => {
      if (document.visibilityState === "hidden") aa.recordFlush?.();
    };
    document.addEventListener("visibilitychange", flush);
    const offChat = aa.on("chat", ((raw: ChatEvent & { gameTime?: number; recordRound?: number | null }) => {
      if (!raw || typeof raw.text !== "string" || typeof raw.recordRound !== "number") return;
      const e: ChatEvent = { ...raw, line: decodeGameText(raw.line ?? raw.text), text: decodeGameText(raw.text), name: raw.name === null ? null : decodeGameText(raw.name) };
      const kind = sortChat(e, [], 0).kind;
      // the line with its colour codes (the name in its colours, as the game's chat shows it)
      const line = chatLineOf(kind, { ...raw, text: e.line ?? e.text }, clock++);
      if (!line) return;
      const list = lines.get(line.round) ?? [];
      if (list.length < 2000) list.push(line);
      lines.set(line.round, list);
    }) as never);
    const offRound = aa.on("recordRound", ((e: RecordRoundEvent) => {
      if (!e || typeof e.bytes !== "string" || typeof e.serial !== "number") return;
      const chat = lines.get(e.serial) ?? [];
      if (!e.running) for (const k of [...lines.keys()]) if (k <= e.serial) lines.delete(k);
      // a round held while the page was closed ended before now: the clip key's "end of the round before" is not it
      if (e.ended !== false && !e.held) endedRound = { unixTime: e.unixTime, start: e.start, end: e.end, at: Date.now() };
      const room = ctxRef.current.room() ?? lastRoom;
      const named: RecordRoundEvent = { ...e, server: e.server || room?.name || "", address: e.address || room?.address || "", visit, startsMatch: matches.starts };
      void keepRound(named, chat, ctxRef.current.pageMode()).then(
        () => {
          try {
            window.localStorage.setItem(HAS_GAMES_KEY, "1");
          } catch {
            // the line comes when the page lists the sessions
          }
        },
        (err) => console.info("recent games: round not kept: " + String(err))
      );
    }) as never);
    return () => {
      document.removeEventListener("visibilitychange", flush);
      offState();
      offPlayers();
      offRounds();
      offChat();
      offRound();
    };
  }, [aa, ready, on]);
}
