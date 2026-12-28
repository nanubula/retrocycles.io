// Tournaments: the TOURNAMENTS lane's event, the pages' source of data, and the words
// and numbers they share (local times, countdowns, team marks). Nothing here without a platform
// whose features.tournaments is on (Platform:Tournaments:Enabled; the lane then follows
// GET /v1/tournaments: there while it lists a live or upcoming event).
import { tourHashOf, watchHash } from "./tourHash";
import { useEffect, useState } from "react";
import * as api from "./client";
import { PlatformError } from "./client";
import { platformState } from "./session";
import type { PlatformState } from "./types";
import { chatLines } from "./history";
import { readPack, type ReplayPack } from "./replayPack";
import type { ChatLine, ClaimInfo, FreeAgentBody, HistoryPage, Match, MatchJoin, MyEvents, MyTeam, PlayerHit, PlayerInput, PreviousTeam, ReplayIndex, RoomPick, SignupBody, DiscordMessagesState, Team, TeamBody, TeamPage, TournamentDetail, TournamentList, TournamentSummary } from "./tournamentTypes";
import { currentLang, t } from "../i18n";
import { isBye } from "./tournamentRules";
import { EMBED, pageRoot } from "../links";
import { applyMatch } from "./matchDay";
import { keepOpen } from "./tourStream";
import { pageLinkBase } from "./desktopLinks";
import { tournamentSignup } from "./shareEvents";

// where the Tournaments page opens: the hub, an event's tab, a team's claim link, the record of
// past events (archive), a team page, a match, and a match's replay (rec: the recording, round: its
// round, both indexes in the match's replay index)
export type TourView =
  | { kind: "hub" }
  | { kind: "event"; slug: string; tab: string }
  | { kind: "claim"; token: string }
  | { kind: "archive" }
  | { kind: "team"; slug: string }
  | { kind: "match"; slug: string; matchId: string }
  | { kind: "replay"; slug: string; matchId: string; rec: number; round: number; at?: { round: number; t: number } }; // rec -1: where the match starts; at: a shared moment (the round in recording rec, seconds into it)

// tournaments are always on with the platform (no feature flag)
export function tournamentsOn(platform: PlatformState = platformState()): boolean {
  return platform.mode === "platform";
}

function apiUrl(): string {
  const p = platformState();
  if (p.mode !== "platform") throw new PlatformError("no platform", 0);
  return p.apiUrl;
}

