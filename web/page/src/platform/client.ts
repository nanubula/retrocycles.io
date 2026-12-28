// Typed calls to the platform (platform-contract/README.md section 1). The session is
// the platform's httpOnly cookie, sent with `credentials: "include"`; the page never
// sees or stores it, and nothing login related goes into IndexedDB or localStorage.
// State-changing calls that use the session carry `X-RC-CSRF: 1` (the contract's CSRF
// rule); errors are the platform's problem+json, kept as `code` and field `errors`.
import type {
  CommunityOtp,
  AccountInfo,
  BoardPage,
  BoardSort,
  BoardsInfo,
  BoardWindow,
  MatchTally,
  MyPlaces,
  AskAnswer,
  FriendInfo,
  FriendsList,
  FriendState,
  ConversationsList,
  ListedPerson,
  MessageInfo,
  PageState,
  PrivacyInfo,
  RoomPlayerInfo,
  GamePasswordInfo,
  GameToken,
  IceServersResponse,
  LinkedIdInfo,
  LiveAnswer,
  MoveOffer,

  PendingLink,
  PlatformConfig,
  PlatformUser,
  PrivateRoomAnswer,
  DuelAcceptAnswer,
  DuelView,
  DuelSettings,
  DuelWait,
  QuickPlayAnswer,
  RegionsResponse,
  SessionInfo
} from "./types";
import type { ClaimInfo, FreeAgentBody, HistoryPage, Invite, MatchJoin, MatchWatch, Me, MyEvents, MyTeam, PlayerInput, PlayerSearch, PreviousTeam, ReplayIndex, RoomPick, SignupBody, DiscordMessagesState, Team, TeamBody, TeamPage, TournamentDetail, TournamentList } from "./tournamentTypes";
import type { PasswordCheck } from "./linking";
import type { ReplayShare, ServerSession, ServerSessionDetail } from "./recentModel";
import type { ServerEntry } from "../aa/types";
import { noteServerDate } from "./serverClock";
import { confirmBody, confirmResultOf, pendingLinkOf, type LinkRemoved } from "./confirmLink";

export class PlatformError extends Error {
  constructor(
    message: string,
    readonly status: number, // HTTP status, 0 for network errors and timeouts
    readonly code: string | null = null, // the problem's machine-readable `code`
    readonly errors: Record<string, string[]> = {}, // validation: field -> codes
    readonly retryAfter: number | null = null, // seconds: the problem's `retryAfter`, else the Retry-After header
    readonly problem: Record<string, unknown> = {} // the whole problem object (e.g. a ban's `until` and `reason`)
  ) {
    super(message);
    this.name = "PlatformError";
  }
}

const DEFAULT_TIMEOUT_MS = 5000;

type Method = "GET" | "POST" | "PUT" | "PATCH" | "DELETE";

interface CallOptions {
  body?: unknown;
  form?: FormData; // a multipart body (a device round's clip) instead of JSON
  csrf?: boolean;
  timeoutMs?: number;
  signal?: AbortSignal; // the caller's own way to end it (as a timeout)
  headers?: Record<string, string>; // more request headers (If-Match)
  keepalive?: boolean; // the request outlives the page (a save at pagehide; the body must stay under 64 KB)
}

async function problemOf(response: Response): Promise<{ code: string | null; errors: Record<string, string[]>; title: string; retryAfter: number | null; raw: Record<string, unknown> }> {
  const header = Number(response.headers.get("Retry-After"));
  const headerRetry = Number.isFinite(header) && header > 0 ? header : null;
  try {
    const data = (await response.json()) as { code?: unknown; errors?: unknown; title?: unknown; retryAfter?: unknown };
    const errors: Record<string, string[]> = {};
    if (data.errors && typeof data.errors === "object") {
      for (const [field, codes] of Object.entries(data.errors as Record<string, unknown>)) {
        if (Array.isArray(codes)) errors[field.charAt(0).toLowerCase() + field.slice(1)] = codes.filter((c): c is string => typeof c === "string");
      }
    }
    const retryAfter = typeof data.retryAfter === "number" && data.retryAfter > 0 ? data.retryAfter : headerRetry;
    return {
      code: typeof data.code === "string" ? data.code : null,
      errors,
      title: typeof data.title === "string" ? data.title : "",
      retryAfter,
      raw: data && typeof data === "object" ? (data as Record<string, unknown>) : {}
    };
  } catch {
    return { code: null, errors: {}, title: "", retryAfter: headerRetry, raw: {} };
  }
}

// Inside a Discord Activity there is no cookie of ours: the session is a bearer token the
// platform handed out for Discord's sign-in (discordActivitySignIn), kept in memory only,
// for this page load (src/discord.ts)
let bearer: string | null = null;

export function setBearer(token: string | null) {
  bearer = token;
}

export function hasBearer(): boolean {
  return bearer !== null;
}

// the Authorization header of the bearer session, for requests made outside call() (analytics.ts)
export function bearerHeaders(): Record<string, string> {
  return bearer ? { Authorization: "Bearer " + bearer } : {};
}

// one request; `null` for 202/204 and any answer with no body
async function call<T>(apiUrl: string, method: Method, path: string, options: CallOptions = {}): Promise<T> {
  const abort = new AbortController();
  const timer = window.setTimeout(() => abort.abort(), options.timeoutMs ?? DEFAULT_TIMEOUT_MS);
  const stop = () => abort.abort();
  options.signal?.addEventListener("abort", stop);
  const headers: Record<string, string> = {};
  if (options.body !== undefined) headers["Content-Type"] = "application/json";
  if (options.csrf) headers["X-RC-CSRF"] = "1";
  if (bearer) headers["Authorization"] = "Bearer " + bearer;
  Object.assign(headers, options.headers);
  let response: Response;
  const sentAt = Date.now();
  try {
    response = await fetch(apiUrl + path, {
      method,
      credentials: "include",
      cache: "no-store",
      keepalive: options.keepalive,
      headers,
      body: options.form ?? (options.body === undefined ? undefined : JSON.stringify(options.body)),
      signal: abort.signal
    });
  } catch (e) {
    throw new PlatformError(method + " " + path + ": " + (abort.signal.aborted ? "timeout" : String(e)), 0);
  } finally {
    window.clearTimeout(timer);
    options.signal?.removeEventListener("abort", stop);
  }
  noteServerDate(response.headers.get("Date"), sentAt, Date.now());
  if (!response.ok) {
    const problem = await problemOf(response);
    throw new PlatformError(
      method + " " + path + ": HTTP " + response.status + (problem.code ? " " + problem.code : ""),
      response.status,
      problem.code,
      problem.errors,
      problem.retryAfter,
      problem.raw
    );
  }
  if (response.status === 202 || response.status === 204) return null as T;
  // a 201 may come with no body (a tournament change request): null as for 204
  const text = await response.text();
  return (text ? JSON.parse(text) : null) as T;
}

// `?p=`: the load a sign-in call is for, which then gets the user
const pageQuery = (page?: string) => (page ? "?p=" + encodeURIComponent(page) : "");

// with this load's page session and page_view: the platform keeps its copy of the load
export function getPlatformConfig(apiUrl: string, load?: { page: string; view: string; gpc: boolean } | null): Promise<PlatformConfig> {
  const query = load ? "?" + new URLSearchParams({ p: load.page, v: load.view, ...(load.gpc ? { gpc: "1" } : {}) }).toString() : "";
  return call<PlatformConfig>(apiUrl, "GET", "/v1/platform/config" + query);
}

// creates a guest and signs it in; with a valid session it returns the current user
// (page: the load it is for, which then gets the user)
export function ensureGuest(apiUrl: string, page?: string): Promise<PlatformUser> {
  return call<PlatformUser>(apiUrl, "POST", "/v1/auth/guest" + pageQuery(page));
}

