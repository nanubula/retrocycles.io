// The account sync of a registered player's settings: one GET when the game is ready, then
// a debounced PUT when something this device syncs changed. Plain functions over injected parts
// (the platform calls, the game's config API, the page's storage, timers), so the tests drive it
// with mocks; useConfigSync.ts is the hook that wires the real ones. What travels is decided in
// sync.ts (allowlist, blob, hash, merge); here only allowlisted lines reach importConfig.
import { afterImport, buildBlob, hashBlob, keepEngineBlob, keysRemovedBy, mergeBlobs, mergeThree, parseBlob, sharedAfter, SYNCED_PAGE_KEYS, SYNC_STATE_KEY, withListsOf, withLocalLists } from "./sync.ts";

export const PUT_AFTER_MS = 5000;
const KEEPALIVE_MAX_CHARS = 30000; // a keepalive body is capped at 64 KB (and the text may escape)
const REMEMBERED_USERS = 5;

export type Read = { status: "ok"; text: string; version: number } | { status: "forbidden" };
export type Write = { status: "ok"; version: number } | { status: "conflict"; version: number } | { status: "forbidden" };

export interface SyncDeps {
  userId: string;
  get(): Promise<Read>;
  put(text: string, version: number, keepalive: boolean): Promise<Write>;
  exportConfig(): string; // aa.exportConfig()
  importConfig(text: string): boolean; // aa.importConfig(text)
  readPage(key: string): string | null;
  writePage(key: string, value: string | null): void;
  applied?(): void; // something was applied: the Settings sheet reads the values again
  // old settings were imported on this device (the desktop client, IMPORT_KEEP_ON_SYNC in src/tron/gSettingsImport.cpp):
  // the next start keeps its engine settings over the account's and sends them; keptLocal once they are saved
  keepLocal?(): boolean;
  keptLocal?(): void;
  // the account the import belongs to: the one signed in when the sync first saw it (another account on this computer
  // takes its own settings, and the import stays for the first one)
  importUser?(): string | null;
  setImportUser?(id: string | null): void;
  // the account's page values at the first read, applied or not
  accountPage?(page: Record<string, string | null>): void;
  loadState(): string | null;
  saveState(text: string): void;
  setTimer(fn: () => void, ms: number): number;
  clearTimer(id: number): void;
  log(line: string): void;
}

export interface ConfigSync {
  start(): Promise<void>;
  changed(): void; // something may have changed: a PUT in PUT_AFTER_MS unless the blob is the one synced
  flush(leaving?: boolean): Promise<void>; // the PUT now (pagehide: leaving)
  stop(): void;
}

interface Synced {
  v: number; // the account's version last synced
  h: string; // hashBlob of this device's blob then
  t?: string; // that blob, so a later merge knows which side changed a setting (kept for `last` only)
  p?: string; // the blob of a save whose answer has not come (a page that closed): the account may have it
}

// the state: each user's last synced version and hash, and `last`, the user whose settings this
// device holds (the engine and page settings are shared by whoever signs in)
interface State {
  users: Record<string, Synced>;
  last: string | null;
}

function readState(raw: string | null): State {
  const out: State = { users: {}, last: null };
  if (!raw) return out;
  try {
    const data = JSON.parse(raw) as { users?: Record<string, { v?: unknown; h?: unknown; t?: unknown; p?: unknown }>; last?: unknown };
    for (const [id, s] of Object.entries(data?.users ?? {})) {
      if (s && Number.isSafeInteger(s.v) && (s.v as number) >= 0 && typeof s.h === "string") {
        out.users[id] = { v: s.v as number, h: s.h };
        if (typeof s.t === "string") out.users[id].t = s.t;
        if (typeof s.p === "string") out.users[id].p = s.p;
      }
    }
    if (typeof data?.last === "string" && out.users[data.last]) out.last = data.last;
  } catch {
    // unreadable: as never synced
  }
  return out;
}