// where the pages read and write
export interface TourSource {
  list(): Promise<TournamentList>;
  event(slug: string): Promise<TournamentDetail>;
  myTeam(slug: string): Promise<MyTeam>;
  claimInfo(token: string): Promise<ClaimInfo>;
  claim(token: string, rosterEntryId: string): Promise<void>;
  register(slug: string, body: TeamBody): Promise<{ team: Team; claimUrl: string }>;
  update(slug: string, teamId: string, body: TeamBody): Promise<void>;
  changeRequest(slug: string, teamId: string, text: string): Promise<void>;
  checkIn(slug: string, teamId: string): Promise<void>;
  releaseClaim(slug: string, teamId: string, entryId: string): Promise<void>;
  setManager(slug: string, teamId: string, entryId: string, on: boolean): Promise<void>; // team managers
  addPlayer(slug: string, teamId: string, input: PlayerInput): Promise<{ claimUrl: string }>; // ADD A PLAYER
  // returning players: find a player by nickname (with slug: who is in that event already), the
  // caller's last team as captain (null: none), and a player the captain added: OK, or LEAVE TEAM
  searchPlayers(q: string, slug: string | null, signal?: AbortSignal): Promise<PlayerHit[]>;
  previousTeam(slug: string): Promise<PreviousTeam | null>;
  confirmAdded(slug: string, teamId: string): Promise<void>;
  leaveTeam(slug: string, teamId: string): Promise<void>;
  joinAgents(slug: string, body: FreeAgentBody): Promise<void>;
  agentCheckIn(slug: string): Promise<void>;
  invite(slug: string, teamId: string, freeAgentId: string): Promise<void>;
  answer(slug: string, inviteId: string, accept: boolean): Promise<void>;
  // a players event: SIGN UP, WITHDRAW, CHECK IN (or taken back), THAT'S ME on a sign-up the organizer
  // added, and a captain's pick
  signUp(slug: string, body: SignupBody): Promise<void>;
  discordMessages(): Promise<DiscordMessagesState>; // the Discord bot's messages about the check-in
  setDiscordMessages(on: boolean): Promise<DiscordMessagesState>;
  withdraw(slug: string): Promise<void>;
  signupCheckIn(slug: string, on: boolean): Promise<void>;
  claimSignup(slug: string, id: string): Promise<void>;
  cancelClaim(slug: string, id: string): Promise<void>;
  pick(slug: string, n: number, signupId: string): Promise<void>;
  // the event's changes while its page is open: `changed` (read it again) and `match` (a score)
  watch(slug: string, onChanged: () => void, onMatch: (m: Match) => void): () => void;
  // match day: the events I play in, a ticket for my match's room, a captain's
  // USE BACKUP, CALL ORGANISER and its CANCEL
  mine(): Promise<MyEvents>;
  join(slug: string, matchId: string, room: RoomPick, latencies?: Record<string, number>): Promise<MatchJoin>;
  useBackup(slug: string, matchId: string, on: boolean): Promise<void>;
  help(slug: string, matchId: string | null, text: string): Promise<string>;
  cancelHelp(slug: string, id: string): Promise<void>;
  // the record of past events (a page of 50), team pages and their claim, a match's
  // replays, a replay round's file and a recording's chat (both root-relative URLs of the index)
  history(page: number): Promise<HistoryPage>;
  team(key: string): Promise<TeamPage>;
  claimTeam(key: string, text: string): Promise<void>;
  replays(slug: string, matchId: string): Promise<ReplayIndex>;
  file(url: string): Promise<ArrayBuffer>;
  chat(url: string): Promise<ChatLine[]>;
  pack(url: string): Promise<ReplayPack>; // a recording's rounds and chat in one file (packUrl)
}

const done = () => undefined;

// a sign-up (a team's registration, a player's own sign-up): tournament_signup with its result
function signup<T>(sent: Promise<T>): Promise<T> {
  return sent.then(
    (v) => (tournamentSignup(true), v),
    (e: unknown) => {
      tournamentSignup(false);
      throw e;
    }
  );
}