// "New player": ends the current session (guest or account) and creates a new guest
export function newPlayer(apiUrl: string, name: string): Promise<PlatformUser> {
  return call<PlatformUser>(apiUrl, "POST", "/v1/auth/guest?fresh=true", { body: { name }, csrf: true });
}

// the signed-in user, or null without a session (401)
export async function getMe(apiUrl: string, page?: string): Promise<PlatformUser | null> {
  try {
    return await call<PlatformUser>(apiUrl, "GET", "/v1/me" + pageQuery(page));
  } catch (e) {
    if (e instanceof PlatformError && e.status === 401) return null;
    throw e;
  }
}

// the page's answer to an offer of a closer server (contract "Offers"): shown at a round end,
// accept (may complete the group: the move follows as a `move` event), dismiss; the offer back
export function answerOffer(apiUrl: string, offerId: string, action: "shown" | "accept" | "dismiss"): Promise<MoveOffer> {
  return call<MoveOffer>(apiUrl, "POST", "/v1/me/offers/" + encodeURIComponent(offerId), { body: { action }, csrf: true, timeoutMs: 6000 });
}

// a fresh login token for one server (60 s, single use); fetched right before connecting.
// 403 `banned` (PlatformError.problem: `until` Unix seconds or null, `reason`) when the user
// has a ban in force for that server: the page does not connect
export function getGameToken(apiUrl: string, serverId: string, timeoutMs = 4000): Promise<GameToken> {
  return call<GameToken>(apiUrl, "POST", "/v1/auth/game-token", { body: { serverId }, timeoutMs });
}

// ICE servers (a TURN relay with fresh credentials) for the next connect; session optional.
// serverId: the room about to be joined, so the platform hands out the relay of its region
export function getIceServers(apiUrl: string, serverId?: string, timeoutMs = 3000): Promise<IceServersResponse> {
  const query = serverId ? "?serverId=" + encodeURIComponent(serverId) : "";
  return call<IceServersResponse>(apiUrl, "GET", "/v1/net/ice-servers" + query, { timeoutMs });
}

// whether a player name is allowed in games: asked before a typed name is saved, so the player
// hears it at once instead of being renamed in a room (which checks every name itself)
export function checkName(apiUrl: string, name: string, timeoutMs = 3000): Promise<{ allowed: boolean; code?: string }> {
  return call<{ allowed: boolean; code?: string }>(apiUrl, "POST", "/v1/names/check", { body: { name }, timeoutMs });
}

// ---- reports (contract section 5, "Reports"; features.moderation) ----

export interface ReportBody {
  target: string; // a gid (also a former one) or a user id
  reason: string; // abusive_chat, hate, offensive_name, cheating, griefing, impersonation, other
  note?: string; // at most 500 characters
  serverId?: string; // the room it happened in: the platform attaches that room's recent chat
}

// 201 a new report, 200 the same reporter's open report on that target (10 minutes);
// 404 target_not_found, 409 cannot_report_self, 429 rate limited
export function createReport(apiUrl: string, body: ReportBody): Promise<{ id: string; status: string }> {
  return call<{ id: string; status: string }>(apiUrl, "POST", "/v1/reports", { body, csrf: true });
}

// a bug report, signed in or not: 201 its id ("BR-7K2Q9X"); 404 while the platform has them off, 413 over
// 1 MB, 429 over the limit (5 an hour), 400 a body that does not fit
export function sendBugReport(apiUrl: string, body: unknown): Promise<{ id: string }> {
  return call<{ id: string }>(apiUrl, "POST", "/v1/bug-reports", { body, csrf: true, timeoutMs: 30000 });
}

// ---- Quick Play (contract section 1, "Quick Play") ----

export function getRegions(apiUrl: string): Promise<RegionsResponse> {
  return call<RegionsResponse>(apiUrl, "GET", "/v1/regions", { timeoutMs: 3000 });
}

// a room and a seat in it; 503 `no_room` (PlatformError.retryAfter) when every room is full.
// `latencies`: the page's measured round trip per region id (ms), which the platform keeps
// for the player; left out when nothing was measured. `moveId`: see quickPlayMove.
// `room`: an invite link's room: a seat in exactly that one (503 `room_full`, 404 `room_closed`)
// `friend`: a friend's user id: a seat in the room they are in (404 `friend_not_joinable`)
// `avoid`: server ids this page just failed to reach; any other room (not for an invite or friend)
// `webSocket`: WebRTC does not get through from this page (webrtcFallback.ts): only rooms that
// take the game over their signalling WebSocket, an invite's or friend's too
// `mode`: a Quick Play mode other than the default ("qp-fort"): a room of that mode (not for an
// invite, a friend or a move, which name their room)
export function quickPlay(
  apiUrl: string,
  region: string | null,
  latencies?: Record<string, number> | null,
  moveId?: string,
  room?: string | null,
  friend?: string | null,
  discordInstance?: string | null,
  avoid?: string[],
  webSocket?: boolean,
  mode?: string | null
): Promise<QuickPlayAnswer> {
  const body: { region?: string; latencies?: Record<string, number>; moveId?: string; room?: string; friend?: string; discordInstance?: string; avoid?: string[]; webSocket?: boolean; mode?: string } = {};
  if (friend) body.friend = friend;
  else if (room) body.room = room;
  else if (region) body.region = region;
  if (latencies && Object.keys(latencies).length) body.latencies = latencies;
  if (moveId) body.moveId = moveId;
  if (mode && !moveId && !friend && !room) body.mode = mode;
  // a Discord Activity's launch: the platform keeps everyone in it in one room (a chosen mode goes its own way)
  if (discordInstance && !moveId && !friend && !room && !body.mode) body.discordInstance = discordInstance;
  if (avoid && avoid.length && !friend && !room) body.avoid = avoid.slice(-8);
  if (webSocket && !body.discordInstance) body.webSocket = true;
  return call<QuickPlayAnswer>(apiUrl, "POST", "/v1/quickplay", { body, csrf: true });
}

// following a move (contract "Moving players"): the seat the platform holds in the move's
// target; an unknown or finished move is an ordinary Quick Play answer (so the region and
// latencies go along, as with every Quick Play request)
export function quickPlayMove(apiUrl: string, moveId: string, region: string | null, latencies?: Record<string, number> | null): Promise<QuickPlayAnswer> {
  return quickPlay(apiUrl, region, latencies, moveId);
}

// ---- private rooms ----

// a private room's way in for one connect (a fresh single-use ticket); 404 room_ended
export function joinPrivateRoom(apiUrl: string, code: string): Promise<PrivateRoomAnswer> {
  return call<PrivateRoomAnswer>(apiUrl, "POST", "/v1/private-rooms/" + encodeURIComponent(code) + "/join", { body: {}, csrf: true, timeoutMs: 8000 });
}

// ---- duels: nobody moves until the other side accepts ----

// a duel: a link (no target), a challenge to the player with that network id in that room (both
// must be in it; only browser players), or to a friend whose presence is challengeable (no room).
// The caller's earlier pending duel ends.
// 404 player_unavailable, 429 duels_limit
// `name`: the name the player plays under, shown to the other side
export function createDuel(apiUrl: string, latencies: Record<string, number> | null, target?: { serverId: string; netId: number } | { friendId: string } | null, name?: string | null): Promise<DuelView> {
  return call<DuelView>(apiUrl, "POST", "/v1/duels", { body: { ...(latencies ? { latencies } : {}), ...(target ?? {}), ...(name ? { name } : {}) }, csrf: true, timeoutMs: 8000 });
}

// the challenges to me and my newest duel; held up to ~25 s while nothing differs from `after`
export function waitDuels(apiUrl: string, after: string, signal: AbortSignal): Promise<DuelWait> {
  return call<DuelWait>(apiUrl, "GET", "/v1/duels/wait" + (after ? "?after=" + encodeURIComponent(after) : ""), { timeoutMs: 40000, signal });
}

