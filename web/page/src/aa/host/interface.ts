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
    }
  });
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

// what this page wants back when it reloads in a running game (the webview closes in a classic game)
export function keepHostContext(json: string): void {
  hostSend("host_context", json);
}

export function resumeHostContext(): string | null {
  return hostContext;
}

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
}

// asks the game for the classic list; fn hears it as it fills (busy: the master server asked or the servers polled
// still). The list the game saved comes at once; refresh asks the master server again (REFRESH), else it is asked once a
// run. Not on the browser: nothing happens.
export function requestMasterServers(fn: (list: MasterServer[], busy: boolean) => void, refresh = false): void {
  const host = (window as unknown as { __rcDesktop?: { requestMaster?(f: typeof fn, refresh?: boolean): void } }).__rcDesktop;
  host?.requestMaster?.(fn, refresh);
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
  const value = aa.getConfig(SETTING[part])?.value;
  // INTERFACE_CHAT 2: the game draws the chat lines in the page's look (src/tron/gHudChat.cpp) and types in its own
  // chat line, so the chat is not the page's
  if (part === "chat") return value !== "0" && value !== "2";
  // INTERFACE_SCORES 2: the game draws the score table in the page's look (src/tron/gHudScores.cpp)
  if (part === "scores") return value !== "0" && value !== "2";
  return value !== "0";
}
