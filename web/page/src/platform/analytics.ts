// First-party usage events for the platform's funnel numbers (platform-contract/README.md,
// "Analytics events"). Tiny on purpose: a queue, a batch every 10 s, the rest
// by navigator.sendBeacon when the page is hidden or closed. It never blocks play and never
// retries: a failed send is dropped silently.
//
// - Only with a platform whose `features.analytics` is on. Community mode (no platform.json,
//   an unreachable platform, the feature off) sends nothing: events made before the platform
//   answered are dropped with the queue. A browser with Global Privacy Control sends nothing.
//   Where the platform says consent is needed (config googleAnalytics.consentRequired: the EEA,
//   the UK, Switzerland, or a country it cannot tell), nothing is sent until the cookie banner's
//   Accept (googleTag.ts): the events wait in the queue meanwhile, Decline drops them. The X
//   embed and Discord never show the banner, so there such visitors send nothing. The desktop
//   client asks the same question without Google (googleTag.ts desktopAsks).
//   Settings' USAGE STATISTICS switch (PLAYER tab) is the same stored choice: off, nothing is sent,
//   as with Global Privacy Control (usageOn).
// - The page session id is random per page load and lives only in this module's memory (no
//   storage, no cookie). The user is the platform's session cookie, never named in the body.
// - An automated browser (navigator.webdriver: Playwright, Selenium, headless checks) sends
//   nothing either, so test runs do not count as players; `?analytics=debug` still logs there.
// - Props are the contract's: codes, numbers and booleans only. Never a name, a reason as the
//   client words it, a URL beyond an origin, a token or a credential.
// - `?analytics=debug` logs every batch to the console ("analytics: {...}") instead of sending
//   it; `<html data-analytics>` says pending/on/debug/off.
import type { SaveTrigger } from "./savePrompt";
import { platformSession, platformState, setPageLoad } from "./session";
import { bearerHeaders, hasBearer } from "./client";
import { DISCORD, EMBED, publicPath } from "../links";
import { cookieChoice, gaEvent, onCookieChoice, type CookieChoice } from "../googleTag";
import { type ErrorWhere, browserNotice, whereOfFile, whereOfStack } from "./errorWhere";
import { isDesktop, onHostUpdate } from "../aa/host/interface";
import { releaseNumber } from "../desktopVersion";

export type EventName =
  | "page_view"
  | "play_pressed"
  | "bundle_loaded"
  | "scene_ready"
  | "quickplay_result"
  | "connect_stage"
  | "first_turn"
  | "claim_started"
  | "claim_done"
  | "save_prompt"
  | "save_pressed"
  | "session_end"
  | "first_action"
  | "region_latency"
  | "play_stats"
  | "move_result"
  | "move_offer"
  | "room_joined"
  | "link_copied"
  | "clip_saved"
  | "clip_shared"
  | "replay_watched"
  | "tournament_signup"
  | "full_game_opened"
  | "client_error";

export type Props = Record<string, string | number | boolean | null | undefined>;

interface QueuedEvent {
  seq: number;
  name: EventName;
  t: number;
  props: Record<string, string | number | boolean>;
}

const FLUSH_MS = 10000;
const MAX_BATCH = 50; // the platform's limit
const MAX_QUEUE = 500; // while the platform has not answered yet: later events are dropped

type Mode = "pending" | "on" | "debug" | "off";

let mode: Mode = "pending";
let debug = false;
let seq = 0;
let queue: QueuedEvent[] = [];
let timer = 0;
let started = false;

// the page session: 128 random bits, base64url, this page load only
const page = (() => {
  const bytes = new Uint8Array(16);
  crypto.getRandomValues(bytes);
  return btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
})();

function setMode(next: Mode) {
  mode = next;
  document.documentElement.dataset.analytics = next;
}

function clean(props: Props | undefined): Record<string, string | number | boolean> {
  const out: Record<string, string | number | boolean> = {};
  if (!props) return out;
  for (const [key, value] of Object.entries(props)) {
    if (value === null || value === undefined) continue;
    out[key] = typeof value === "number" ? Math.max(0, Math.round(value)) : value;
  }
  return out;
}

