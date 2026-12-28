// Which client the page runs in, and on the desktop client which part of the in-game interface is the page's
//. In the browser every part is the page's and none of this code path does anything.
import type { Aa, ServerEntry } from "../types";

export type InterfacePart = "menu" | "chat" | "scores" | "hud";

const SETTING: Record<InterfacePart, string> = {
  menu: "INTERFACE_MENU",
  chat: "INTERFACE_CHAT",
  scores: "INTERFACE_SCORES",
  hud: "INTERFACE_HUD"
};

// the desktop client's webview says so before the first script runs (src/tron/gPageHostWin32.cpp)
// the desktop client on macOS (its web view says Macintosh)
export function isMacDesktop(): boolean {
  return isDesktop() && typeof navigator !== "undefined" && /Macintosh|Mac OS X/.test(navigator.userAgent);
}

export function isDesktop(): boolean {
  return typeof window !== "undefined" && !!(window as unknown as { __rcDesktop?: unknown }).__rcDesktop;
}

// ---- what only the host does: the device session, the sign-in's way back, a reload in a running game -----------------
// (src/tron/gBrowserDesktop.cpp). These messages run before the game's boot too, so they have their own listener here.

export interface HostSignInEvent {
  phase: "waiting" | "code" | "timeout" | "cancelled" | "failed";
  code?: string;
  port?: number;
}

interface HostBridge {
  postMessage(message: string): void;
  addEventListener(type: "message", fn: (e: { data: unknown }) => void): void;
}

function hostBridge(): HostBridge {
  return (window as unknown as { chrome: { webview: HostBridge } }).chrome.webview;
}

const hostSend = (...args: unknown[]) => hostBridge().postMessage(JSON.stringify(args));

let sessionAnswer: ((token: string | null) => void) | null = null;
let signInListener: ((event: HostSignInEvent) => void) | null = null;
let hostContext: string | null = null;
let updateStatus: HostUpdateStatus | null = null;
const updateListeners = new Set<(status: HostUpdateStatus) => void>();
let crashCount = 0;
const crashListeners = new Set<(count: number) => void>();
let hostNet: HostNetStatus | null = null;
const netListeners = new Set<(status: HostNetStatus) => void>();
let hostCockpits: HostCockpit[] | null = null;
const cockpitListeners = new Set<(files: HostCockpit[]) => void>();
let hostDisplays: HostDisplay[] | null = null;
const displayListeners = new Set<(displays: HostDisplay[]) => void>();
let clipListener: (() => void) | null = null;
let heldMarksListener: ((msg: unknown) => void) | null = null;
let clipViewerCaps = false;
// each hostBugInfo() waiting for the game's answer: one answer serves all of them
const bugInfoWaiting = new Set<(info: HostBugInfo | null) => void>();
// each hostLagRing() waiting for the game's answer (the lag lens's JSON text)
const lagRingWaiting = new Set<(text: string | null) => void>();
let viewerState: HostViewerState = { shown: false, autoClose: true };
const viewerListeners = new Set<(state: HostViewerState) => void>();