// takes a duel. A challenge to me: a room is claimed now (503 private_rooms_busy: still pending).
// A link: I arrive (state "arrived", room null) and its creator says GO; once accepted, the same
// call answers the room with a ticket. 404 duel_ended, 409 own_duel, 409 duel_taken
export function acceptDuel(apiUrl: string, code: string, latencies: Record<string, number> | null, name?: string | null): Promise<DuelAcceptAnswer> {
  return call<DuelAcceptAnswer>(apiUrl, "POST", "/v1/duels/" + encodeURIComponent(code) + "/accept", { body: { ...(latencies ? { latencies } : {}), ...(name ? { name } : {}) }, csrf: true, timeoutMs: 8000 });
}

// my link someone opened: GO claims the room near both (join it with its room's code) - 409
// opponent_left (pending again), 503 private_rooms_busy (still arrived), 404 duel_ended; NOT NOW
// leaves the link open
export function goDuel(apiUrl: string, code: string): Promise<DuelView> {
  return call<DuelView>(apiUrl, "POST", "/v1/duels/" + encodeURIComponent(code) + "/go", { body: {}, csrf: true, timeoutMs: 8000 });
}

export function laterDuel(apiUrl: string, code: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/duels/" + encodeURIComponent(code) + "/later", { body: {}, csrf: true });
}

export function declineDuel(apiUrl: string, code: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/duels/" + encodeURIComponent(code) + "/decline", { body: {}, csrf: true });
}

export function cancelDuel(apiUrl: string, code: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/duels/" + encodeURIComponent(code) + "/cancel", { body: {}, csrf: true });
}

// my say over challenges: the switch and the players I stopped challenging me
export function getDuelSettings(apiUrl: string): Promise<DuelSettings> {
  return call<DuelSettings>(apiUrl, "GET", "/v1/duels/settings");
}

// off declines what waits now
export function setDuelSettings(apiUrl: string, acceptChallenges: boolean): Promise<DuelSettings> {
  return call<DuelSettings>(apiUrl, "PUT", "/v1/duels/settings", { body: { acceptChallenges }, csrf: true });
}

// `name`: theirs as the game shows it, for the list; their waiting challenges are declined
export function blockDuels(apiUrl: string, userId: string, name: string | null): Promise<DuelSettings> {
  return call<DuelSettings>(apiUrl, "PUT", "/v1/duels/blocks/" + encodeURIComponent(userId), { body: name ? { name } : {}, csrf: true });
}

export function unblockDuels(apiUrl: string, userId: string): Promise<DuelSettings> {
  return call<DuelSettings>(apiUrl, "DELETE", "/v1/duels/blocks/" + encodeURIComponent(userId), { csrf: true });
}

// the bell (features.news): the newest posts sent to players, which are unread; opening it reads them
export function getNewsBell(apiUrl: string): Promise<unknown> {
  return call<unknown>(apiUrl, "GET", "/v1/me/news", { timeoutMs: 6000 });
}

export function markNewsSeen(apiUrl: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/me/news/seen", { csrf: true, timeoutMs: 6000 });
}

// staff warnings that no room showed (features.moderation): the page shows each one until the player confirms it
export interface StaffNotice {
  id: string;
  kind: string; // "warning"
  reason: string; // as the staff member wrote it
  createdAt: number; // Unix seconds
}

export function getMyNotices(apiUrl: string): Promise<{ notices: StaffNotice[] }> {
  return call<{ notices: StaffNotice[] }>(apiUrl, "GET", "/v1/me/notices", { timeoutMs: 6000 });
}

// "I understand": the platform records when
export function markNoticeSeen(apiUrl: string, id: string): Promise<null> {
  return call<null>(apiUrl, "POST", `/v1/me/notices/${encodeURIComponent(id)}/seen`, { csrf: true, timeoutMs: 6000 });
}

// how many play in the official rooms now, and from how many the page says so
export function getLive(apiUrl: string): Promise<LiveAnswer> {
  return call<LiveAnswer>(apiUrl, "GET", "/v1/live", { timeoutMs: 3000 });
}

// the community Discord server (The Grid) the home screen links to: its invite and Discord's
// approximate counts, as the platform last asked Discord (null while unknown); 404 when none
export function getDiscordCommunity(apiUrl: string): Promise<{ invite: string; members: number | null; online: number | null }> {
  return call(apiUrl, "GET", "/v1/community/discord", { timeoutMs: 4000 });
}

// the Server Browser's list: servers.json's entries with what each server answered
// last (players, size, region, version, who is on, a URL to time for its ping); 404 when the
// platform keeps no list
export function getServers(apiUrl: string): Promise<{ servers: ServerEntry[] }> {
  return call<{ servers: ServerEntry[] }>(apiUrl, "GET", "/v1/servers", { timeoutMs: 4000 });
}

// the platform's copy of the Armagetron master servers' list, with what each server answered last (counts only); 404
// where it is off. The desktop client's classic list reads it first (communityList.ts)
export function getCommunityServers(apiUrl: string, signal?: AbortSignal): Promise<unknown> {
  return call<unknown>(apiUrl, "GET", "/v1/servers/community", { timeoutMs: 3000, signal });
}

// ---- Direct Connect ----

// what a server answers at host:port (the platform asks it over UDP, as the board's poller does)
export interface DirectProbe {
  host: string;
  port: number;
  address: string | null; // the address the host resolved to (the blocklist is checked on it too)
  reachable: boolean;
  name: string | null;
  players: number | null;
  maxPlayers: number | null;
  version: string | null;
  browser: "ok" | "closed" | "unknown"; // the signalling port: answers, refuses, not known
  signalPort: number | null;
  blocked: boolean;
}

export function getDirectProbe(apiUrl: string, host: string, port: number, signal?: AbortSignal): Promise<DirectProbe> {
  const query = "?" + new URLSearchParams({ host, port: String(port) }).toString();
  return call<DirectProbe>(apiUrl, "GET", "/v1/direct/probe" + query, { timeoutMs: 6000, signal });
}

// hosts the page refuses to join: sha256 (hex) of the normalized host
export function getDirectBlocklist(apiUrl: string): Promise<{ v: number; hashes: string[] }> {
  return call<{ v: number; hashes: string[] }>(apiUrl, "GET", "/v1/direct/blocklist", { timeoutMs: 4000 });
}

export interface DirectReportBody {
  address: string; // host:port, or the server's wss:// URL
  targetName: string; // the player as the server shows them (codes stripped)
  reason: string; // the contract's reason codes, as POST /v1/reports
  note?: string;
  chat: Array<{ name: string; text: string; at: number }>; // this page's own lines, at most 50, the last 10 minutes
}

// a report about a player on a server that is not ours (needs a session: account or guest)
export function createDirectReport(apiUrl: string, body: DirectReportBody): Promise<{ id: string; status: string } | null> {
  return call<{ id: string; status: string } | null>(apiUrl, "POST", "/v1/direct/reports", { body, csrf: true });
}

// the seat could not be used (the player backed out; `failed`: the room could not be reached,
// which the platform counts toward skipping that room)
export function releaseSeat(apiUrl: string, reservationId: string, failed = false): Promise<null> {
  const path = "/v1/quickplay/reservations/" + encodeURIComponent(reservationId) + (failed ? "?reason=failed" : "");
  return call<null>(apiUrl, "DELETE", path, { csrf: true, timeoutMs: 3000 });
}

// ---- accounts (contract section 1, "Accounts", "Sessions", "External sign-in") ----

export interface RegisterBody {
  email: string;
  password: string;
  handle: string;
  name?: string;
  sharedComputer: boolean;
  newsEmails?: boolean; // the unticked "email me news" box
}

export function register(apiUrl: string, body: RegisterBody): Promise<PlatformUser> {
  return call<PlatformUser>(apiUrl, "POST", "/v1/auth/register", { body, csrf: true, timeoutMs: 15000 });
}

