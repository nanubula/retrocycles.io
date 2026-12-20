// A bug report's body, as the platform takes it: the player's words, the client, where
// the page was, the display, the graphics and HUD settings, the recorder's events and maybe one screenshot. Pure
// (tests/bugRecorder.test.ts): the caller hands in what it read. The lag lens's snapshots (lagLens.ts) come as events.
import type { BugEvent } from "./recorder";
import { oneLine } from "./recorder";
import { isLagEvent, type LagContext } from "./lagLens";

export const TEXT_MAX = 2000;
export const EVENTS_MAX = 5000;
export const SETTINGS_MAX = 200;
export const SCREENSHOT_MAX = 400 * 1024; // decoded bytes
export const BODY_MAX = 1024 * 1024;

export interface BugClient {
  kind: "page" | "desktop";
  build: string;
  release: string | null;
  userAgent: string;
  gpu: string | null;
}

export interface BugContext {
  at: string;
  screen: string;
  room: string | null;
  server: string | null;
  unplanned: boolean;
  // the game the report comes from: its game time, the client's number and player id, the round's stem (no
  // server sends one yet) and the device clock against the game time at recent round starts. The platform does not keep
  // it yet: the lag lens's first event carries the same
  game?: LagContext | null;
}

export interface BugDisplay {
  width: number;
  height: number;
  dpr: number;
  canvasWidth: number;
  canvasHeight: number;
  fullscreen: boolean;
}

export interface BugReportBody {
  text: string;
  client: BugClient;
  context: BugContext;
  display: BugDisplay;
  settings: Record<string, string>;
  events: BugEvent[];
  screenshot: string | null;
}

// the decoded size of a data: URL's base64
export function dataUrlBytes(url: string): number {
  const at = url.indexOf(",");
  const b64 = at < 0 ? "" : url.slice(at + 1);
  const pad = b64.endsWith("==") ? 2 : b64.endsWith("=") ? 1 : 0;
  return Math.floor((b64.length * 3) / 4) - pad;
}

export function screenshotFits(url: string | null): url is string {
  return !!url && url.startsWith("data:image/jpeg;base64,") && dataUrlBytes(url) <= SCREENSHOT_MAX;
}

// engine lines kept elsewhere (the desktop client's own copy) into the page's events: by time, oldest first, the newest
// EVENTS_MAX kept
export function mergeEvents(page: BugEvent[], more: BugEvent[]): BugEvent[] {
  const all = page.concat(more).sort((a, b) => a.t - b.t);
  return all.length > EVENTS_MAX ? all.slice(all.length - EVENTS_MAX) : all;
}

// the body within the contract's limits
export function buildReport(parts: {
  text: string;
  client: BugClient;
  context: BugContext;
  display: BugDisplay;
  settings: Record<string, string>;
  events: BugEvent[];
  screenshot: string | null;
  lag?: BugEvent[]; // the lag lens's events (lagLens.ts ringEvents): after the others, never cut by their limit
}): BugReportBody {
  const settings: Record<string, string> = {};
  for (const [name, value] of Object.entries(parts.settings).slice(0, SETTINGS_MAX)) settings[name] = oneLine(String(value), 200);
  const lag = (parts.lag ?? []).slice(-EVENTS_MAX);
  const keep = EVENTS_MAX - lag.length;
  const events = (keep > 0 ? parts.events.slice(-keep) : [])
    .concat(lag)
    .map((e) => ({ t: Math.round(e.t), k: e.k, m: oneLine(e.m), ...(e.d ? { d: e.d } : {}) }));
  return {
    text: parts.text.trim().slice(0, TEXT_MAX),
    client: { ...parts.client, userAgent: parts.client.userAgent.slice(0, 500) },
    context: parts.context,
    display: parts.display,
    settings,
    events,
    screenshot: screenshotFits(parts.screenshot) ? parts.screenshot : null
  };
}

// over the platform's 1 MB: the oldest of the other events go first, then the screenshot, then the lag lens's events
export function fitBody(body: BugReportBody): BugReportBody {
  let b = body;
  const size = (x: BugReportBody) => new TextEncoder().encode(JSON.stringify(x)).length;
  const lag = b.events.filter(isLagEvent);
  let other = b.events.filter((e) => !isLagEvent(e));
  while (size(b) > BODY_MAX && other.length > 0) {
    other = other.slice(Math.ceil(other.length / 10));
    b = { ...b, events: other.concat(lag) };
  }
  if (size(b) > BODY_MAX) b = { ...b, screenshot: null };
  while (size(b) > BODY_MAX && b.events.length > 0) b = { ...b, events: b.events.slice(Math.ceil(b.events.length / 10)) };
  return b;
}

// "Show what is sent": the report as the player reads it, one line each, the events with their time of day
export function reportText(body: BugReportBody): string {
  const time = (t: number) => new Date(t).toISOString().slice(11, 23);
  const lines = [
    "text: " + (body.text || "-"),
    "client: " + JSON.stringify(body.client),
    "context: " + JSON.stringify(body.context),
    "display: " + JSON.stringify(body.display),
    "settings: " + JSON.stringify(body.settings),
    "screenshot: " + (body.screenshot ? Math.round(dataUrlBytes(body.screenshot) / 1024) + " KB JPEG" : "none"),
    "events: " + body.events.length,
    ...body.events.map((e) => `${time(e.t)} ${e.k} ${e.m}${e.d ? " " + JSON.stringify(e.d) : ""}`)
  ];
  return lines.join("\n");
}