if (isDesktop()) {
  hostBridge().addEventListener("message", (e) => {
    const text = String(e.data);
    const at = text.indexOf("\n");
    const type = at < 0 ? text : text.slice(0, at);
    const json = at < 0 ? "{}" : text.slice(at + 1);
    if (type === "_session") {
      const token = (JSON.parse(json) as { token?: string }).token;
      sessionAnswer?.(token ? token : null);
      sessionAnswer = null;
    } else if (type === "_signin") signInListener?.(JSON.parse(json) as HostSignInEvent);
    else if (type === "_context") hostContext = json;
    else if (type === "_update") {
      updateStatus = JSON.parse(json) as HostUpdateStatus;
      for (const fn of updateListeners) fn(updateStatus);
    } else if (type === "_net") {
      hostNet = JSON.parse(json) as HostNetStatus;
      for (const fn of netListeners) fn(hostNet);
    } else if (type === "_crash") {
      crashCount = Number((JSON.parse(json) as { count?: number }).count) || 0;
      for (const fn of crashListeners) fn(crashCount);
    } else if (type === "_cockpits") {
      const files = (JSON.parse(json) as { files?: HostCockpit[] }).files;
      hostCockpits = Array.isArray(files) ? files : [];
      for (const fn of cockpitListeners) fn(hostCockpits);
    } else if (type === "_displays") {
      const displays = (JSON.parse(json) as { displays?: HostDisplay[] }).displays;
      hostDisplays = Array.isArray(displays) ? displays : [];
      for (const fn of displayListeners) fn(hostDisplays);
    } else if (type === "_clip") clipListener?.();
    else if (type === "_heldMarks") heldMarksListener?.(JSON.parse(json));
    else if (type === "_bugInfo") {
      const info = JSON.parse(json) as HostBugInfo;
      for (const answer of [...bugInfoWaiting]) answer(info);
    } else if (type === "_lagRing") {
      for (const answer of [...lagRingWaiting]) answer(json);
    } else if (type === "_caps") clipViewerCaps = !!(JSON.parse(json) as { clipViewer?: boolean }).clipViewer;
    else if (type === "_viewer") {
      const v = JSON.parse(json) as { shown?: boolean; autoClose?: boolean };
      viewerState = {
        shown: typeof v.shown === "boolean" ? v.shown : viewerState.shown,
        autoClose: typeof v.autoClose === "boolean" ? v.autoClose : viewerState.autoClose
      };
      for (const fn of viewerListeners) fn(viewerState);
    }
  });
}

// ---- clips in a game: a second copy of the game, the clip viewer, plays the real replay
// over the running game. The game's page offers CLIPS in its Esc menu where the game has the viewer (_caps clipViewer:
// Windows); the viewer's page (ClipViewerApp.tsx) is marked by the webview (__rcDesktop.viewer) and is the viewer alone.

export interface HostViewerState {
  shown: boolean; // over the game now
  autoClose: boolean; // the player's choice: it closes when the round ends
}

export function isClipViewer(): boolean {
  return isDesktop() && !!(window as unknown as { __rcDesktop?: { viewer?: boolean } }).__rcDesktop?.viewer;
}

// the game can open the clip viewer (Windows); false elsewhere and before the game said so
export function hostHasClipViewer(): boolean {
  return clipViewerCaps;
}

// CLIPS in the page's own Esc menu: the game opens the viewer (it checks that the player has no live cycle)
export function hostOpenClips(): void {
  if (isDesktop()) hostSend("host_clips");
}

// the viewer's BACK TO GAME and Esc: it hides and gives the game the keys at once
export function hostViewerBack(): void {
  if (isClipViewer()) hostSend("host_viewer_back");
}

// the viewer's auto close switch: the game keeps the choice (CLIP_VIEWER_AUTO_CLOSE)
export function hostViewerAutoClose(on: boolean): void {
  if (isClipViewer()) hostSend("host_viewer_auto", on ? "1" : "0");
}

export function hostViewerState(): HostViewerState {
  return viewerState;
}

export function onHostViewer(fn: (state: HostViewerState) => void): () => void {
  viewerListeners.add(fn);
  return () => viewerListeners.delete(fn);
}

// The clip key in a game (platform/liveClips.ts): the game window has the keys there, so the game takes the key for the
// page (gBrowserDesktop.cpp gDesktopClipKey) and says each press (_clip). The page gives the key while a game it can clip
// plays ("" none: the key is the game's again), and the note of a press as one line in the game's console. With the key,
// what the game keeps of the game for a press while the page is closed (platform/heldModel.ts ClipGame)
export function hostClipKey(key: string, game?: unknown): void {
  if (isDesktop()) hostSend("host_clip_key", key, ...(key && game ? [JSON.stringify(game)] : []));
}