export const LIVE_SOURCE: TourSource = {
  list: () => api.getTournaments(apiUrl()),
  event: (slug) => api.getTournament(apiUrl(), slug),
  myTeam: (slug) => api.getMyTeam(apiUrl(), slug),
  claimInfo: (token) => api.getClaim(apiUrl(), token),
  claim: (token, id) => api.claimEntry(apiUrl(), token, id).then(done),
  register: (slug, body) => signup(api.registerTeam(apiUrl(), slug, body)),
  update: (slug, teamId, body) => api.updateTeam(apiUrl(), slug, teamId, body).then(done),
  changeRequest: (slug, teamId, text) => api.requestTeamChange(apiUrl(), slug, teamId, text).then(done),
  checkIn: (slug, teamId) => api.checkInTeam(apiUrl(), slug, teamId).then(done),
  releaseClaim: (slug, teamId, id) => api.releaseClaim(apiUrl(), slug, teamId, id).then(done),
  setManager: (slug, teamId, id, on) => api.setManager(apiUrl(), slug, teamId, id, on).then(done),
  addPlayer: (slug, teamId, input) => api.addPlayer(apiUrl(), slug, teamId, input).then((r) => ({ claimUrl: r.claimUrl })),
  searchPlayers: (q, slug, signal) => api.searchPlayers(apiUrl(), q, slug, signal).then((r) => r.players ?? []),
  previousTeam: (slug) =>
    api.getPreviousTeam(apiUrl(), slug).then(
      (r) => r,
      (e) => {
        // 404 none (no earlier team) and 401 (no session): no offer, not an error
        if (e instanceof PlatformError && (e.status === 404 || e.status === 401)) return null;
        throw e;
      }
    ),
  confirmAdded: (slug, teamId) => api.confirmAdded(apiUrl(), slug, teamId).then(done),
  leaveTeam: (slug, teamId) => api.leaveTeam(apiUrl(), slug, teamId).then(done),
  joinAgents: (slug, body) => api.joinFreeAgents(apiUrl(), slug, body).then(done),
  agentCheckIn: (slug) => api.checkInFreeAgent(apiUrl(), slug).then(done),
  invite: (slug, teamId, id) => api.inviteFreeAgent(apiUrl(), slug, teamId, id).then(done),
  answer: (slug, id, accept) => api.answerInvite(apiUrl(), slug, id, accept).then(done),
  signUp: (slug, body) => signup(api.signUp(apiUrl(), slug, body)).then(done),
  discordMessages: () => api.discordMessages(apiUrl()),
  setDiscordMessages: (on) => api.setDiscordMessages(apiUrl(), on),
  withdraw: (slug) => api.withdrawSignup(apiUrl(), slug).then(done),
  signupCheckIn: (slug, on) => api.checkInSignup(apiUrl(), slug, on).then(done),
  claimSignup: (slug, id) => api.claimSignup(apiUrl(), slug, id).then(done),
  cancelClaim: (slug, id) => api.cancelSignupClaim(apiUrl(), slug, id).then(done),
  pick: (slug, n, id) => api.draftPick(apiUrl(), slug, n, id).then(done),
  watch(slug, onChanged, onMatch) {
    // opened again after a close (tourStream.ts); what changed meanwhile is read again when it is back
    return keepOpen(
      () => new EventSource(api.tournamentStreamUrl(apiUrl(), slug)),
      {
        changed: onChanged,
        match: (data) => {
          try {
            const m = JSON.parse(data) as Match;
            if (m && typeof m.id === "string") onMatch(m);
            else onChanged();
          } catch {
            onChanged();
          }
        }
      },
      { setTimer: (fn, ms) => window.setTimeout(fn, ms), clearTimer: (id) => window.clearTimeout(id) }
    );
  },
  mine: () => api.getMyTournaments(apiUrl()),
  join: (slug, matchId, room, latencies) => api.joinMatch(apiUrl(), slug, matchId, room, latencies),
  useBackup: (slug, matchId, on) => api.voteBackup(apiUrl(), slug, matchId, on).then(done),
  help: (slug, matchId, text) => api.askHelp(apiUrl(), slug, matchId, text).then((r) => r.id),
  cancelHelp: (slug, id) => api.cancelHelp(apiUrl(), slug, id).then(done),
  history: (page) => api.getHistory(apiUrl(), page),
  team: (key) => api.getTeamPage(apiUrl(), key),
  claimTeam: (key, text) => api.claimTeamPage(apiUrl(), key, text).then(done),
  replays: (slug, matchId) => api.getMatchReplays(apiUrl(), slug, matchId),
  file: (url) => replayFile(url).then((r) => r.arrayBuffer()),
  chat: (url) => replayFile(url).then((r) => r.text()).then(chatLines),
  pack: (url) => replayFile(url).then((r) => r.arrayBuffer()).then(readPack)
};

// a replay's file (the platform's /tournament-replays/..., immutable: the browser may keep it)
async function replayFile(url: string): Promise<Response> {
  let r: Response;
  try {
    r = await fetch(platformAsset(url), { credentials: "omit" });
  } catch (e) {
    throw new PlatformError("GET " + url + ": " + String(e), 0);
  }
  if (!r.ok) throw new PlatformError("GET " + url + ": HTTP " + r.status, r.status, r.status === 404 ? "not_found" : null);
  return r;
}