// queue one event; nothing happens (and nothing is kept) once analytics are off
export function track(name: EventName, props?: Props) {
  // Google Analytics' copy of the few it has (googleTag.ts), whatever this module's mode
  gaEvent(name, props);
  if (mode === "off") return;
  if (queue.length >= MAX_QUEUE) return;
  queue.push({ seq: ++seq, name, t: Date.now(), props: clean(props) });
  schedule();
}

// milliseconds since the page's navigation start (the click on the link)
export function sinceNavigation(): number {
  return Math.round(performance.now());
}

function schedule() {
  if ((mode !== "on" && mode !== "debug") || timer || !queue.length) return;
  timer = window.setTimeout(() => {
    timer = 0;
    flush(false);
  }, FLUSH_MS);
}

// send what is queued: fetch (keepalive) normally, sendBeacon when the page is going away
export function flush(leaving: boolean) {
  if (mode !== "on" && mode !== "debug") return;
  if (timer) {
    window.clearTimeout(timer);
    timer = 0;
  }
  const platform = platformState();
  while (queue.length) {
    const events = queue.splice(0, MAX_BATCH);
    const body = JSON.stringify({ page, events });
    if (mode === "debug" || platform.mode !== "platform") {
      if (mode === "debug") console.info("analytics: " + body);
      continue;
    }
    const url = platform.apiUrl + "/v1/events";
    try {
      // text/plain: a CORS "simple" request (no preflight) that a beacon can send too; the
      // platform checks the Origin instead of a CSRF header (the contract). A bearer session (the
      // desktop client's page, a Discord Activity) has no cookie of ours: its events name the user
      // only with the Authorization header, which a beacon cannot send (keepalive fetch instead)
      if (leaving && !hasBearer() && typeof navigator.sendBeacon === "function" && navigator.sendBeacon(url, body)) continue;
      void fetch(url, {
        method: "POST",
        body,
        credentials: "include",
        keepalive: true,
        cache: "no-store",
        headers: { "Content-Type": "text/plain;charset=UTF-8", ...bearerHeaders() }
      }).catch(() => {});
    } catch {
      // dropped: analytics never cost the player anything
    }
  }
}

// ---- what the page reports about itself --------------------------------------------------

// a browser driven by automation (WebDriver, Playwright, Puppeteer): a test run, not a player
export function automated(): boolean {
  return navigator.webdriver === true;
}

export function deviceClass(): "phone" | "tablet" | "desktop" {
  const coarse = window.matchMedia?.("(pointer: coarse)").matches ?? false;
  const shortest = Math.min(window.screen?.width || window.innerWidth, window.screen?.height || window.innerHeight);
  if (!coarse) return "desktop";
  return shortest < 600 ? "phone" : "tablet";
}