// from a guest session the guest is merged into the account (claimGuest defaults to true)
export function signIn(apiUrl: string, login: string, password: string, sharedComputer: boolean): Promise<PlatformUser> {
  return call<PlatformUser>(apiUrl, "POST", "/v1/auth/signin", { body: { login, password, sharedComputer }, csrf: true, timeoutMs: 15000 });
}

export function logout(apiUrl: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/logout", { csrf: true });
}

export function logoutAll(apiUrl: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/logout-all", { csrf: true });
}

export function verifyEmail(apiUrl: string, userId: string, token: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/verify-email", { body: { userId, token }, csrf: true });
}

export function resendVerification(apiUrl: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/resend-verification", { csrf: true });
}

export function forgotPassword(apiUrl: string, email: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/forgot-password", { body: { email }, csrf: true });
}

export function resetPassword(apiUrl: string, userId: string, token: string, password: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/reset-password", { body: { userId, token, password }, csrf: true, timeoutMs: 15000 });
}

export function getAccount(apiUrl: string): Promise<AccountInfo> {
  return call<AccountInfo>(apiUrl, "GET", "/v1/me/account");
}

export function changePassword(apiUrl: string, currentPassword: string | null, newPassword: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/me/password", {
    body: currentPassword === null ? { newPassword } : { currentPassword, newPassword },
    csrf: true,
    timeoutMs: 15000
  });
}

// news emails on or off (opt-in); source "discord" when chosen inside the Discord Activity
export function setNewsEmails(apiUrl: string, on: boolean, source: "account" | "discord" | "ask"): Promise<null> {
  return call<null>(apiUrl, "PUT", "/v1/me/news-emails", { body: { on, source }, csrf: true });
}

export function unlinkProvider(apiUrl: string, provider: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", "/v1/me/logins/" + encodeURIComponent(provider), { csrf: true });
}

// newsEmails: the form's "email me news" box, which answers the one-time news question; left out where the form has none
export function chooseHandle(apiUrl: string, handle: string, newsEmails?: boolean): Promise<PlatformUser> {
  return call<PlatformUser>(apiUrl, "POST", "/v1/auth/handle", { body: newsEmails === undefined ? { handle } : { handle, newsEmails }, csrf: true });
}

export function getSessions(apiUrl: string): Promise<SessionInfo[]> {
  return call<SessionInfo[]>(apiUrl, "GET", "/v1/me/sessions");
}

export function revokeSession(apiUrl: string, id: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", "/v1/me/sessions/" + encodeURIComponent(id), { csrf: true });
}

// Linked IDs (features.linking): the linked old ids, unlinking one

export function getLinkedIds(apiUrl: string): Promise<LinkedIdInfo[]> {
  return call<LinkedIdInfo[]>(apiUrl, "GET", "/v1/me/linked-ids");
}

// features.linkByPassword: link an old id with its password; the page answers the authority's salt
// (platform/linking.ts) and only the answer is sent
export function startLinkCheck(apiUrl: string, gid: string): Promise<PasswordCheck> {
  return call<PasswordCheck>(apiUrl, "POST", "/v1/me/link-checks", { body: { gid }, csrf: true });
}

export function finishLinkCheck(apiUrl: string, check: string, hash: string): Promise<LinkedIdInfo> {
  return call<LinkedIdInfo>(apiUrl, "POST", "/v1/me/linked-ids", { body: { check, hash }, csrf: true });
}

export function unlinkId(apiUrl: string, gid: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", "/v1/me/linked-ids/" + encodeURIComponent(gid), { csrf: true });
}

// game passwords (features.gamePasswords), retired: the old ones are listed and revoked, none is made or shown again
// (the game logs in with a one-time password, communityLogin.ts)
export function getGamePasswords(apiUrl: string): Promise<GamePasswordInfo[]> {
  return call<GamePasswordInfo[]>(apiUrl, "GET", "/v1/me/game-passwords");
}

export function revokeGamePassword(apiUrl: string, id: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", "/v1/me/game-passwords/" + encodeURIComponent(id), { csrf: true });
}

// a one-time password for a community server's login request; never kept
export function getCommunityOtp(apiUrl: string): Promise<CommunityOtp> {
  return call<CommunityOtp>(apiUrl, "POST", "/v1/auth/community-otp", { csrf: true });
}

// the external sign-in waiting for "Link <provider> to <handle>?", or null (404)
export async function getPendingLink(apiUrl: string): Promise<PendingLink | null> {
  try {
    return pendingLinkOf(await call<unknown>(apiUrl, "GET", "/v1/auth/external/pending"));
  } catch (e) {
    if (e instanceof PlatformError && e.status === 404) return null;
    throw e;
  }
}

// with the account's password (401 invalid_credentials: wrong, the link still waits), or without it: then the
// platform removes the password, the other sign-in methods and the sessions, and says so (confirmLink.ts)
export async function confirmLink(apiUrl: string, password: string | null): Promise<{ user: PlatformUser; removed: LinkRemoved | null }> {
  return confirmResultOf(await call<PlatformUser & Record<string, unknown>>(apiUrl, "POST", "/v1/auth/external/confirm-link", { body: confirmBody(password), csrf: true }));
}

// where the sign-in popup starts (a navigation, not a fetch)
export function externalStartUrl(apiUrl: string, provider: string, mode: "signin" | "link", sharedComputer: boolean): string {
  const query = new URLSearchParams({ mode, sharedComputer: String(sharedComputer), origin: location.origin });
  return apiUrl + "/v1/auth/external/" + encodeURIComponent(provider) + "/start?" + query.toString();
}

// friends (features.friends; accounts only, a guest gets 403 guest) and mutes (features.mutes)
export function getFriends(apiUrl: string): Promise<FriendsList> {
  return call<FriendsList>(apiUrl, "GET", "/v1/me/friends");
}

// by handle (or global id), or a room's player by network id (the account its server verified)
export function askFriend(apiUrl: string, who: { handle: string } | { serverId: string; netId: number }): Promise<AskAnswer> {
  return call<AskAnswer>(apiUrl, "POST", "/v1/me/friend-requests", { body: who, csrf: true });
}

// the player behind a linked old ID a community server lists (vet@forums): how this account relates to them, never who they
// are; null when no account takes requests by that ID (no link, or a private one: the platform gives one answer for both)
export async function getFriendLogin(apiUrl: string, login: string): Promise<FriendState | null> {
  try {
    const answer = await call<{ state: FriendState }>(apiUrl, "GET", "/v1/me/friend-logins?login=" + encodeURIComponent(login));
    return answer?.state ?? null;
  } catch (e) {
    if (e instanceof PlatformError && e.status === 404) return null;
    throw e;
  }
}

export function acceptFriend(apiUrl: string, requestId: number): Promise<FriendInfo> {
  return call<FriendInfo>(apiUrl, "POST", `/v1/me/friend-requests/${requestId}/accept`, { csrf: true });
}

// declines a request to this account, or cancels one it sent
export function dropFriendRequest(apiUrl: string, requestId: number): Promise<null> {
  return call<null>(apiUrl, "DELETE", `/v1/me/friend-requests/${requestId}`, { csrf: true });
}

export function removeFriend(apiUrl: string, userId: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", "/v1/me/friends/" + encodeURIComponent(userId), { csrf: true });
}

export function getBlocks(apiUrl: string): Promise<ListedPerson[]> {
  return call<ListedPerson[]>(apiUrl, "GET", "/v1/me/blocks");
}

export function setBlocked(apiUrl: string, userId: string, blocked: boolean): Promise<null> {
  return call<null>(apiUrl, blocked ? "PUT" : "DELETE", "/v1/me/blocks/" + encodeURIComponent(userId), { csrf: true });
}

