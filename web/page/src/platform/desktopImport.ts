// Settings > IMPORT on the desktop client: the old Armagetron installs the game finds on this computer (0.2.8, 0.2.9,
// 0.4 and their forks), one of them imported, or the import undone at the next start. The game does the work
// (src/tron/gSettingsImport.cpp, the same import as the Classic package's first start and the classic menu); the old
// folders are only read. Messages: host_import_list / _importList, host_import_run <root> / _importDone,
// host_import_undo / _importUndo (src/tron/gBrowserDesktop.cpp).
import { isDesktop } from "../aa/host/interface";

export interface OldInstall {
  root: string; // its folder: sent back to import it
  version: string; // "0.2.8", "0.4", ...
  player: string;
  date: string; // YYYY-MM-DD
}

export interface OldInstalls {
  installs: OldInstall[];
  undo: boolean; // an import can be undone
}

export interface ImportDone {
  ok: boolean; // false: no install at that folder any more
  version: string;
  settings: number;
  keys: number;
  secrets: number; // settings that may hold a password: not imported
  machine: number; // screen and machine settings: not imported
  unknown: number; // settings this game does not have
  copied: number; // the player's own files copied: .cfg files, textures, HUD files and the moviepack's
  cockpits?: number; // the HUD files among them
  moviepack?: number; // the moviepack's files among them
}

interface HostBridge {
  addEventListener(type: "message", fn: (e: { data: unknown }) => void): void;
}

const waiting = new Map<string, Array<(data: unknown) => void>>();

if (isDesktop()) {
  (window as unknown as { chrome: { webview: HostBridge } }).chrome.webview.addEventListener("message", (e) => {
    const text = String(e.data);
    const at = text.indexOf("\n");
    const type = at < 0 ? text : text.slice(0, at);
    if (type !== "_importList" && type !== "_importDone" && type !== "_importUndo") return;
    const data: unknown = JSON.parse(at < 0 ? "{}" : text.slice(at + 1));
    const fns = waiting.get(type) ?? [];
    waiting.delete(type);
    for (const fn of fns) fn(data);
  });
}

function send(...args: unknown[]): void {
  const host = (window as unknown as { __rcDesktop?: { send?(...a: unknown[]): void } }).__rcDesktop;
  host?.send?.(...args);
}

// one request and its answer; a game that does not answer (a build without these messages) gives `none` after 10 s
function ask<T>(answer: string, none: T, ...args: unknown[]): Promise<T> {
  if (!isDesktop()) return Promise.resolve(none);
  return new Promise((resolve) => {
    const late = window.setTimeout(() => resolve(none), 10000);
    const list = waiting.get(answer) ?? [];
    list.push((data) => {
      window.clearTimeout(late);
      resolve(data as T);
    });
    waiting.set(answer, list);
    send(...args);
  });
}

export const findOldInstalls = (): Promise<OldInstalls> => ask<OldInstalls>("_importList", { installs: [], undo: false }, "host_import_list");

export const importOldInstall = (root: string): Promise<ImportDone> =>
  ask<ImportDone>("_importDone", { ok: false, version: "", settings: 0, keys: 0, secrets: 0, machine: 0, unknown: 0, copied: 0 }, "host_import_run", root);

export const undoImportAtNextStart = (): Promise<void> => ask<void>("_importUndo", undefined, "host_import_undo");