// the same source, with `after` called once an act that can put the caller on a team has
// succeeded (a claim, a registration, a free agent's sign-up or answer, a check-in): match day
// then reads GET /v1/tournaments/mine again at once, not at its next turn minutes later
export function withAfterJoin(source: TourSource, after: () => void): TourSource {
  const then = <A extends unknown[], R>(fn: (...args: A) => Promise<R>) => async (...args: A): Promise<R> => {
    const r = await fn(...args);
    after();
    return r;
  };
  return {
    ...source,
    claim: then(source.claim),
    register: then(source.register),
    checkIn: then(source.checkIn),
    joinAgents: then(source.joinAgents),
    agentCheckIn: then(source.agentCheckIn),
    answer: then(source.answer),
    signUp: then(source.signUp),
    signupCheckIn: then(source.signupCheckIn),
    claimSignup: then(source.claimSignup),
    withdraw: then(source.withdraw),
    pick: then(source.pick),
    leaveTeam: then(source.leaveTeam)
  };
}

// the Retrocycles desktop client: the same page in a webview over the game, whose
// host says so before the first script runs. It plays UDP addresses, so its match acts add COPY ADDRESS
export function onDesktop(): boolean {
  return typeof window !== "undefined" && !!(window as unknown as { __rcDesktop?: unknown }).__rcDesktop;
}

// a desktop-only event (clients "desktop") seen anywhere but the desktop client: the page says where it is
// played, and offers the client's download in place of GO TO MATCH
export function browserBarred(e: { clients?: string } | null | undefined): boolean {
  return e?.clients === "desktop" && !onDesktop();
}

// the desktop client's download: the platform's link when its config gives one, else the site's /download
export function desktopDownloadUrl(): string {
  const p = platformState();
  const url = p.mode === "platform" ? p.config.desktopDownloadUrl : undefined;
  return typeof url === "string" && /^https:\/\//.test(url) ? url : pageRoot() + "download";
}

// an upload's address (the key art): absolute as it is. A root-relative one (/tournament-art/...) stays on
// the page's own origin on the site: Caddy proxies it there, and the page's policy allows images from 'self' only.
// The dev server and the desktop client's webview have no such proxy, so they ask the platform API.
export function platformAsset(url: string): string {
  if (/^(https?:|data:|blob:)/i.test(url) || url.startsWith("//") || !url.startsWith("/")) return url;
  const p = platformState();
  const viaApi = import.meta.env.DEV || onDesktop();
  return p.mode === "platform" && viaApi ? p.apiUrl + url : url;
}

// a refusal's code ({ error } in the contract; a problem's `code` too); "network" when nothing answered
export function tourErrorOf(e: unknown): string {
  if (e instanceof PlatformError) {
    const raw = e.problem.error;
    if (typeof raw === "string" && raw) return raw;
    if (e.code) return e.code;
    return e.status === 0 ? "network" : "failed";
  }
  return "failed";
}

// ---- deep links ---------------------------------------------------------------------------------

// The page's paths (the same index.html; the platform's Caddyfile serves it there, also under /2/,
// and brings the page's relative URLs under them back to the bundle's root): /tournaments (the hub),
// /tournaments/<slug> (an event), /tournaments/team/<token> (a team link, the platform's claimUrl).
// The address follows the page (syncTourPath, history.pushState), so back, forward and a reload
// keep the view. The older ?tournament=<slug> and ?team=<token> links still open it, and the
// address becomes the path. In a frame (the embed, a Discord Activity: Discord's proxy maps its
// own paths) the address stays as it is: there the links are the query ones, read once.
// Also /tournaments/history (the record of past events), /tournaments/teams/<slug> (a team
// page), and an event's match and its replay in the event's hash: /tournaments/<slug>#match-<id>,
// #watch-<id> (the hash never reaches the server, so the Caddyfile has no deeper paths to serve). A shared moment
// of a replay: #watch-<id>/<recording>.<round>/<seconds>[/<player>] (replayLink; the player, URI-encoded: FOLLOW on them).
const HISTORY_SLUG = "history";