export function getMutes(apiUrl: string): Promise<ListedPerson[]> {
  return call<ListedPerson[]>(apiUrl, "GET", "/v1/me/mutes");
}

export function setMuted(apiUrl: string, userId: string, muted: boolean): Promise<null> {
  return call<null>(apiUrl, muted ? "PUT" : "DELETE", "/v1/me/mutes/" + encodeURIComponent(userId), { csrf: true });
}

// leaderboards (features.leaderboards)
export function getRoomMatch(apiUrl: string, serverId: string): Promise<MatchTally> {
  return call<MatchTally>(apiUrl, "GET", `/v1/rooms/${encodeURIComponent(serverId)}/match`);
}

export function getBoards(apiUrl: string): Promise<BoardsInfo> {
  return call<BoardsInfo>(apiUrl, "GET", "/v1/leaderboards");
}

export function getBoard(apiUrl: string, board: string, window: BoardWindow, sort: BoardSort, from?: number, count?: number): Promise<BoardPage> {
  const query = new URLSearchParams({ sort });
  if (from) query.set("from", String(from));
  if (count) query.set("count", String(count));
  return call<BoardPage>(apiUrl, "GET", `/v1/leaderboards/${encodeURIComponent(board)}/${window}?${query}`);
}

export function getMyPlaces(apiUrl: string, board?: string, sort?: BoardSort): Promise<MyPlaces> {
  const query = new URLSearchParams();
  if (board) query.set("board", board);
  if (sort) query.set("sort", sort);
  return call<MyPlaces>(apiUrl, "GET", "/v1/leaderboards/me" + (query.size ? "?" + query : ""));
}

// who a room's players are, by network id (features.friends or features.mutes)
export async function getRoomPlayers(apiUrl: string, serverId: string, netIds: number[]): Promise<RoomPlayerInfo[]> {
  const answer = await call<{ players: RoomPlayerInfo[] }>(apiUrl, "GET", `/v1/rooms/${encodeURIComponent(serverId)}/players?netIds=${netIds.join(",")}`);
  return Array.isArray(answer?.players) ? answer.players : [];
}

// the logins and tronstats nicknames of a server's players, by the names the server lists (public; players without a login,
// and a name two players have, are not listed; nickname null: none): a board server by its signalling URL, a Direct Connect
// server by its address and game port
export async function getServerNicknames(apiUrl: string, where: { signal: string } | { host: string; port: number }): Promise<{ name: string; nickname: string | null; auth: string | null }[]> {
  const query = "signal" in where ? "signal=" + encodeURIComponent(where.signal) : "host=" + encodeURIComponent(where.host) + "&port=" + where.port;
  const answer = await call<{ players: { name: string; nickname: string | null; auth?: string }[] }>(apiUrl, "GET", "/v1/servers/nicknames?" + query);
  return Array.isArray(answer?.players)
    ? answer.players
        .filter((p) => typeof p?.name === "string")
        .map((p) => ({ name: p.name, nickname: typeof p.nickname === "string" ? p.nickname : null, auth: typeof p.auth === "string" ? p.auth : null }))
    : [];
}

// the tronstats nicknames of these logins (public; at most 64; logins without one are not listed): a replay's players
export async function getAuthNicknames(apiUrl: string, auths: string[]): Promise<{ auth: string; nickname: string }[]> {
  const query = auths.slice(0, 64).map((a) => "auth=" + encodeURIComponent(a)).join("&");
  const answer = await call<{ players: { auth: string; nickname: string }[] }>(apiUrl, "GET", "/v1/nicknames?" + query);
  return Array.isArray(answer?.players) ? answer.players.filter((p) => typeof p?.auth === "string" && typeof p?.nickname === "string") : [];
}

// presence: what this page is doing, and the account's two switches
export function reportPresence(apiUrl: string, state: PageState, color: string | null): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/me/presence", { body: color ? { state, color } : { state }, csrf: true });
}

export function getPrivacy(apiUrl: string): Promise<PrivacyInfo> {
  return call<PrivacyInfo>(apiUrl, "GET", "/v1/me/privacy");
}

export function setPrivacy(apiUrl: string, change: Partial<PrivacyInfo>): Promise<PrivacyInfo> {
  return call<PrivacyInfo>(apiUrl, "PUT", "/v1/me/privacy", { body: change, csrf: true });
}

// direct messages between friends (features.friends, accounts; contract "Messages")
export function sendMessage(apiUrl: string, to: string, text: string): Promise<MessageInfo> {
  return call<MessageInfo>(apiUrl, "POST", "/v1/me/messages", { body: { to, text }, csrf: true });
}

export function getConversations(apiUrl: string): Promise<ConversationsList> {
  return call<ConversationsList>(apiUrl, "GET", "/v1/me/conversations");
}

export function getConversation(apiUrl: string, userId: string, before?: number): Promise<MessageInfo[]> {
  return call<MessageInfo[]>(apiUrl, "GET", "/v1/me/conversations/" + encodeURIComponent(userId) + (before ? "?before=" + before : ""));
}

export function readConversation(apiUrl: string, userId: string): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/me/conversations/" + encodeURIComponent(userId) + "/read", { csrf: true });
}

// the account's event stream (server-sent events, the session cookie): an EventSource's address
export function streamUrl(apiUrl: string): string {
  return apiUrl + "/v1/me/stream";
}

// ---- the desktop client's sign-in (platform/desktopSignIn.ts) ----

export function createDesktopCode(apiUrl: string, redirectPort: number, codeChallenge: string): Promise<{ code: string; expiresAt: number }> {
  return call(apiUrl, "POST", "/v1/auth/desktop/codes", { body: { redirectPort, codeChallenge }, csrf: true });
}

export function exchangeDesktopCode(apiUrl: string, code: string, codeVerifier: string, redirectPort: number): Promise<{ sessionToken: string; expiresAt: number; me: PlatformUser }> {
  return call(apiUrl, "POST", "/v1/auth/desktop/token", { body: { code, codeVerifier, redirectPort }, timeoutMs: 15000 });
}

// the fallback: a short code the player types on the site
export interface DesktopDevice {
  deviceCode: string;
  userCode: string;
  expiresAt: number;
  interval: number;
}

export function startDesktopDevice(apiUrl: string): Promise<DesktopDevice> {
  return call(apiUrl, "POST", "/v1/auth/desktop/device", { body: {}, timeoutMs: 15000 });
}

export function pollDesktopDevice(apiUrl: string, deviceCode: string): Promise<{ sessionToken: string; expiresAt: number; me: PlatformUser }> {
  return call(apiUrl, "POST", "/v1/auth/desktop/device/token", { body: { deviceCode }, timeoutMs: 15000 });
}

export function approveDesktopDevice(apiUrl: string, userCode: string, allow: boolean): Promise<null> {
  return call<null>(apiUrl, "POST", "/v1/auth/desktop/device/approve", { body: { userCode, allow }, csrf: true });
}

// in the client itself: the site's sign-in and sign-up checks, answered with a device session
export function desktopPasswordSignIn(apiUrl: string, login: string, password: string): Promise<{ sessionToken: string; expiresAt: number; me: PlatformUser }> {
  return call(apiUrl, "POST", "/v1/auth/desktop/signin", { body: { login, password }, csrf: true, timeoutMs: 15000 });
}

export function desktopRegister(apiUrl: string, body: Omit<RegisterBody, "sharedComputer">): Promise<{ sessionToken: string; expiresAt: number; me: PlatformUser }> {
  return call(apiUrl, "POST", "/v1/auth/desktop/register", { body, csrf: true, timeoutMs: 15000 });
}

// "Play as": a linked old id, or null for the handle
export function setPlayAs(apiUrl: string, gid: string | null): Promise<null> {
  return call<null>(apiUrl, "PUT", "/v1/me/play-as", { body: { gid }, csrf: true });
}

// ---- tournaments ----