// the family only, from the user agent (which is not sent)
function browserFamily(): "chrome" | "firefox" | "safari" | "edge" | "other" {
  const ua = navigator.userAgent;
  if (/Edg(e|A|iOS)?\//.test(ua)) return "edge";
  if (/Firefox\/|FxiOS\//.test(ua)) return "firefox";
  if (/Chrome\/|CriOS\/|Chromium\//.test(ua)) return "chrome";
  if (/Safari\//.test(ua)) return "safari";
  return "other";
}

// the campaign code of `?c=`, else of `?ref=` (the tag a directory's own link carries), when it is one
// (the contract's pattern), else nothing
export function campaign(search = location.search): string | undefined {
  const query = new URLSearchParams(search);
  const c = query.get("c") ?? query.get("ref");
  const code = c ? c.trim().toLowerCase() : "";
  return /^[a-z0-9_-]{1,32}$/.test(code) ? code : undefined;
}

// the link id of `?l=` beside a campaign code (a creator's link forwards with both), else nothing
// (a clip's link: c=clip and the clip's number, desktopLinksModel.ts clipUrlOf)
export function link(search = location.search): string | undefined {
  const l = (new URLSearchParams(search).get("l") ?? "").trim().toLowerCase();
  return campaign(search) && /^[a-z0-9_-]{1,32}$/.test(l) ? l : undefined;
}

// the link's utm_source / utm_medium / utm_campaign (a post, an ad, a newsletter) and utm_content /
// utm_term (which post or creative, a search keyword), lower case with blanks as "-", each only when
// it is then a plain code (the contract's pattern): an address, a path or anything else stays out
function utm(): { utmSource?: string; utmMedium?: string; utmCampaign?: string; utmContent?: string; utmTerm?: string } {
  const query = new URLSearchParams(location.search);
  const code = (name: string) => {
    const v = (query.get(name) ?? "").trim().toLowerCase().replace(/\s+/g, "-");
    return /^[a-z0-9][a-z0-9._-]{0,63}$/.test(v) ? v : undefined;
  };
  return {
    utmSource: code("utm_source"),
    utmMedium: code("utm_medium"),
    utmCampaign: code("utm_campaign"),
    utmContent: code("utm_content"),
    utmTerm: code("utm_term")
  };
}

// the path the page loaded at (/, /play/, /2/, /tournaments/<slug>): the landing page, lower case, only
// when it is a plain path (the contract's pattern); never the query, the fragment or a team link's token
function landingPath(): string | undefined {
  const path = publicPath().toLowerCase();
  return /^(?!.*(\.\.|\/\/))\/[a-z0-9/._-]{0,63}$/.test(path) ? path : undefined;
}

// the referring site's origin, only when it is another site
function referrer(): string | undefined {
  try {
    if (!document.referrer) return undefined;
    const url = new URL(document.referrer);
    if (url.origin === location.origin) return undefined;
    const origin = (url.protocol + "//" + url.host).toLowerCase();
    return /^https?:\/\/[a-z0-9.-]{1,100}(:[0-9]{1,5})?$/.test(origin) ? origin : undefined;
  } catch {
    return undefined;
  }
}

// ---- the session: matches and rounds for session_end -------------------------------------
// matches: games joined (the contract's meaning: a session reaching `playing` or `local`,
// counted once per session by App.tsx); rounds: the API's `round` events with state
// "started" (a round coming into play on this client, the joined one included), the one
// definition the XP line uses too. Matches as the platform scores them (match_ended) are
// the platform's; the page sees them as `/v1/me` progression.lastMatch.

let matches = 0;
let rounds = 0;
let endSent = false;

export function countMatch() {
  matches++;
}

export function countRound() {
  rounds++;
}

// whether hiding the page ends the session (session_end, the game's play_stats): always in a browser (a hidden tab may
// never come back); not in the desktop client while a game runs, since it hides its page in every game and the player
// plays on. The desktop client's real end is the page's pagehide
export function hideEndsSession(desktop: boolean, playing: boolean): boolean {
  return !desktop || !playing;
}

// a game of this page runs: a network game (play_stats) or the screen in a game (App.tsx's names, Training too)
function playingNow(): boolean {
  return game !== null || screen === "local_game" || screen.startsWith("game");
}

function sessionEnd() {
  if (endSent) return;
  endSent = true;
  endGame(true); // the running game's ping so far goes with the last batch
  const now = performance.now();
  track("session_end", {
    ms: sinceNavigation(),
    matches,
    rounds,
    screen,
    screenMs: now - screenAt,
    last: last ?? undefined,
    lastMs: last ? now - lastAt : undefined,
    actions
  });
  flush(true);
}

// ---- where the page was and what was last pressed, for session_end ----------------------------
// screen: the page's view as App.tsx names it (home, servers, game, game_menu, profile, ...),
// set on every change. last: the last control pressed, "<screen>:<control>", where the control
// is its data-track, else its first class name (the page's own words, never its text: a row's
// text can be a server's or a player's name), or a code App.tsx notes for what keys do. Both
// stay in memory and only go out with session_end. The first press of the page load goes out
// at once as first_action (what a visitor tries first: Training, Quick Play, the Server Browser).

const CODE = /^[a-z0-9_.:-]{1,64}$/;
let screen = "loading";
let screenAt = 0;
let last: string | null = null;
let lastAt = 0;
let actions = 0;
let firstNoted = false;

export function setScreen(next: string) {
  if (next === screen || !CODE.test(next)) return;
  screen = next;
  screenAt = performance.now();
}

// something the player did, in the screen it was done in
export function noteAction(control: string) {
  const code = (screen + ":" + control).toLowerCase();
  if (!CODE.test(code)) return;
  last = code;
  lastAt = performance.now();
  actions++;
  // the first press, once its own handlers have noted theirs too (a menu tile's click notes its
  // class name first, then App.tsx the mode it picked): that press's last, most specific code.
  // The cookie banner's buttons answer a question rather than choose something: not counted
  if (!firstNoted && !/^[^:]*:ck-/.test(code)) {
    firstNoted = true;
    const at = sinceNavigation();
    window.setTimeout(() => track("first_action", { control: last ?? code, ms: at }), 0);
  }
}

const PRESSABLE = "[data-track],button,a[href],[role=button],[role=option],[role=tab],[role=switch],[role=menuitem],input,select,textarea,label";

function onPress(e: Event) {
  const target = e.target instanceof Element ? e.target.closest(PRESSABLE) : null;
  if (!target) return;
  const control = target.getAttribute("data-track") || target.classList.item(0) || target.tagName.toLowerCase();
  noteAction(control);
}

// ---- play_stats: one network game's ping, as the page measured it ----------------
// App.tsx starts a game when a connect attempt reaches `playing`, samples getState().ping
// every few seconds while it runs, and ends it at `disconnected` (a leave, a lost
// connection). Hiding the page ends it too (the last batch may be the page's last word); a
// game still running when the page shows again goes on as a new part of the same attempt.
// Not in the desktop client, which hides its page in every game (hideEndsSession).

const MAX_PING_SAMPLES = 3600;

interface GameStats {
  attempt: number;
  region?: string; // the room's region from the Quick Play answer; none for the server browser
  startedAt: number;
  pings: number[];
  fps: number[]; // the client's frame rate at the same readings
}

let game: GameStats | null = null;
let resumable: { attempt: number; region?: string } | null = null;

export function startGame(attempt: number, region?: string | null) {
  endGame(false);
  game = { attempt, region: region && /^[a-z0-9_-]{1,32}$/.test(region) ? region : undefined, startedAt: performance.now(), pings: [], fps: [] };
}

// one reading of the client's ping (ms; null when it has none yet) and frame rate (getState().fps)
export function sampleGame(ping: number | null | undefined, fps?: number | null) {
  if (!game) return;
  if (fps !== null && fps !== undefined && Number.isFinite(fps) && fps > 0 && game.fps.length < MAX_PING_SAMPLES) game.fps.push(Math.min(1000, fps));
  if (ping === null || ping === undefined || !Number.isFinite(ping) || ping < 0) return;
  if (game.pings.length < MAX_PING_SAMPLES) game.pings.push(Math.min(60000, ping));
}

// nearest rank of a sorted list
function rank(sorted: number[], p: number): number {
  return sorted[Math.min(sorted.length - 1, Math.max(0, Math.ceil(p * sorted.length) - 1))];
}

// the game is over (or the page is hidden: `hidden`, it may go on when the page shows again)
export function endGame(hidden = false) {
  const g = game;
  game = null;
  resumable = hidden && g ? { attempt: g.attempt, region: g.region } : null;
  if (!g || !g.pings.length) return;
  const sorted = [...g.pings].sort((a, b) => a - b);
  const fps = [...g.fps].sort((a, b) => a - b);
  track("play_stats", {
    attempt: g.attempt,
    region: g.region,
    pingMedian: rank(sorted, 0.5),
    pingP90: rank(sorted, 0.9),
    seconds: Math.min(86400, (performance.now() - g.startedAt) / 1000),
    // the frame rate the game ran at: its median and its slowest 5 % (stutter)
    fpsMedian: fps.length ? Math.round(rank(fps, 0.5)) : undefined,
    fpsP5: fps.length ? Math.round(rank(fps, 0.05)) : undefined
  });
}

// ---- client_error: what broke, never the message (no free text leaves the page) ----------------
// A lost WebGL context, a wasm abort (out of memory or another), an uncaught script error or
// promise rejection from the page's own files. At most a few per page load. A script error or a
// rejection says which of our files it came from (where: errorWhere.ts), a fixed code. client_exit: the game
// client ended a session by itself, or a tournament match's join failed, with the failed stage's code (reason)

export type ClientErrorKind = "webgl_lost" | "out_of_memory" | "wasm_abort" | "script" | "promise" | "client_exit";
const MAX_ERRORS = 5;
let errorsSent = 0;

export function clientError(kind: ClientErrorKind, where?: ErrorWhere, reason?: Reason) {
  if (errorsSent >= MAX_ERRORS) return;
  errorsSent++;
  track("client_error", { kind, ms: sinceNavigation(), where, reason });
}

export function watchErrors(canvas: HTMLCanvasElement | null) {
  canvas?.addEventListener("webglcontextlost", () => clientError("webgl_lost"));
  // only the page's own scripts: an extension's or a Google tag's errors are not ours
  window.addEventListener("error", (e) => {
    if (e.target !== window || browserNotice(e.message)) return;
    const where = whereOfFile(e.filename, location.origin);
    if (where) clientError("script", where);
  });
  window.addEventListener("unhandledrejection", (e) => {
    const reason: unknown = e.reason;
    const where = whereOfStack(reason instanceof Error ? reason.stack : undefined, location.origin);
    if (where) clientError("promise", where);
  });
}

function resumeGame() {
  if (!resumable || game) return;
  const { attempt, region } = resumable;
  resumable = null;
  startGame(attempt, region);
}

// once per page load, as early as possible: the page_view, then the platform decides
export function startAnalytics() {
  if (started) return;
  started = true;
  const asked = new URLSearchParams(location.search).get("analytics");
  debug = asked === "debug";
  const gpc = (navigator as Navigator & { globalPrivacyControl?: boolean }).globalPrivacyControl === true;
  // embed: the page in a social post's frame (links.ts), so the platform can tell the X embed from the page itself
  // desktop: the page inside the desktop client (its webview), so the platform does not count it as a browser's visit
  const desktop = isDesktop();
  const view: Props = { campaign: campaign(), link: link(), referrer: referrer(), ...utm(), path: landingPath(), device: deviceClass(), browser: browserFamily(), ...(DISCORD ? { discord: true } : EMBED ? { embed: true } : {}), ...(desktop ? { desktop: true } : {}) };
  // the platform's copy of this load: its first call carries the page session and the
  // page_view, so a load whose events never arrive (a blocker, Global Privacy Control, the cookie
  // question not accepted) still counts. Not for test runs, nor in debug (logged instead)
  const automatedRun = automated();
  if (debug) console.info("analytics: page load " + JSON.stringify({ page, view: clean(view), gpc }));
  // not in the desktop client: whether it is an official build is known only later (officialBuild), and its page_view
  // event counts the load
  else if (!automatedRun && !desktop) setPageLoad({ page, view: JSON.stringify(clean(view)), gpc });
  if (gpc || (automatedRun && !debug)) {
    setMode("off");
    return;
  }
  setMode("pending");
  track("page_view", view);

  // hidden: the last batch goes now (a phone may never come back to the tab); the
  // session's numbers so far go with it, again at every hide (the platform keeps the last).
  // The desktop client hides its page in every game: that hide only sends what is queued (hideEndsSession)
  document.addEventListener("visibilitychange", () => {
    if (document.visibilityState === "hidden") {
      if (hideEndsSession(desktop, playingNow())) sessionEnd();
      else flush(true);
    } else {
      endSent = false;
      resumeGame();
    }
  });
  window.addEventListener("pagehide", sessionEnd);
  // capture: before the control's own handler, which may note something more exact
  document.addEventListener("click", onPress, true);

  Promise.all([platformSession(), officialBuild()]).then(([state, official]) => {
    const on = official && state.mode === "platform" && state.config.features.analytics === true;
    if (!on) {
      queue = [];
      setMode("off");
      return;
    }
    const required = state.config.googleAnalytics?.consentRequired === true;
    // the banner's answer and Settings' USAGE STATISTICS switch are one choice (usageOn)
    const apply = (choice: CookieChoice | null) => {
      if (usageOn(required, choice)) {
        setMode(debug ? "debug" : "on");
        schedule();
      } else if (choice === null) setMode("pending");
      else {
        queue = [];
        setMode("off");
      }
    };
    apply(cookieChoice());
    onCookieChoice(apply);
  });
}

// Official builds only: a desktop client built from source or by a fork sends no usage events. An official release is
// installed from a release package, which the updater manages (release.txt beside the game, src/tron/gDesktopUpdate.cpp
// gDesktopUpdateStart; the same test makes the game send crash reports only from a release): its status says managed and
// a release desktop.N. A browser's page sends to the platform it was set up with, which takes events only from its own
// origins (the contract), so a copy of the page elsewhere sends nothing to ours.
export function officialDesktop(status: { managed?: boolean; release?: string } | null): boolean {
  return !!status && status.managed === true && releaseNumber(status.release ?? "") !== null;
}

// the desktop game says its update status once the page is up (interface.ts onHostUpdate); the events wait for it. A build
// without the updater never says it (gBrowserDesktop.cpp UpdateStatusFrame): its events wait in memory and never go
function officialBuild(): Promise<boolean> {
  if (!isDesktop()) return Promise.resolve(true);
  return new Promise((resolve) => {
    let off: (() => void) | null = null;
    let done = false;
    off = onHostUpdate((status) => {
      if (done) return;
      done = true;
      resolve(officialDesktop(status));
      window.setTimeout(() => off?.(), 0);
    });
  });
}

// whether usage events go out, by the stored choice (googleTag.ts cookieChoice: the cookie banner's Accept or Decline, and
// Settings' USAGE STATISTICS switch, which sets the same choice). Where consent is needed only after Accept (or the switch
// turned on); elsewhere unless the switch is off (a Decline). Global Privacy Control is off before this
export function usageOn(required: boolean, stored: CookieChoice | null): boolean {
  return required ? stored === "granted" : stored !== "denied";
}

// ---- connect attempts: connect_stage / quickplay_result ------------------------------------

export type Stage = "quickplay" | "signalling" | "ice" | "handshake" | "sync";

export type Reason =
  | "cancelled"
  | "timeout"
  | "signalling"
  | "ice"
  | "login_denied"
  | "login_timeout"
  | "no_game_state"
  | "connection_lost"
  | "full"
  | "refused"
  | "error"
  | "other";

export type ConnectMode = "quick" | "browser";

export interface IceRoute {
  local: string;
  relayProtocol: string | null;
}

let attempts = 0;

// the code for a failed stage, from the client's reason (API.md state machine); the text itself is never sent
export function reasonOf(clientReason: string, stage: Stage): Reason {
  const r = clientReason.toLowerCase();
  if (/too many players|server (is )?full|\bfull\b/.test(r)) return "full";
  if (r.startsWith("data channel did not open") || r === "handshake not started") return stage === "ice" ? "ice" : "signalling";
  if (r.startsWith("login denied")) return "login_denied";
  if (r.startsWith("login timeout")) return "login_timeout";
  if (r.startsWith("no game state")) return "no_game_state";
  if (r.startsWith("connection lost")) return "connection_lost";
  if (r.startsWith("exception")) return "error";
  return "other";
}

/* One connect attempt (a Quick Play press, or a server chosen in the browser): each stage it
   reaches is reported once, ok with its own duration, or the one that failed with a reason;
   nothing after the end. The route comes from getState().ice once the channel is open. */
export class ConnectAttempt {
  readonly attempt: number;
  readonly mode: ConnectMode;
  readonly pressedAt = performance.now();
  private stage: Stage | null = null;
  private stageAt = 0;
  private ended = false;
  private route: IceRoute | null = null;
  private quickTries = 0;
  private noRoomSent = false;

  // transport "websocket": this connect goes over the signalling WebSocket because WebRTC failed
  // earlier (webrtcFallback.ts)
  constructor(mode: ConnectMode, transport?: "websocket") {
    this.attempt = ++attempts;
    this.mode = mode;
    track("play_pressed", { mode, attempt: this.attempt, transport });
  }

  get done(): boolean {
    return this.ended;
  }

  get current(): Stage | null {
    return this.stage;
  }

  begin(stage: Stage) {
    if (this.ended) return;
    this.stage = stage;
    this.stageAt = performance.now();
  }

  setRoute(ice: IceRoute | null) {
    if (ice && ice.local) this.route = ice;
  }

  private routeProps(): Props {
    if (!this.route) return {};
    const relay = this.route.local === "relay";
    const protocol = this.route.relayProtocol;
    return { route: relay ? "relay" : this.route.local === "websocket" ? "websocket" : "direct", relayProtocol: relay && protocol && /^(udp|tcp|tls)$/.test(protocol) ? protocol : undefined };
  }

  // the current stage completed (it must be `stage`: a late event of another stage is ignored)
  ok(stage: Stage) {
    if (this.ended || this.stage !== stage) return;
    track("connect_stage", { attempt: this.attempt, stage, ok: true, ms: performance.now() - this.stageAt, ...this.routeProps() });
    this.stage = null;
    if (stage === "sync") this.ended = true;
  }

  // the current stage failed: the attempt is over
  fail(reason: Reason) {
    if (this.ended) return;
    this.ended = true;
    if (!this.stage) return;
    track("connect_stage", { attempt: this.attempt, stage: this.stage, ok: false, ms: performance.now() - this.stageAt, reason, ...this.routeProps() });
  }

  // Quick Play through the platform: the finding step's news
  quickTry() {
    this.quickTries++;
  }

  quickNoRoom() {
    if (this.noRoomSent || this.ended) return;
    this.noRoomSent = true;
    track("quickplay_result", { attempt: this.attempt, result: "no_room", ms: performance.now() - this.pressedAt, tries: this.quickTries });
  }

  quickResult(result: "assigned" | "giveup" | "error" | "cancelled", region?: string | null) {
    if (this.ended) return;
    track("quickplay_result", {
      attempt: this.attempt,
      result,
      ms: performance.now() - this.pressedAt,
      tries: this.quickTries,
      region: region && /^[a-z0-9_-]{1,32}$/.test(region) ? region : undefined
    });
  }
}

// ---- guest -> account ----------------------------------------------------------------------

export type ClaimKind = "signup" | "signin";

// a guest started / finished making an account (method: "password" or a provider id)
export function claim(done: boolean, method: string, kind: ClaimKind) {
  const code = method.toLowerCase();
  if (!/^[a-z0-9_-]{1,32}$/.test(code)) return;
  track(done ? "claim_done" : "claim_started", { method: code, kind, from: claimFrom?.from, trigger: claimFrom?.trigger });
}

// ---- the ask to save (savePrompt.ts) ----------------------------------------------------------

export type ClaimFrom = "summary" | "chip" | "leaderboard";

// where the Profile that a claim starts in was opened from: the match summary's "save your
// progress" (with the ask's trigger) or the chip; kept until the next opening
let claimFrom: { from: ClaimFrom; trigger?: SaveTrigger } | null = null;

export function claimOpened(from: ClaimFrom, trigger?: SaveTrigger) {
  claimFrom = { from, trigger };
  if (from === "summary" && trigger) track("save_pressed", { trigger });
}

// an offer of a closer server at a round end: shown, accepted, dismissed, or gone
// unanswered (its 10 s passed, or the next round started)
export function offerEvent(action: "shown" | "accepted" | "dismissed" | "expired", region: string) {
  if (/^[a-z0-9_-]{1,32}$/.test(region)) track("move_offer", { action, region });
}

// a guest's match summary asked to save (matches: the guest's finished matches)
export function savePrompt(trigger: SaveTrigger, matches: number) {
  track("save_prompt", { trigger, matches });
}