// what the game held while the page was closed in a game (platform/heldGame.ts): the page asks once it listens, the
// game sends it, and the page says the ids it took
export function hostHeldAsk(): void {
  if (isDesktop()) hostSend("host_held");
}

export function hostHeldTaken(ids: string[]): void {
  if (isDesktop() && ids.length) hostSend("host_held_taken", ...ids);
}

export function onHostHeldMarks(fn: ((msg: unknown) => void) | null): void {
  heldMarksListener = fn;
}

export function hostClipNote(text: string): void {
  if (isDesktop()) hostSend("host_clip_note", text);
}

// a line the page says over a game (a friend's message, a refused name) as one line in the game's console: the desktop
// client's chat there is the game's, and the page's own chat is not seen. Control characters become blanks
export function consoleLineOf(text: string): string {
  return text.replace(/[\u0000-\u001f\u007f]+/g, " ").trim();
}

export function hostConsoleNote(text: string): void {
  const line = consoleLineOf(text);
  if (line) hostClipNote(line);
}

export function onHostClip(fn: (() => void) | null): void {
  clipListener = fn;
}

// a 0.4 HUD file COCKPIT_FILE takes (src/tron/cockpit/cCockpit.h): one that comes with the game (builtIn), or one in the cockpit
// folder of the player's data (an import copies the old install's own files there). The game says the list at the page's start,
// and again when the folder has other files: after an import, and after hostCockpitsCheck (the Settings sheet opens).
export interface HostCockpit {
  file: string;
  title: string;
  builtIn: boolean;
}

// A bug report (bugs/BugReport.tsx): the game's recent lines (src/tools/tConsole.h tRecentLines: no player's chat),
// its GPU and its release, asked when the player sends one. null when the game does not answer (an older game) in time
export interface HostBugInfo {
  lines: Array<{ t: number; m: string }>;
  gpu: string | null;
  release: string | null;
  // the refresh rate of the display the window is on (Hz, 0 unknown) and the swap interval in use (null: SDL cannot
  // say); not from an older game
  screen?: { refreshHz: number; swapInterval: number | null };
}

const BUG_INFO_MS = 3000;

export function hostBugInfo(): Promise<HostBugInfo | null> {
  if (!isDesktop()) return Promise.resolve(null);
  return new Promise((resolve) => {
    const answer = (info: HostBugInfo | null) => {
      window.clearTimeout(timer);
      bugInfoWaiting.delete(answer);
      resolve(info);
    };
    const timer = window.setTimeout(() => answer(null), BUG_INFO_MS);
    bugInfoWaiting.add(answer);
    hostSend("host_bug_info");
  });
}

// The lag lens (API.md getLagRing): the game's ring of the own cycle and the snapshots it kept, as JSON text
// (bugs/lagLens.ts parseLagRing reads it). null when the game does not answer (an older game) in time
export function hostLagRing(): Promise<string | null> {
  if (!isDesktop()) return Promise.resolve(null);
  return new Promise((resolve) => {
    const answer = (text: string | null) => {
      window.clearTimeout(timer);
      lagRingWaiting.delete(answer);
      resolve(text);
    };
    const timer = window.setTimeout(() => answer(null), BUG_INFO_MS);
    lagRingWaiting.add(answer);
    hostSend("host_lag_ring");
  });
}

// the game reads the cockpit folder again now (a file put there by hand); the list comes again when it changed
export function hostCockpitsCheck(): void {
  hostSend("host_cockpits_check");
}

// the list as the game said it last; nothing before it said it (and never in the browser)
export function onHostCockpits(fn: (files: HostCockpit[]) => void): () => void {
  cockpitListeners.add(fn);
  if (hostCockpits) fn(hostCockpits);
  return () => cockpitListeners.delete(fn);
}