const tourPath = (slug: string) => "/v1/tournaments/" + encodeURIComponent(slug);
const teamPath = (slug: string, teamId: string) => tourPath(slug) + "/teams/" + encodeURIComponent(teamId);

export function getTournaments(apiUrl: string): Promise<TournamentList> {
  return call<TournamentList>(apiUrl, "GET", "/v1/tournaments");
}

export function getTournament(apiUrl: string, slug: string): Promise<TournamentDetail> {
  return call<TournamentDetail>(apiUrl, "GET", tourPath(slug));
}

// the event's public change stream (server-sent events, no session)
export function tournamentStreamUrl(apiUrl: string, slug: string): string {
  return apiUrl + tourPath(slug) + "/stream";
}

export function getMyTeam(apiUrl: string, slug: string): Promise<MyTeam> {
  return call<MyTeam>(apiUrl, "GET", tourPath(slug) + "/my-team");
}

export function registerTeam(apiUrl: string, slug: string, body: TeamBody): Promise<{ team: Team; claimUrl: string }> {
  return call(apiUrl, "POST", tourPath(slug) + "/teams", { body, csrf: true });
}

// the team as it is now (the captain, until check-in closes)
export function updateTeam(apiUrl: string, slug: string, teamId: string, body: TeamBody): Promise<Team> {
  return call<Team>(apiUrl, "PUT", teamPath(slug, teamId), { body, csrf: true });
}

export function requestTeamChange(apiUrl: string, slug: string, teamId: string, text: string): Promise<null> {
  return call<null>(apiUrl, "POST", teamPath(slug, teamId) + "/change-requests", { body: { text }, csrf: true });
}

export function checkInTeam(apiUrl: string, slug: string, teamId: string): Promise<Team> {
  return call<Team>(apiUrl, "POST", teamPath(slug, teamId) + "/check-in", { csrf: true });
}

export function getClaim(apiUrl: string, token: string): Promise<ClaimInfo> {
  return call<ClaimInfo>(apiUrl, "GET", "/v1/tournaments/claim/" + encodeURIComponent(token));
}

export function claimEntry(apiUrl: string, token: string, rosterEntryId: string): Promise<ClaimInfo> {
  return call<ClaimInfo>(apiUrl, "POST", "/v1/tournaments/claim/" + encodeURIComponent(token), { body: { rosterEntryId }, csrf: true });
}

// ADD A PLAYER: one more roster entry (a sub past the team's target), from registration until the event is
// finished. 201 { team, claimUrl }; 400 bad_player_name, bad_gid, duplicate_player; 409 team_full, closed
// `who` (returning players): the account to link at once; 400 unknown_player, 409 already_on_team
export function addPlayer(apiUrl: string, slug: string, teamId: string, body: PlayerInput): Promise<{ team: Team; claimUrl: string }> {
  return call(apiUrl, "POST", teamPath(slug, teamId) + "/players", { body, csrf: true });
}

// ---- returning players ----

// find a player by nickname, handle or auth (q 2 to 32 characters; slug: mark who is in that event already)
export function searchPlayers(apiUrl: string, q: string, slug: string | null, signal?: AbortSignal): Promise<PlayerSearch> {
  const query = "q=" + encodeURIComponent(q) + (slug ? "&slug=" + encodeURIComponent(slug) : "");
  return call<PlayerSearch>(apiUrl, "GET", "/v1/tournaments/players/search?" + query, { signal });
}

// the caller's last team as captain, to fill SIGN UP A TEAM (404 none: there is none)
export function getPreviousTeam(apiUrl: string, slug: string): Promise<PreviousTeam> {
  return call<PreviousTeam>(apiUrl, "GET", tourPath(slug) + "/teams/previous");
}

// a player the captain added: OK (the notice goes), or LEAVE TEAM (the claim and the gid go; 409 captain_entry, closed)
export function confirmAdded(apiUrl: string, slug: string, teamId: string): Promise<Me> {
  return call<Me>(apiUrl, "POST", teamPath(slug, teamId) + "/players/me/confirm", { csrf: true });
}

export function leaveTeam(apiUrl: string, slug: string, teamId: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", teamPath(slug, teamId) + "/players/me", { csrf: true });
}

// a captain's RELEASE: a teammate's claimed name is free again, to claim from another device (409 captain_entry: the captain's own)
export function releaseClaim(apiUrl: string, slug: string, teamId: string, entryId: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", teamPath(slug, teamId) + "/claims/" + encodeURIComponent(entryId), { csrf: true });
}

// team managers: the captain or a manager makes a claimed teammate a manager, or takes it back
// (409 not_claimed, last_manager: nobody else would keep the team's rights)
export function setManager(apiUrl: string, slug: string, teamId: string, entryId: string, on: boolean): Promise<null> {
  return call<null>(apiUrl, on ? "POST" : "DELETE", teamPath(slug, teamId) + "/managers/" + encodeURIComponent(entryId), { csrf: true });
}

export function joinFreeAgents(apiUrl: string, slug: string, body: FreeAgentBody): Promise<Me> {
  return call<Me>(apiUrl, "POST", tourPath(slug) + "/free-agents", { body, csrf: true });
}

export function checkInFreeAgent(apiUrl: string, slug: string): Promise<Me> {
  return call<Me>(apiUrl, "POST", tourPath(slug) + "/free-agents/me/check-in", { csrf: true });
}

// 201: the invite (it expires when check-in closes)
export function inviteFreeAgent(apiUrl: string, slug: string, teamId: string, freeAgentId: string): Promise<Invite> {
  return call<Invite>(apiUrl, "POST", teamPath(slug, teamId) + "/invites", { body: { freeAgentId }, csrf: true });
}

// JOIN answers the caller's part (Me), NO THANKS nothing (204)
export function answerInvite(apiUrl: string, slug: string, inviteId: string, accept: boolean): Promise<Me | null> {
  return call<Me | null>(apiUrl, "POST", tourPath(slug) + "/invites/" + encodeURIComponent(inviteId) + (accept ? "/accept" : "/decline"), { csrf: true });
}

// ---- match day ----

const matchPath = (slug: string, matchId: string) => tourPath(slug) + "/matches/" + encodeURIComponent(matchId);

// the events the caller plays in (empty with no session)
export function getMyTournaments(apiUrl: string): Promise<MyEvents> {
  return call<MyEvents>(apiUrl, "GET", "/v1/tournaments/mine");
}

// a ticket for one of the match's rooms. 403 not_in_match, 409 no_room, 503 room_unavailable (+ retryAfter)
export function joinMatch(apiUrl: string, slug: string, matchId: string, room: RoomPick, latencies?: Record<string, number>): Promise<MatchJoin> {
  return call<MatchJoin>(apiUrl, "POST", matchPath(slug, matchId) + "/join", { body: latencies ? { room, latencies } : { room }, csrf: true });
}

// WATCH LIVE: a spectator's way into the match's room (409 no_room, 404 not_found)
export function watchMatch(apiUrl: string, slug: string, matchId: string): Promise<MatchWatch> {
  return call<MatchWatch>(apiUrl, "POST", matchPath(slug, matchId) + "/watch", { csrf: true });
}

// a captain's USE BACKUP (on), or the vote taken back (off)
export function voteBackup(apiUrl: string, slug: string, matchId: string, on: boolean): Promise<null> {
  return call<null>(apiUrl, on ? "POST" : "DELETE", matchPath(slug, matchId) + "/use-backup", { csrf: true });
}

// CALL ORGANISER: 201 { id }; 409 help_open (one open request each)
export function askHelp(apiUrl: string, slug: string, matchId: string | null, text: string): Promise<{ id: string }> {
  return call<{ id: string }>(apiUrl, "POST", tourPath(slug) + "/help", { body: matchId ? { matchId, text } : { text }, csrf: true });
}

export function cancelHelp(apiUrl: string, slug: string, id: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", tourPath(slug) + "/help/" + encodeURIComponent(id), { csrf: true });
}