export function createConfigSync(deps: SyncDeps): ConfigSync {
  let stopped = false;
  let ready = false; // the first GET is done: there is a version to replace
  let timer = 0;
  let busy: Promise<void> | null = null;
  let again = false;
  let againLeaving = false; // a pagehide flush arrived while a save was pending

  // this instance's baseline, in memory: the version it applied or uploaded and the hash of its settings then. The stored
  // record is shared by every tab and account of the browser, so it is read once at start and only written after
  let base: Synced | null = null;
  const state = (): Synced | null => base;
  const remember = (s: Synced) => {
    base = s;
    const all = readState(deps.loadState());
    delete all.users[deps.userId];
    // another account's settings are not left in this browser's storage
    for (const u of Object.values(all.users)) {
      delete u.t;
      delete u.p;
    }
    all.users[deps.userId] = s;
    all.last = deps.userId;
    const ids = Object.keys(all.users).filter((id) => id !== deps.userId);
    for (const id of ids.slice(0, Math.max(0, ids.length + 1 - REMEMBERED_USERS))) delete all.users[id];
    deps.saveState(JSON.stringify(all));
  };

  // the import is this account's to keep: bound to the first account that sees it
  const keeping = (): boolean => {
    if (!deps.keepLocal?.()) {
      if (deps.importUser?.() != null) deps.setImportUser?.(null);
      return false;
    }
    const bound = deps.importUser?.() ?? null;
    if (bound === null) {
      deps.setImportUser?.(deps.userId);
      return true;
    }
    return bound === deps.userId;
  };
  const kept = () => {
    deps.keptLocal?.();
    deps.setImportUser?.(null);
  };

  const pageValues = () => {
    const out: Record<string, string | null> = {};
    for (const k of SYNCED_PAGE_KEYS) out[k] = deps.readPage(k);
    return out;
  };
  const localBlob = () => buildBlob(deps.exportConfig(), pageValues());

  // only allowlisted lines pass parseBlob: nothing else reaches importConfig or the page
  // false when the game did not take the lines: nothing is then recorded as applied
  // replacing: the account's settings take the place of this device's, so a key unbound on the other device is unbound
  // here too (an unknown action clears a key, as browser_user.cfg does). Without it the key stayed bound here, went back
  // to the account with this device's next save, and came back on the device that had unbound it
  function apply(text: string, replacing = false): boolean {
    const parsed = parseBlob(text);
    const removed = replacing ? keysRemovedBy(localBlob(), text).map((sym) => `KEYBOARD ${sym} PLAYER_BIND NONE 1`) : [];
    const lines = [...removed, ...parsed.engineLines];
    if (lines.length) {
      let ok = false;
      try {
        ok = deps.importConfig(lines.join("\n") + "\n");
      } catch (e) {
        deps.log("settings sync: import threw: " + String(e));
      }
      if (!ok) {
        deps.log("settings sync: the game did not take the saved settings");
        return false;
      }
    }
    applyPage(parsed.page);
    return true;
  }

  function applyPage(page: Record<string, string | null>) {
    for (const [key, value] of Object.entries(page)) {
      if (deps.readPage(key) !== value) deps.writePage(key, value);
    }
    deps.applied?.();
  }

  // after an import here: this device's engine settings stay and go to the account, the account's page keys apply. Not
  // saved (a conflict, no network): nothing is sent over the account's settings in this session, the next start tries again
  async function keep(remote: { text: string; version: number }): Promise<void> {
    const blob = keepEngineBlob(localBlob(), remote.text);
    applyPage(parseBlob(blob).page);
    const res = await upload(blob, remote.version, false);
    if (stopped) return;
    if (res?.status !== "ok") {
      deps.log("settings sync: the imported settings are not saved yet");
      return;
    }
    const now = localBlob();
    remember({ v: res.version, h: hashBlob(now), t: now });
    ready = true;
    kept();
  }

  async function upload(text: string, version: number, leaving: boolean): Promise<Write | null> {
    try {
      return await deps.put(text, version, leaving && text.length <= KEEPALIVE_MAX_CHARS);
    } catch (e) {
      deps.log("settings sync: not saved: " + String(e));
      return null;
    }
  }

  // a version conflict: read the account's again, merge, apply the merge here, one retry
  async function resolve(): Promise<void> {
    if (stopped) return;
    let remote: Read;
    try {
      remote = await deps.get();
    } catch (e) {
      deps.log("settings sync: conflict, not read again: " + String(e));
      return;
    }
    if (stopped || remote.status !== "ok") return; // signed out or another account meanwhile: nothing is applied or sent
    // this device's settings as they are now, not as they were when the PUT left (edits made meanwhile stay)
    const was = state()?.t;
    const before = localBlob();
    const merged = was === undefined ? mergeBlobs(before, remote.text) : mergeThree(was, before, remote.text);
    if (!apply(merged, was !== undefined)) {
      ready = false; // nothing is sent over the account's settings until a sign-in applies them
      return;
    }
    const h = hashBlob(merged);
    const res = await upload(merged, remote.version, false);
    if (stopped) return;
    if (res?.status === "ok") {
      remember({ v: res.version, h, t: merged });
      return;
    }
    // kept as it is here (the merge is applied); the next change tries again from the account's version
    deps.log("settings sync: merged, but not saved yet");
    if (was === undefined) remember({ v: remote.version, h: state()?.h ?? "" });
    else {
      const t = sharedAfter(was, afterImport(before, localBlob(), merged), merged, remote.text);
      remember({ v: remote.version, h: hashBlob(t), t });
    }
  }

  async function save(leaving: boolean): Promise<void> {
    const synced = state();
    if (stopped || !ready || !synced) return;
    const blob = localBlob();
    const h = hashBlob(blob);
    if (h === synced.h) {
      if (keeping()) kept(); // an import made while this page ran that changed nothing: the account has it already
      return;
    }
    // a page that closes now never hears the answer: the next one finds this blob on the account and knows it as its own
    remember({ ...synced, p: blob });
    const res = await upload(blob, synced.v, leaving);
    if (stopped || !res || res.status === "forbidden") return;
    if (res.status === "ok") {
      remember({ v: res.version, h, t: blob });
      if (keeping()) kept(); // an import made while this page ran is on the account now
    } else if (!leaving) await resolve();
  }

  function run(leaving: boolean): Promise<void> {
    if (busy) {
      again = true;
      if (leaving) againLeaving = true;
      return busy;
    }
    busy = save(leaving).finally(() => {
      busy = null;
      if (again && !stopped) {
        again = false;
        const leave = againLeaving;
        againLeaving = false;
        void run(leave);
      }
    });
    return busy;
  }

  const api: ConfigSync = {
    async start() {
      let remote: Read;
      try {
        remote = await deps.get();
      } catch (e) {
        deps.log("settings sync: not read: " + String(e));
        return;
      }
      if (stopped || remote.status !== "ok") return;
      if (remote.version > 0) deps.accountPage?.(parseBlob(remote.text).page);
      if (keeping()) {
        await keep(remote);
        return;
      }
      if (remote.version === 0) {
        // nothing saved on the account: this device's settings are uploaded (also a guest just registered)
        ready = true;
        const blob = localBlob();
        const h = hashBlob(blob);
        const res = await upload(blob, 0, false);
        if (stopped) return;
        if (res?.status === "ok") remember({ v: res.version, h, t: blob });
        else if (res?.status === "conflict") {
          remember({ v: 0, h: "" });
          await resolve();
        } else remember({ v: 0, h: "" });
        return;
      }
      const stored = readState(deps.loadState());
      let synced = stored.users[deps.userId] ?? null;
      const mine = stored.last === deps.userId;
      if (mine && synced?.p !== undefined && hashBlob(synced.p) === hashBlob(remote.text)) {
        // the account has what this device sent last (the page closed before the answer)
        synced = { v: remote.version, h: hashBlob(synced.p), t: synced.p };
      }
      if (mine && synced?.t !== undefined && remote.version > synced.v) {
        // saved elsewhere since: what was changed here since the last sync stays and is sent, the rest is the account's
        const before = localBlob();
        const merged = mergeThree(synced.t, before, remote.text);
        if (!apply(merged, true)) return;
        const local = afterImport(before, localBlob(), merged);
        const t = sharedAfter(synced.t, local, merged, remote.text);
        remember({ v: remote.version, h: hashBlob(t), t });
        ready = true;
        if (hashBlob(local) !== hashBlob(t)) api.changed();
        return;
      }
      if (!synced || stored.last !== deps.userId || remote.version > synced.v) {
        // the account's settings win: it is newer than what this device synced, or another account's
        // settings (or none of this one's) are on this device. A device that never synced with the account keeps its
        // profiles and controls besides the account's (merged by id, sync.ts mergeList), and sends them
        const before = localBlob();
        const text = synced ? remote.text : withLocalLists(remote.text, before);
        if (!apply(text, true)) return; // not recorded, not ready to send: the next sign-in tries again
        const local = afterImport(before, localBlob(), mergeThree(before, before, text));
        const t = withListsOf(local, remote.text);
        const h = hashBlob(t);
        remember({ v: remote.version, h, t });
        ready = true;
        if (hashBlob(local) !== h) api.changed();
        return;
      }
      // the account has not moved on since this device synced: edits made here since (signed out, offline)
      // stay and are sent
      const now = localBlob();
      const t = synced.t ?? (hashBlob(now) === synced.h ? now : undefined);
      remember({ v: remote.version, h: synced.h, ...(t === undefined ? {} : { t }) });
      ready = true;
      if (hashBlob(now) !== synced.h) api.changed();
    },
    changed() {
      if (stopped || !ready) return;
      deps.clearTimer(timer);
      timer = deps.setTimer(() => {
        timer = 0;
        void run(false);
      }, PUT_AFTER_MS);
    },
    async flush(leaving = false) {
      deps.clearTimer(timer);
      timer = 0;
      await run(leaving);
    },
    stop() {
      stopped = true;
      deps.clearTimer(timer);
      timer = 0;
    }
  };
  return api;
}

export { SYNC_STATE_KEY };