// a display fullscreen can take (src/render/rSDL3.cpp sr_Displays): its place in SDL's list (ARMAGETRON_DISPLAY_INDEX), its
// name, whether it is the main display and the game's window is on it, the rate it runs at and the rates its modes have at
// its size now (ARMAGETRON_REFRESH_RATE). The game says the list at the page's start, and again when it changes.
export interface HostDisplay {
  index: number;
  name: string;
  main: boolean;
  window: boolean;
  rate: number;
  rates: number[];
}

// the list as the game said it last; nothing before it said it (and never in the browser)
export function onHostDisplays(fn: (displays: HostDisplay[]) => void): () => void {
  displayListeners.add(fn);
  if (hostDisplays) fn(hostDisplays);
  return () => displayListeners.delete(fn);
}

// what the updater says (src/tron/gDesktopUpdate.cpp). It sends this only once the page is up, and again on each change.
export interface HostUpdateStatus {
  managed: boolean;
  release?: string;
  channel?: "stable" | "test";
  // offline: no network connection, the check waits for it (src/tron/gDesktopNet.h)
  phase?: "idle" | "nokeys" | "checking" | "current" | "ready" | "failed" | "offline";
  ready?: number;
  rolledBack?: number;
  error?: string;
  // "update and restart" is possible here (a managed install on Windows or Linux), and the player asked for it
  canRestart?: boolean;
  restarting?: boolean;
  // after "update and restart" from a room, once: the room to go back to ("udp://host:port", "room:<id>",
  // "match:<slug>/<match id>/<active|main|backup>"). The page joins it and says so (hostUpdateRejoinTaken)
  rejoin?: string;
}

export function onHostUpdate(fn: (status: HostUpdateStatus) => void): () => void {
  updateListeners.add(fn);
  if (updateStatus) fn(updateStatus);
  return () => updateListeners.delete(fn);
}

// does the computer have a network connection at all (src/tron/gDesktopNet.h)? The game says it once the page is up, and again at each
// change. online false: no route for any address, so nothing on the internet can answer. online true does not promise the internet: a
// LAN with no internet, a captive portal or a firewall still has a route.
export interface HostNetStatus {
  online: boolean;
  state?: "online" | "offline" | "unknown";
}

export function onHostNet(fn: (status: HostNetStatus) => void): () => void {
  netListeners.add(fn);
  if (hostNet) fn(hostNet);
  return () => netListeners.delete(fn);
}

// the game looks again now (off its frame thread), for a player who chose something that needs the network
export function hostNetCheck(): void {
  hostSend("host_net_check");
}

// the desktop game quits (gBrowserDesktop.cpp host_quit, as Shift+Esc does): Settings' QUIT GAME, Esc on the home screen
export function hostQuit(): void {
  hostSend("host_quit");
}

export function hostUpdateCheck(): void {
  hostSend("host_update_check");
}

// "update and restart": the game downloads and checks the newest release now, and restarts into it when it is ready.
// rejoin: the room the new release goes back to by itself (the formats of HostUpdateStatus.rejoin); empty: the server
// the game connected to last
export function hostUpdateNow(rejoin = ""): void {
  hostSend("host_update_now", rejoin);
}

// the page took the status's rejoin: it goes away, so it is used once
export function hostUpdateRejoinTaken(): void {
  hostSend("host_update_rejoin_taken");
}

// a room refused or removed this client because it needs a newer release (the same test as gDesktopUpdate::TooOldReason)
export function isTooOldReason(reason: string | null | undefined): boolean {
  return !!reason && /needs the newest retrocycles release|release older than this room admits/.test(reason.replace(/0x[0-9a-f]{6}/gi, "").toLowerCase());
}

export function hostUpdateRollbackSeen(): void {
  hostSend("host_update_seen");
}

// the reports of earlier crashes that wait for the player's answer (src/tron/gCrashReport.h). The game says it once the page is up,
// and 0 once the answer came.
export function onHostCrash(fn: (count: number) => void): () => void {
  crashListeners.add(fn);
  fn(crashCount);
  return () => crashListeners.delete(fn);
}