// ---- past events, team pages, replays ----

// finished events, newest first (the archive too); pageSize at most 50
export function getHistory(apiUrl: string, page: number, pageSize = 50): Promise<HistoryPage> {
  return call<HistoryPage>(apiUrl, "GET", "/v1/tournaments/history?page=" + page + "&pageSize=" + pageSize);
}

export function getTeamPage(apiUrl: string, key: string): Promise<TeamPage> {
  return call<TeamPage>(apiUrl, "GET", "/v1/tournaments/teams/" + encodeURIComponent(key));
}

// asks to own an unowned team (accounts only: 403 account_needed; 409 owned, claim_open)
export function claimTeamPage(apiUrl: string, key: string, text: string): Promise<{ id: string }> {
  return call<{ id: string }>(apiUrl, "POST", "/v1/tournaments/teams/" + encodeURIComponent(key) + "/claims", { body: { text }, csrf: true });
}

export function getMatchReplays(apiUrl: string, slug: string, matchId: string): Promise<ReplayIndex> {
  return call<ReplayIndex>(apiUrl, "GET", tourPath(slug) + "/matches/" + encodeURIComponent(matchId) + "/replays");
}

// ---- a Discord Activity (src/discord.ts) ----

export interface DiscordActivitySession {
  accessToken: string; // Discord's, for the SDK's authenticate()
  sessionToken: string; // ours: the bearer session (setBearer)
  expiresAt: string;
  me: PlatformUser;
}

// Discord's authorization code (and its PKCE verifier) for a platform session as that
// Discord user: their account, made the first time
export function discordActivitySignIn(apiUrl: string, code: string, codeVerifier: string, page?: string): Promise<DiscordActivitySession> {
  return call<DiscordActivitySession>(apiUrl, "POST", "/v1/auth/discord-activity" + pageQuery(page), { body: codeVerifier ? { code, codeVerifier } : { code }, csrf: true, timeoutMs: 15000 });
}

// ---- the account's saved settings (contract "Saved settings"; settings/configSync.ts drives it) ----

export type ConfigRead = { status: "ok"; text: string; version: number } | { status: "forbidden" };
export type ConfigWrite = { status: "ok"; version: number } | { status: "conflict"; version: number } | { status: "forbidden" };

// version 0 and empty text: nothing saved yet. 403: a guest has no saved settings
export async function getMyConfig(apiUrl: string): Promise<ConfigRead> {
  try {
    const answer = await call<{ text?: unknown; version?: unknown }>(apiUrl, "GET", "/v1/me/config", { timeoutMs: 8000 });
    const version = Number(answer?.version);
    if (typeof answer?.text !== "string" || !Number.isSafeInteger(version) || version < 0) throw new PlatformError("GET /v1/me/config: bad answer", 0);
    return { status: "ok", text: answer.text, version };
  } catch (e) {
    if (e instanceof PlatformError && e.status === 403) return { status: "forbidden" };
    throw e;
  }
}

// replaces the version named (0: none saved yet). 409: the account has another version (its number is in the answer)
export async function putMyConfig(apiUrl: string, text: string, version: number, keepalive = false): Promise<ConfigWrite> {
  try {
    const answer = await call<{ version?: unknown }>(apiUrl, "PUT", "/v1/me/config", {
      body: { text },
      csrf: true,
      timeoutMs: 8000,
      headers: { "If-Match": '"' + version + '"' },
      keepalive
    });
    const next = Number(answer?.version);
    return { status: "ok", version: Number.isSafeInteger(next) ? next : version + 1 };
  } catch (e) {
    if (e instanceof PlatformError && e.status === 403) return { status: "forbidden" };
    if (e instanceof PlatformError && e.status === 409) {
      const current = Number(e.problem.version);
      return { status: "conflict", version: Number.isSafeInteger(current) && current >= 0 ? current : -1 };
    }
    throw e;
  }
}

// ---- player replays: 404 replays_off while the platform has them off

// a binary answer (a replay pack): the same session, headers and errors as call()
async function callBytes(apiUrl: string, path: string, timeoutMs = 30000, cache: RequestCache = "no-store"): Promise<ArrayBuffer> {
  const abort = new AbortController();
  const timer = window.setTimeout(() => abort.abort(), timeoutMs);
  const headers: Record<string, string> = {};
  if (bearer) headers["Authorization"] = "Bearer " + bearer;
  let response: Response;
  try {
    response = await fetch(apiUrl + path, { method: "GET", credentials: "include", cache, headers, signal: abort.signal });
    if (!response.ok) {
      const problem = await problemOf(response);
      throw new PlatformError("GET " + path + ": HTTP " + response.status + (problem.code ? " " + problem.code : ""), response.status, problem.code, problem.errors, problem.retryAfter, problem.raw);
    }
    return await response.arrayBuffer();
  } catch (e) {
    if (e instanceof PlatformError) throw e;
    throw new PlatformError("GET " + path + ": " + (abort.signal.aborted ? "timeout" : String(e)), 0);
  } finally {
    window.clearTimeout(timer);
  }
}

// pickup: the player's pickup matches ({match, team, won}; null or missing while pickup replays are off)
export function getRecentGames(apiUrl: string): Promise<{ sessions: ServerSession[]; pickup?: unknown[] | null }> {
  return call(apiUrl, "GET", "/v1/me/recent-games", { timeoutMs: 8000 });
}

export function getRecentGame(apiUrl: string, sessionId: number): Promise<ServerSessionDetail> {
  return call(apiUrl, "GET", "/v1/me/recent-games/" + sessionId, { timeoutMs: 8000 });
}

export function getRecentGamePack(apiUrl: string, sessionId: number): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/me/recent-games/" + sessionId + "/pack");
}

export function getRoundPack(apiUrl: string, roundId: number): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/replays/rounds/" + roundId + "/pack");
}

// a round's view file: the players' own views this viewer may see (404 no_views: none)
export function getRoundViews(apiUrl: string, roundId: number): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/replays/rounds/" + roundId + "/views");
}

export function getSharedRoundViews(apiUrl: string, token: string, roundId: number): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/replays/shared/" + encodeURIComponent(token) + "/rounds/" + roundId + "/views");
}

export function getClipViews(apiUrl: string, token: string): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/clips/by-token/" + encodeURIComponent(token) + "/views");
}

// "Show my view in replays": other viewers may load the player's own view of their rounds and clips
export function setReplayView(apiUrl: string, on: boolean): Promise<null> {
  return call<null>(apiUrl, "PUT", "/v1/me/replay-view", { body: { showViewInReplays: on }, csrf: true });
}

export function shareReplay(apiUrl: string, what: { sessionId: number } | { roundId: number }): Promise<{ token: string; url: string }> {
  return call(apiUrl, "POST", "/v1/replays/share", { body: what, csrf: true, timeoutMs: 8000 });
}

export function getReplayShares(apiUrl: string): Promise<{ shares: ReplayShare[] }> {
  return call(apiUrl, "GET", "/v1/me/replay-shares", { timeoutMs: 8000 });
}

export function deleteReplayShare(apiUrl: string, token: string): Promise<null> {
  return call(apiUrl, "DELETE", "/v1/replays/shared/" + encodeURIComponent(token), { csrf: true });
}

// a share link's pack: no sign-in, no chat
export function getSharedReplay(apiUrl: string, token: string): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/replays/shared/" + encodeURIComponent(token));
}

// ---- pickup matches: public, no sign-in, a per-IP limit (429); 404 while the platform has them off

export function getPickupMatches(apiUrl: string, query: string): Promise<unknown> {
  return call(apiUrl, "GET", "/v1/replays/pickup" + query, { timeoutMs: 8000 });
}

export function getPickupMatch(apiUrl: string, matchId: string): Promise<unknown> {
  return call(apiUrl, "GET", "/v1/replays/pickup/" + encodeURIComponent(matchId), { timeoutMs: 8000 });
}