export function tourViewOfPath(path: string, hash = ""): TourView | null {
  const m = /\/tournaments(?:\/team\/([\w-]{1,80})|\/teams\/([\w-]{1,80})|\/([\w-]{1,80}))?\/?$/.exec(path);
  if (!m) return null;
  if (m[1]) return { kind: "claim", token: m[1] };
  if (m[2]) return { kind: "team", slug: m[2] };
  if (m[3] === HISTORY_SLUG) return { kind: "archive" };
  if (m[3] && m[3] !== "team" && m[3] !== "teams") {
    const sub = tourHashOf(hash);
    if (sub?.kind === "match") return { kind: "match", slug: m[3], matchId: sub.matchId };
    if (sub?.kind === "replay") return { kind: "replay", slug: m[3], ...(({ kind: _k, ...rest }) => rest)(sub) };
    return { kind: "event", slug: m[3], tab: "overview" };
  }
  return { kind: "hub" };
}

// the view's path and hash
function tourPath(v: TourView | null): { path: string; hash: string } {
  const root = pageRoot();
  const at = (path: string, hash = "") => ({ path: root + path, hash });
  if (!v) return { path: root, hash: "" };
  switch (v.kind) {
    case "claim":
      return at("tournaments/team/" + v.token);
    case "team":
      return at("tournaments/teams/" + v.slug);
    case "archive":
      return at("tournaments/" + HISTORY_SLUG);
    case "event":
      return at("tournaments/" + v.slug);
    case "match":
      return at("tournaments/" + v.slug, "#match-" + v.matchId);
    case "replay":
      return at("tournaments/" + v.slug, watchHash(v.matchId, v.rec, v.at));
    default:
      return at("tournaments");
  }
}

// the whole address of a moment of a replay, to share: the round (in recording rec) and whole seconds into it; follow:
// the player the camera follows there
export function replayLink(slug: string, matchId: string, rec: number, round: number, t: number, follow?: string): string {
  const { path, hash } = tourPath({ kind: "replay", slug, matchId, rec, round, at: { round, t: Math.max(0, Math.floor(t)), ...(follow ? { follow } : {}) } });
  // the site's address on the desktop client and in the Discord Activity (desktopLinks.ts pageLinkBase)
  return pageLinkBase(location.origin, pageRoot()) + path.slice(pageRoot().length) + hash;
}