// send them (no sign-in token goes with them), or delete them
export function hostCrashAnswer(send: boolean): void {
  hostSend("host_crash_answer", send ? "send" : "skip");
}

// the device session from the OS password store, or null. In memory only, for this page load.
export function desktopSessionToken(): Promise<string | null> {
  return new Promise((resolve) => {
    sessionAnswer = resolve;
    hostSend("host_session_get");
  });
}

export function keepDesktopSession(token: string): void {
  hostSend("host_session_set", token);
}

export function forgetDesktopSession(): void {
  hostSend("host_session_clear");
}

// the game listens on its loopback port and opens the player's browser on url, whose {port} it fills in
export function hostSignIn(state: string, url: string, fn: (event: HostSignInEvent) => void): void {
  signInListener = fn;
  hostSend("host_signin_start", state, url);
}

export function hostSignInCancel(): void {
  signInListener = null;
  hostSend("host_signin_cancel");
}

// the page's screens listen now: events that waited for them may come
export function hostAppReady(): void {
  hostSend("host_app_ready");
}

// the in-game menu's lanes and words, for the menu the desktop client draws in a game (src/tron/gHudMenu.h). Its font
// has Latin-1 and the Polish letters (src/tron/gHudMenuSort.h gMenuExtraLetters): another letter goes as its plain
// letter, else "?"
const MENU_LETTERS = "\u0104\u0105\u0106\u0107\u0118\u0119\u0141\u0142\u0143\u0144\u015a\u015b\u0179\u017a\u017b\u017c";
export function latin1(text: string): string {
  let out = "";
  for (const ch of text) {
    if (ch.charCodeAt(0) <= 0xff || MENU_LETTERS.includes(ch)) out += ch;
    else {
      const base = ch.normalize("NFD").charAt(0);
      out += base.charCodeAt(0) <= 0xff ? base : "?";
    }
  }
  return out;
}

export function hostMenu(json: string): void {
  const menu = JSON.parse(json) as { words?: Record<string, string> };
  if (menu.words) for (const k of Object.keys(menu.words)) menu.words[k] = latin1(menu.words[k]);
  hostSend("host_menu", JSON.stringify(menu));
}

// Esc out of the part of the page the game's menu opened: that menu again, on the lane it came from
export function hostMenuBack(act: string, id: number): void {
  hostSend("host_menu_back", act, id);
}

// what this page wants back when it reloads in a running game (the webview closes in a classic game)
export function keepHostContext(json: string): void {
  hostSend("host_context", json);
}

export function resumeHostContext(): string | null {
  return hostContext;
}

import type { CommunityServer } from "../../platform/communityList";

// one server of the classic master list, as the desktop client hears it (src/tron/gBrowserDesktop.cpp)
export interface MasterServer {
  name: string;
  host: string;
  port: number;
  players: number;
  maxPlayers: number;
  ping: number; // ms
  reachable: boolean;
  release: string;
  names?: string[]; // its players' names, when it answered the game's poll with them
  ip?: string; // the IP address the game's poll reached (host may be a host name)
  rubber?: number; // CYCLE_RUBBER, when the server answered the poll with it (ours do)
}

// how the game's last ask of the master servers failed: none answered, or one refused this client. The list is then the
// one the game saved.
export type MasterNote = "noAnswer" | "refused";

export function masterNote(value: unknown): MasterNote | null {
  return value === "noAnswer" || value === "refused" ? value : null;
}

// busy: the master server asked or the servers polled still; note: the last ask of the master servers failed
export type MasterListener = (list: MasterServer[], busy: boolean, note: MasterNote | null) => void;

interface MasterHost {
  requestMaster?(f: MasterListener, refresh?: boolean): void;
  // a game that takes a list from the page (gBrowserDesktop.cpp host_master "saved", host_master_list)
  canListMaster?(): boolean;
  showSavedMaster?(f: MasterListener): void;
  listMaster?(f: MasterListener, servers: CommunityServer[]): void;
  // a game that asks one server again (host_master "ping host:port")
  canPingMaster?(): boolean;
  pingMaster?(host: string, port: number): void;
}