export function getPickupPack(apiUrl: string, matchId: string, version: string | null): Promise<ArrayBuffer> {
  // with its version the pack is immutable and the browser may keep it; a match converted again has a new version
  const v = version ? "?v=" + encodeURIComponent(version) : "";
  return callBytes(apiUrl, "/v1/replays/pickup/" + encodeURIComponent(matchId) + "/pack" + v, 30000, "default");
}

// ---- clips: 404 on every endpoint while the platform has clips off

export function postClip(apiUrl: string, body: Record<string, unknown>): Promise<unknown> {
  return call(apiUrl, "POST", "/v1/clips", { body, csrf: true, timeoutMs: 10000 });
}

// a device round's clip: the clip's JSON and the round file (.rcgr) in one multipart request
export function postDeviceClip(apiUrl: string, clip: Record<string, unknown>, round: ArrayBuffer, view?: ArrayBuffer | null): Promise<unknown> {
  const form = new FormData();
  form.append("clip", new Blob([JSON.stringify(clip)], { type: "application/json" }), "clip.json");
  form.append("round", new Blob([round], { type: "application/octet-stream" }), "round.rcgr");
  // the player's own view of the round: the platform keeps it and shows it to others only with their setting on
  if (view && view.byteLength) form.append("view", new Blob([view], { type: "application/octet-stream" }), "round.view");
  return call(apiUrl, "POST", "/v1/clips", { form, csrf: true, timeoutMs: 30000 });
}

export function getMyClips(apiUrl: string): Promise<unknown> {
  return call(apiUrl, "GET", "/v1/me/clips", { timeoutMs: 8000 });
}

export function patchClip(apiUrl: string, id: string, change: Record<string, unknown>): Promise<unknown> {
  return call(apiUrl, "PATCH", "/v1/clips/" + encodeURIComponent(id), { body: change, csrf: true });
}

export function deleteClip(apiUrl: string, id: string): Promise<null> {
  return call(apiUrl, "DELETE", "/v1/clips/" + encodeURIComponent(id), { csrf: true });
}

// a clip's link: no sign-in, a per-IP limit
export function getClipByToken(apiUrl: string, token: string): Promise<unknown> {
  return call(apiUrl, "GET", "/v1/clips/by-token/" + encodeURIComponent(token), { timeoutMs: 8000 });
}

// the clip's one round as a pack; with its version the browser may keep it
export function getClipPack(apiUrl: string, token: string, version: string | null): Promise<ArrayBuffer> {
  const v = version ? "?v=" + encodeURIComponent(version) : "";
  return callBytes(apiUrl, "/v1/clips/by-token/" + encodeURIComponent(token) + "/pack" + v, 30000, version ? "default" : "no-store");
}

// a clip's whole round ("watch the rest"), as a pack; 404 once it is gone
export function getClipRound(apiUrl: string, token: string): Promise<ArrayBuffer> {
  return callBytes(apiUrl, "/v1/clips/by-token/" + encodeURIComponent(token) + "/round", 30000, "default");
}

// Keep: a session's or a round's rounds stay past 7 days (429 kept_full at the cap)
export function postKept(apiUrl: string, what: { sessionId: number } | { roundId: number }): Promise<unknown> {
  return call(apiUrl, "POST", "/v1/me/kept", { body: what, csrf: true, timeoutMs: 8000 });
}

export function deleteKept(apiUrl: string, roundId: number): Promise<null> {
  return call(apiUrl, "DELETE", "/v1/me/kept/" + roundId, { csrf: true });
}

export function getTronstatsClips(apiUrl: string): Promise<unknown> {
  return call(apiUrl, "GET", "/v1/me/tronstats-clips", { timeoutMs: 8000 });
}

// ---- Fort4all (players sign up alone; captains draft the teams) ----

// a sign-up: the end of the list (in the check-in window it is checked in at once). 409 already_signed_up,
// name_taken, closed
export function signUp(apiUrl: string, slug: string, body: SignupBody): Promise<Me> {
  return call<Me>(apiUrl, "POST", tourPath(slug) + "/signups", { body, csrf: true });
}

// whether the Discord bot writes to me when a check-in opens; on sends a first message at once
export function discordMessages(apiUrl: string): Promise<DiscordMessagesState> {
  return call<DiscordMessagesState>(apiUrl, "GET", "/v1/me/discord-messages");
}

export function setDiscordMessages(apiUrl: string, on: boolean): Promise<DiscordMessagesState> {
  return call<DiscordMessagesState>(apiUrl, "PUT", "/v1/me/discord-messages", { body: { wanted: on }, csrf: true });
}

// WITHDRAW, until the draft starts
export function withdrawSignup(apiUrl: string, slug: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", tourPath(slug) + "/signups/me", { csrf: true });
}

// CHECK IN (on) or the check-in taken back, in the check-in window
export function checkInSignup(apiUrl: string, slug: string, on: boolean): Promise<Me | null> {
  return call<Me | null>(apiUrl, on ? "POST" : "DELETE", tourPath(slug) + "/signups/me/check-in", { csrf: true });
}

// THAT'S ME: a sign-up the organizer added (a pasted list) becomes the caller's, in its place
export function claimSignup(apiUrl: string, slug: string, id: string): Promise<Me> {
  return call<Me>(apiUrl, "POST", tourPath(slug) + "/signups/" + encodeURIComponent(id) + "/claim", { csrf: true });
}

// a captain's pick: n is the pick on the clock (409 stale when another came first, not_your_turn, not_in_pool, paused)
export function draftPick(apiUrl: string, slug: string, n: number, signupId: string): Promise<null> {
  return call<null>(apiUrl, "POST", tourPath(slug) + "/draft/picks", { body: { n, signupId }, csrf: true });
}

// a claim request taken back (THAT'S ME on a name that is not the caller's waits for the organizer)
export function cancelSignupClaim(apiUrl: string, slug: string, id: string): Promise<null> {
  return call<null>(apiUrl, "DELETE", tourPath(slug) + "/signups/" + encodeURIComponent(id) + "/claim", { csrf: true });
}

// what plays behind the home menu (platform/home.ts): the attract scene or a list of segments; always 200.
// reel=2: this page plays the list on the desktop client too (App.tsx, the list's end); the platform gives the desktop
// releases without it (up to 0.9.14, which restarted the list over and over) the scene
export const HOME_REEL = 2;
export function getHome(apiUrl: string): Promise<unknown> {
  return call<unknown>(apiUrl, "GET", "/v1/home?reel=" + HOME_REEL, { timeoutMs: 4000 });
}

// ---- saved games: a signed-in player's recorded round, to the platform

export interface SavedRoundAnswer {
  uploadId: number | null;
  roundId: number | null;
  state: "own" | "merged" | "apart" | "covered" | "too_old" | string;
  confidence: number | null; // the players whose recordings agree on the round
  stored: boolean;
}

// the round's facts (meta, the page's recordRound event without its bytes, and sentAt: this device's clock now) and the
// round file. 404: saved games are off on this platform
export function postSavedRound(apiUrl: string, meta: Record<string, unknown>, round: Uint8Array<ArrayBuffer>, view?: Uint8Array<ArrayBuffer> | null): Promise<SavedRoundAnswer> {
  const form = new FormData();
  form.append("meta", new Blob([JSON.stringify(meta)], { type: "application/json" }), "meta.json");
  form.append("round", new Blob([round], { type: "application/octet-stream" }), "round.rcgr");
  // the player's own view: the platform keeps it only while their setting is on
  if (view && view.length) form.append("view", new Blob([view], { type: "application/octet-stream" }), "round.view");
  return call<SavedRoundAnswer>(apiUrl, "POST", "/v1/me/saved-rounds", { form, csrf: true, timeoutMs: 30000 });
}