// the address for the view shown (null: the page left the Tournaments page): a new history entry
// when the path changes, or the one there replaced
export function syncTourPath(v: TourView | null, replace = false) {
  if (EMBED) return;
  const { path, hash } = tourPath(v);
  // another page's hash stays (a Tournaments view writes its own, or none)
  const nextHash = hash || (/^#(match|watch)-/.test(location.hash) ? "" : location.hash);
  if (path === location.pathname && nextHash === location.hash) return;
  const url = path + location.search + nextHash;
  if (replace) history.replaceState(history.state, "", url);
  else history.pushState(history.state, "", url);
}

// the view the address opens at load: a Tournaments path, or ?tournament= / ?team= (taken out of
// the address; outside a frame the path takes their place)
export function readTournamentLink(): TourView | null {
  const query = new URLSearchParams(location.search);
  const slug = query.get("tournament");
  const token = query.get("team");
  if (slug === null && token === null) return EMBED ? null : tourViewOfPath(location.pathname, location.hash);
  query.delete("tournament");
  query.delete("team");
  const rest = query.toString();
  history.replaceState(history.state, "", location.pathname + (rest ? "?" + rest : "") + location.hash);
  let v: TourView | null = null;
  if (token && /^[\w-]{1,80}$/.test(token)) v = { kind: "claim", token };
  else if (slug && /^[\w-]{1,80}$/.test(slug)) v = { kind: "event", slug, tab: "overview" };
  if (v) syncTourPath(v, true);
  return v;
}

// ---- the lane --------------------------------------------------------------------------------

// the platform's list of events (GET /v1/tournaments), read at load and every 5 minutes: the
// TOURNAMENTS lane's event (laneEventOf) and the home screen's winners (platform/useWinners.ts).
// undefined until the first answer; a failed read keeps what was read before
export function useTournamentList(enabled: boolean, source: TourSource | null): TournamentList | undefined {
  const [list, setList] = useState<TournamentList | undefined>(undefined);
  useEffect(() => {
    if (!enabled || !source) {
      setList(undefined);
      return;
    }
    let gone = false;
    const read = () =>
      source.list().then(
        (l) => {
          if (!gone) setList(l);
        },
        () => {
          /* the lane keeps what it had; a platform that never answered leaves it out */
        }
      );
    void read();
    const timer = window.setInterval(read, 5 * 60 * 1000);
    return () => {
      gone = true;
      window.clearInterval(timer);
    };
  }, [enabled, source]);
  return list;
}

// the event the TOURNAMENTS lane speaks of: the live one, else the next upcoming one, else the latest past one (the
// lane is always in the menu while the platform lists any tournament); null when it lists none
export function laneEventOf(list: TournamentList | undefined): TournamentSummary | null | undefined {
  return list ? list.live[0] ?? list.upcoming[0] ?? list.past.find((p) => p.state === "finished") ?? list.past[0] ?? null : undefined;
}

// one event followed while `slug` is set: read once, then its public change stream (`changed`: read
// again; `match`: that match in place). The tournament scoreboard's for a spectator, and the home
// screen's score bar. Nothing but the platform's stream: no game connection
export function useTourEvent(slug: string | null, source: TourSource | null): TournamentDetail | null {
  const [event, setEvent] = useState<TournamentDetail | null>(null);
  useEffect(() => {
    setEvent(null);
    if (!slug || !source) return;
    let gone = false;
    const read = () =>
      source.event(slug).then(
        (e) => {
          if (!gone) setEvent(e);
        },
        () => {
          /* keep what was read; the stream's next change reads it again */
        }
      );
    void read();
    const stop = source.watch(slug, () => void read(), (m) => setEvent((e) => (e ? applyMatch(e, m) : e)));
    return () => {
      gone = true;
      stop();
    };
  }, [slug, source]);
  return event;
}

// the lane's count line: "Ladle 184 in 26 days", "Check-in open", "Ladle 184 live now" (in red)
export function laneLine(e: TournamentSummary, now = Date.now()): { text: string; live: boolean } {
  if (e.state === "live") return { text: t("tour.lane.live", { name: e.name }), live: true };
  if (e.state === "check_in") return { text: t("tour.lane.checkIn"), live: false };
  if (e.state === "finished") return { text: t("tour.lane.results", { name: e.name }), live: false };
  if (e.state === "cancelled") return { text: e.name, live: false };
  return { text: t("tour.lane.in", { name: e.name, when: untilWords(e.startsAt, now) }), live: false };
}

// ---- times -------------------------------------------------------------------------------------

const ms = (s: number) => s * 1000;

// "in 26 days", "in 5 hours", "in 40 minutes", in the page's language
export function untilWords(at: number, now = Date.now()): string {
  const rtf = new Intl.RelativeTimeFormat(currentLang(), { numeric: "auto" });
  const min = Math.max(1, Math.round((ms(at) - now) / 60000));
  if (min < 90) return rtf.format(min, "minute");
  const h = Math.round(min / 60);
  if (h < 36) return rtf.format(h, "hour");
  return rtf.format(Math.round(h / 24), "day");
}

// the date in the visitor's own time zone: "Sun, Dec 6, 2026"
export function localDate(at: number, year = true): string {
  return new Intl.DateTimeFormat(currentLang(), { weekday: "short", month: "short", day: "numeric", ...(year ? { year: "numeric" } : {}) }).format(ms(at));
}

// the time in the visitor's own time zone, with its name: "1:00 PM EST"
export function localTime(at: number): string {
  return new Intl.DateTimeFormat(currentLang(), { hour: "numeric", minute: "2-digit", timeZoneName: "short" }).format(ms(at));
}

// the time without the zone: "13:00" or "1:00 PM"
export function localClock(at: number): string {
  return new Intl.DateTimeFormat(currentLang(), { hour: "numeric", minute: "2-digit" }).format(ms(at));
}

// the same moment in UTC: "18:00 UTC"
export function utcTime(at: number): string {
  return new Intl.DateTimeFormat(currentLang(), { hour: "2-digit", minute: "2-digit", hourCycle: "h23", timeZone: "UTC" }).format(ms(at)) + " UTC";
}

// the time with its zone and the same moment in UTC, as the hero says it: "1:00 PM EST (18:00 UTC)"
export function zonedTime(at: number): string {
  return localTime(at) + " (" + utcTime(at) + ")";
}

// a span in the visitor's zone and in UTC: "11:00 AM to 12:50 PM EST (16:00 to 17:50 UTC)"
export function zonedSpan(from: number, to: number): { from: string; to: string } {
  return { from: localClock(from), to: localTime(to) + " (" + utcTime(from).replace(/ UTC$/, "") + "–" + utcTime(to) + ")" };
}

// the time left, to the minute (nothing ticks by the second): "26 d 4 h", "3 h 12 min", "8 min"
export function countdown(at: number, now = Date.now()): string | null {
  const left = Math.ceil((ms(at) - now) / 60000);
  if (left <= 0) return null;
  const d = Math.floor(left / 1440);
  const h = Math.floor((left % 1440) / 60);
  const m = left % 60;
  if (d > 0) return t("tour.count.dh", { d, h });
  if (h > 0) return t("tour.count.hm", { h, m });
  return t("tour.count.m", { m });
}

// a clock that moves once a minute, on the minute (for the countdowns)
export function useMinute(): number {
  const [now, setNow] = useState(() => Date.now());
  useEffect(() => {
    let timer = 0;
    const next = () => {
      timer = window.setTimeout(() => {
        setNow(Date.now());
        next();
      }, 60000 - (Date.now() % 60000) + 50);
    };
    next();
    return () => window.clearTimeout(timer);
  }, []);
  return now;
}

// ---- team marks --------------------------------------------------------------------------------

// the colours a team may pick: each reads on the night ground and carries its tag in black or
// white at 3:1 or more (the tag is large, bold text)
export const TEAM_COLOURS: readonly string[] = ["#e8453c", "#ff8a1f", "#f0c419", "#7bd23c", "#1fbf9f", "#3d7bff", "#8a5cff", "#e04fd1", "#f2efe6", "#9aa7b8"];

function channel(v: number): number {
  const c = v / 255;
  return c <= 0.03928 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
}

function luminance(hex: string): number {
  const m = /^#?([0-9a-f]{6})$/i.exec(hex.trim());
  if (!m) return 0;
  const n = parseInt(m[1], 16);
  return 0.2126 * channel((n >> 16) & 255) + 0.7152 * channel((n >> 8) & 255) + 0.0722 * channel(n & 255);
}

// the tag's colour on a team's colour: whichever of black and white has more contrast
export function markInk(colour: string): string {
  const l = luminance(colour);
  return (l + 0.05) / 0.05 >= 1.05 / (l + 0.05) ? "#05070a" : "#ffffff";
}

// "2-1" as the page writes a score
/** The word for a match that closed with no game, else null. */
export function closedWord(m: Match): string | null {
  if (m.state === "walkover") return isBye(m) ? t("hist.bye") : t("hist.match.walkover");
  if (m.state === "forfeit") return t("hist.match.forfeit");
  if (m.state === "cancelled") return t("hist.match.notPlayed");
  return null;
}

export function scoreText(a: number, b: number): string {
  return a + " – " + b;
}