const masterHost = (): MasterHost | undefined => (window as unknown as { __rcDesktop?: MasterHost }).__rcDesktop;

// asks the game for the classic list; fn hears it as it fills. The list the game saved comes at once; refresh asks the
// master server again (REFRESH), else it is asked once a run. Not on the browser: nothing happens.
// With fromPlatform (the platform's copy of the masters' list, communityList.ts) and a game that takes it: the saved list
// shows while it comes; a list goes to the game, which shows it and asks those servers itself for this player's ping and
// counts. No list (no answer in time, an error, empty or too old): the game asks the master servers, as without it.
export function requestMasterServers(fn: MasterListener, refresh = false, fromPlatform?: () => Promise<CommunityServer[] | null>): void {
  const host = (window as unknown as { __rcDesktop?: MasterHost }).__rcDesktop;
  if (!fromPlatform || !host?.canListMaster?.() || !host.showSavedMaster || !host.listMaster) {
    host?.requestMaster?.(fn, refresh);
    return;
  }
  host.showSavedMaster(fn);
  void fromPlatform()
    .catch(() => null)
    .then((list) => {
      if (list && list.length) host.listMaster!(fn, list);
      else host.requestMaster?.(fn, refresh);
    });
}

// the platform's list to the game while the Server Browser is open (the quiet poll): false when the game cannot take it
export function listMasterServers(fn: MasterListener, servers: CommunityServer[]): boolean {
  const host = masterHost();
  if (!servers.length || !host?.canListMaster?.() || !host.listMaster) return false;
  host.listMaster(fn, servers);
  return true;
}

// P: the game asks one server of its list again for its whole info (ping, players, name); false when it cannot
export function pingMasterServer(host: string, port: number): boolean {
  const h = masterHost();
  if (!h?.canPingMaster?.() || !h.pingMaster) return false;
  h.pingMaster(host, port);
  return true;
}

// a master list's servers as board entries: UDP only, so not for the browser
export function masterEntries(list: MasterServer[]): ServerEntry[] {
  return list.map((s) => ({
    name: s.name || s.host,
    url: "udp://" + s.host + ":" + s.port,
    description: "",
    // where the game reached it: the board names our rooms by IP address (desktopKeys)
    ...(s.ip && s.ip !== s.host && s.ip !== "0.0.0.0" ? { udpAddress: s.ip + ":" + s.port } : {}),
    lobby: {
      players: s.players,
      maxPlayers: s.maxPlayers,
      ping: s.reachable ? s.ping : undefined,
      release: s.release || undefined,
      rubber: typeof s.rubber === "number" ? s.rubber : undefined,
      official: false,
      browser: false,
      ...(s.names && s.names.length > 0 ? { roster: s.names.map((name) => ({ name })) } : {})
    }
  }));
}

// where the desktop client plays a server: its UDP address when the entry says it, else what its URL gives
// (the game takes udp://host:port, or ws://host:port less one, and refuses the rest)
export function desktopUrl(server: ServerEntry): string {
  const udp = server.lobby?.udpAddress ?? server.udpAddress;
  if (udp) return "udp://" + udp;
  if (server.direct && !/^wss?:/.test(server.direct.key)) return "udp://" + server.direct.key;
  return server.url;
}

export { desktopCanPlay } from "./desktopAddress";

export function partIsPage(aa: Aa | null, part: InterfacePart): boolean {
  if (!aa || !isDesktop()) return true;
  // the desktop client's chat and score table are the game's: drawn in the page's look (2, src/tron/gHudChat.cpp,
  // gHudScores.cpp) or classic (0). The page's own over the game is the browser's only (src/tron/gInterfacePart.h)
  if (part === "chat" || part === "scores") return false;
  return aa.getConfig(SETTING[part])?.value !== "0";
}
