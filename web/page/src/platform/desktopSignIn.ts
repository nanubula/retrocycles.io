// Desktop sign-in (platform README "Desktop client"), both ends of it.
//
// In the desktop client: the game listens on a loopback port for five minutes (src/tron/gDesktopSignIn.h) and opens the player's own
// browser on this page, with a state and a PKCE challenge made here. What comes back is a short one-time code, which the page trades
// with its verifier for a device session. The session goes to the OS password store through the game, and into this load's memory.
//
// In the player's browser: the same page, opened with #desktop-signin. The player signs in as usual and confirms; the page asks the
// platform for the code and goes to the loopback port. Nothing here is kept or logged.
//
// The fallback, for a browser that cannot come back through the port or that runs on another machine: the client shows a six-letter code
// and polls; the player opens <site>/#device, signs in and types it. The site never takes a code from the address, so a stranger's link
// cannot fill one in.
import {
  PlatformError,
  setBearer,
  createDesktopCode,
  desktopPasswordSignIn as signInWithPassword,
  desktopRegister,
  exchangeDesktopCode,
  pollDesktopDevice,
  startDesktopDevice,
  type RegisterBody,
} from "./client";
import { hostSignIn, hostSignInCancel, keepDesktopSession, type HostSignInEvent } from "../aa/host/interface";
import type { PlatformUser } from "./types";

function randomText(bytes: number): string {
  const raw = new Uint8Array(bytes);
  crypto.getRandomValues(raw);
  return base64Url(raw);
}

function base64Url(raw: Uint8Array): string {
  let s = "";
  for (const b of raw) s += String.fromCharCode(b);
  return btoa(s).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

export class DesktopSignInStopped extends Error {
  constructor(readonly why: "timeout" | "cancelled" | "failed" | "denied" | "switched") {
    super("desktop sign-in: " + why);
    this.name = "DesktopSignInStopped";
  }
}

let stopBrowserWait: (() => void) | null = null;

// the player gave up on the browser and wants the code: the port closes, the waiting sign-in ends quietly
export function stopBrowserSignIn(): void {
  stopBrowserWait?.();
  stopBrowserWait = null;
  hostSignInCancel();
}

// from the desktop client: resolves with the signed-in user once the browser came back, with the session kept
export async function desktopSignIn(apiUrl: string, siteUrl: string): Promise<PlatformUser> {
  const verifier = randomText(32);
  const state = randomText(16);
  const challenge = base64Url(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(verifier))));
  const url = siteUrl.replace(/\/+$/, "") + "/#desktop-signin&port={port}&state=" + state + "&challenge=" + challenge;
  const back = await new Promise<HostSignInEvent>((resolve, reject) => {
    stopBrowserWait = () => reject(new DesktopSignInStopped("switched"));
    hostSignIn(state, url, (event) => {
      if (event.phase === "code") resolve(event);
      else if (event.phase !== "waiting") reject(new DesktopSignInStopped(event.phase));
    });
  });
  const session = await exchangeDesktopCode(apiUrl, back.code!, verifier, back.port!);
  setBearer(session.sessionToken);
  keepDesktopSession(session.sessionToken);
  return session.me;
}

// email or handle and password, typed in the client: the same device session, kept the same way
export async function desktopPasswordSignIn(apiUrl: string, login: string, password: string): Promise<PlatformUser> {
  return keep(await signInWithPassword(apiUrl, login, password));
}

export async function desktopSignUp(apiUrl: string, body: Omit<RegisterBody, "sharedComputer">): Promise<PlatformUser> {
  return keep(await desktopRegister(apiUrl, body));
}

function keep(session: { sessionToken: string; me: PlatformUser }): PlatformUser {
  setBearer(session.sessionToken);
  keepDesktopSession(session.sessionToken);
  return session.me;
}

function wait(ms: number, signal: AbortSignal): Promise<void> {
  return new Promise((resolve, reject) => {
    if (signal.aborted) return reject(new DesktopSignInStopped("cancelled"));
    const stop = () => {
      window.clearTimeout(timer);
      reject(new DesktopSignInStopped("cancelled"));
    };
    // (the listener goes with the wait: one poll after another added one each to the same signal)
    const timer = window.setTimeout(() => {
      signal.removeEventListener("abort", stop);
      resolve();
    }, ms);
    signal.addEventListener("abort", stop, { once: true });
  });
}

// the fallback, from the desktop client: shows the code through onCode, polls at the platform's pace until it is allowed, refused or too old
export async function desktopDeviceSignIn(apiUrl: string, onCode: (userCode: string) => void, signal: AbortSignal): Promise<PlatformUser> {
  const device = await startDesktopDevice(apiUrl);
  onCode(device.userCode);
  let interval = device.interval;
  for (;;) {
    await wait(interval * 1000, signal);
    if (Date.now() / 1000 > device.expiresAt + 2 * interval) throw new DesktopSignInStopped("timeout");
    try {
      const session = await pollDesktopDevice(apiUrl, device.deviceCode);
      setBearer(session.sessionToken);
      keepDesktopSession(session.sessionToken);
      return session.me;
    } catch (e) {
      if (!(e instanceof PlatformError)) continue; // the network: the next poll tries again, the time limit stands
      if (e.code === "authorization_pending") continue;
      if (e.code === "slow_down") {
        interval += 5;
        continue;
      }
      if (e.code === "access_denied") throw new DesktopSignInStopped("denied");
      if (e.code === "code_expired") throw new DesktopSignInStopped("timeout");
      if (e.status === 429 || e.status >= 500) continue;
      throw new DesktopSignInStopped("failed");
    }
  }
}

// ---- the player's browser ----------------------------------------------------------------------------------------

export interface DesktopReturn {
  port: number;
  state: string;
  challenge: string;
  until: number; // ms, Date.now(): the game stops listening
}

// five minutes, as the game listens; the page cannot know how much of it passed before it loaded
const RETURN_MS = 300_000;

function readReturn(): DesktopReturn | null {
  const hash = location.hash;
  if (!hash.startsWith("#desktop-signin&")) return null;
  const q = new URLSearchParams(hash.slice(1));
  const port = Number(q.get("port"));
  const state = q.get("state") ?? "";
  const challenge = q.get("challenge") ?? "";
  // off the address, so it is not in a copied link
  history.replaceState(null, "", location.pathname + location.search);
  if (!Number.isInteger(port) || port < 1024 || port > 65535 || !/^[\w-]{16,64}$/.test(state) || !/^[\w-]{43}$/.test(challenge)) return null;
  return { port, state, challenge, until: Date.now() + RETURN_MS };
}

// read once, when this module loads: before the router or anyone else looks at the address
export const DESKTOP_RETURN: DesktopReturn | null = readReturn();

// only ever this machine's loopback address, on a port checked above
function loopback(ret: DesktopReturn, query: string): string {
  return "http://127.0.0.1:" + ret.port + "/callback?" + query + "&state=" + encodeURIComponent(ret.state);
}

export async function returnToGame(apiUrl: string, ret: DesktopReturn): Promise<void> {
  const { code } = await createDesktopCode(apiUrl, ret.port, ret.challenge);
  location.assign(loopback(ret, "code=" + encodeURIComponent(code)));
}

export function cancelReturn(ret: DesktopReturn): void {
  location.assign(loopback(ret, "error=cancelled"));
}

// the site opened with #device: the form for a code the game shows. Only the page's own mark: never a code in the address.
function readDevicePage(): boolean {
  if (location.hash !== "#device") return false;
  history.replaceState(null, "", location.pathname + location.search);
  return true;
}

export const DESKTOP_DEVICE_PAGE: boolean = readDevicePage();
