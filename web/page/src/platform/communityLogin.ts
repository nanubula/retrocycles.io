// Automatic login on community servers, the desktop client and the browser, never a
// guest: a server that asks for the account's own login (`handle@<communityAuthority>`, the platform's config; `handle@retrocycles.io` until upstream's `io` shorthand
// resolves) is answered with a one-time password from POST /v1/auth/community-otp (2 minutes, once). Nothing is kept:
// the password goes straight to aa.auth(), which scrambles it with the server's salt.
// When it answers without a question: the player started the login (the team bar's LOG IN, /login typed a moment ago),
// or said yes to this server earlier in the run. A request the player did not start asks first,
// in AuthPrompt's LOG IN? step, with the account named. A refused answer shows the prompt; no retry.
// The setting (Settings > Account, `rc.communityLogin`): the ID LOG IN sends. "off", "account", a linked old ID
// ("name@forums", a public ID: a preference, no password), or nothing: a linked old ID if the account has one (it keeps
// the rights server admins gave it), else the account. A linked ID's password is typed once, then
// the OS password store keeps it (keptAnswerFor). The servers said yes to are kept in memory only.
import type { LinkedIdInfo, PlatformConfig, PlatformUser } from "./types";
import { plainGid } from "./gameNames";

export const COMMUNITY_LOGIN_KEY = "rc.communityLogin";

// how long a fetched one-time password is used for a login the page started: under the platform's 2 minutes
export const PENDING_MS = 100_000;

// the login a community server sees for this account; null for guests and without an account
export function communityLoginOf(user: PlatformUser | null, config: PlatformConfig | null): string | null {
  if (!user || user.isGuest || !config) return null;
  const authority = (config.communityAuthority || config.authority || "").trim();
  return authority ? user.handle + "@" + authority : null;
}

export type CommunityChoice = { kind: "account"; login: string } | { kind: "linked"; login: string } | { kind: "off" };

// the ID LOG IN uses, from the setting, the account's own login and its linked old IDs (oldest first). A stored ID the
// account no longer has (unlinked, another account on this computer) counts as no choice
export function communityChoiceOf(stored: string | null, account: string | null, linked: readonly LinkedIdInfo[] | null): CommunityChoice {
  if (stored === "off") return { kind: "off" };
  if (stored === "account" && account) return { kind: "account", login: account };
  const ids = linked ?? [];
  const picked = stored && stored !== "account" ? ids.find((l) => l.gid.toLowerCase() === stored.toLowerCase()) : undefined;
  if (picked) return { kind: "linked", login: picked.gid };
  const old = ids.find((l) => l.playAs) ?? ids[0];
  if (old) return { kind: "linked", login: old.gid };
  return account ? { kind: "account", login: account } : { kind: "off" };
}

// The desktop client's "play as" (PUT /v1/me/play-as: the ID the login token shows our rooms and trusted servers) for
// the choice the page shows, or null when the platform has it already. Selecting an ID sets it (Profile chooseLogin);
// a choice that comes by itself must set it too: a first link with nothing chosen shows the new ID in use, and a token
// that still showed the account made the next login the account's, until the player selected the ID again. "off"
// changes nothing
export function playAsWanted(choice: CommunityChoice, linked: readonly LinkedIdInfo[] | null): { gid: string | null } | null {
  if (!linked || choice.kind === "off") return null;
  const now = linked.find((l) => l.playAs)?.gid ?? null;
  if (choice.kind === "account") return now === null ? null : { gid: null };
  return now !== null && now.toLowerCase() === choice.login.toLowerCase() ? null : { gid: choice.login };
}

const escapeRe = (s: string) => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");

// The request is for that login. A stock server splits `name@authority` and sends only the name (ePlayer.cpp
// se_RequestLogin); the authority is in its message ("Login with Authority retrocycles.io", in the server's language).
// So: the whole login, or the name (any case) with either the page's own /login a moment ago (`sentByPage`) or the
// authority named in the message as a word.
export function asksFor(request: { username: string; serverMessage: string }, login: string, sentByPage: boolean): boolean {
  const at = login.lastIndexOf("@");
  if (at <= 0) return false;
  const name = login.slice(0, at).toLowerCase();
  const authority = login.slice(at + 1).toLowerCase();
  const user = request.username.trim().toLowerCase();
  if (user === login.toLowerCase()) return true;
  if (user !== name) return false;
  return sentByPage || new RegExp("(^|[\\s@'\"(])" + escapeRe(authority) + "(?=$|[\\s,;:!?'\")]|\\.(\\s|$))", "i").test(request.serverMessage);
}

export interface PendingLogin {
  login: string;
  password: string;
  at: number;
}

export type AuthAnswer = "auto" | "ask" | "prompt";

// what to do with a password request: answer it at once with a one-time password ("auto"), ask whether to log in as
// the account ("ask", AuthPrompt's first step names it), or the plain prompt (another id, a refused answer, setting off)
export function answerFor(
  request: { username: string; serverMessage: string; failed: boolean },
  login: string | null,
  on: boolean,
  sentByPage: boolean, // the page sent /login for the account a moment ago (LOG IN)
  started: boolean, // the player started it: LOG IN, or /login typed a moment ago
  approved: boolean // the player said yes to this server earlier in the run
): AuthAnswer {
  if (!on || !login || request.failed || !asksFor(request, login, sentByPage)) return "prompt";
  return started || approved ? "auto" : "ask";
}

// A login the desktop client's OS password store keeps ("Remember on this computer", a linked old ID such
// as name@forums): the game no longer answers from the store by itself, the page does, by the same rule as the account.
// Answered at once when the player started it (/login typed a moment ago) or said yes to this server in the run;
// asked about first otherwise; a refused answer shows the prompt.
// At most once at once per server and name in a run (`tried`): a stock server does not tell the client that a login
// failed, nor ask again, and the store keeps what was typed before the server checked it. A wrong kept password would
// otherwise be sent at each /login with no prompt; the ask step has "type the password".
// `wanted`: the name of the player's last /login (the part before "@"), if it named one. A server that asks for another
// kept name is asked about first: the server chooses the name in its request.
// `refused`: a server said "Login failed" to the kept password of this name in this run. It can be an old one (the
// password was changed since): the prompt asks for it, with "remember" ticked, so the new one replaces it.
export function keptAnswerFor(
  request: { username: string; failed: boolean; stored?: boolean },
  started: boolean,
  approved: boolean,
  tried = false,
  wanted: string | null = null,
  refused = false,
): AuthAnswer {
  if (request.failed || !request.stored || refused) return "prompt";
  if (wanted !== null && wanted.toLowerCase() !== request.username.toLowerCase()) return "ask";
  return (started || approved) && !tried ? "auto" : "ask";
}

// The request is for a login at the platform's own community authority (`authority`: the config's communityAuthority, else
// its authority), also with nobody signed in: the server names that authority in its message, or asks for the whole login.
// Its passwords are one-time passwords and game passwords, never the account password, and never kept: the OS store keys a
// login by the name the server sends and the method (ePlayer.cpp se_LoginStoreKey), with no authority, so a kept password
// for that name is another ID's (name@forums: the same name and method, md5 with no prefix or suffix).
export function ownAuthorityRequest(request: { username: string; serverMessage: string }, authority: string | null | undefined): boolean {
  const a = (authority ?? "").trim();
  if (!a) return false;
  const user = request.username.trim();
  const at = user.lastIndexOf("@");
  return asksFor(request, (at > 0 ? user.slice(0, at) : user) + "@" + a, false);
}

// The name a typed "/login name@authority" asks for, without the authority. Null when it names none: a bare "/login",
// and "/login X" without "@", which a server reads as the authority X for the player's own name. The server takes the
// rest of the line (ePlayer.cpp LogIn: ReadLine, end blanks cut), so a name may have blanks: "/login Blue Comet@forums".
export function loginNameOf(text: string): string | null {
  const m = /^\s*\/login\s+(.*?)\s*$/i.exec(text);
  if (!m) return null;
  const at = m[1].lastIndexOf("@");
  return at > 0 ? m[1].slice(0, at) : null;
}

// The /login line for an ID as the platform lists it (`Blue\_Comet@forums`): the server asks the authority for the name
// as typed and escapes it itself (gameNames.ts), so the line has the plain name
export function loginLineOf(gid: string): string {
  return "/login " + plainGid(gid);
}

// Whether the page logs in at a join to a community server (every server, also one that lets anyone play). A server
// that needs a login (it said so before, or keeps the player off a team): always. One that lets anyone play: not where the server said it checks no global IDs; the account, and a linked old ID only where a password can
// be kept (the desktop client's OS store: the browser would ask at each join) and the player did not say NOT NOW to its
// password at such a server in this run
export function joinLoginWanted(s: { needsLogin: boolean; noGlobalIds: boolean; choice: CommunityChoice["kind"]; canKeep: boolean; declined: boolean }): boolean {
  if (s.choice === "off") return false;
  if (s.needsLogin) return true;
  if (s.noGlobalIds) return false;
  return s.choice === "account" || (s.canKeep && !s.declined);
}

// A login the game did not send (aa.login false: a server older than 0.2.8, a password request waiting, no player yet):
// "wait" while a request waits (its prompt is the login); the page's own login at a join ends ("failed": the team step
// shows LOG IN), never a chat with "/login name@forums" in it; the player's own LOG IN, or a client with no aa.login, gets
// the chat with the /login line
export type RefusedLoginStep = "chat" | "failed" | "wait";
export function refusedLoginStep(s: { auto: boolean; hasLogin: boolean; requestWaiting: boolean }): RefusedLoginStep {
  if (!s.hasLogin) return "chat";
  if (s.requestWaiting) return "wait";
  return s.auto ? "failed" : "chat";
}

export type TeamStepKind = "teams" | "account" | "logging" | "login";

// The team step (TeamBar.tsx) on a community server, the same in the browser and the desktop client: the login running;
// the teams once the server lets the player play; with no account (a guest, nobody signed in) and a platform that has
// accounts, the sign-in, after which the login runs by itself; else one LOG IN (the account's own, or the chat's /login
// without a platform)
export function teamStepOf(s: { loginRunning: boolean; needsLogin: boolean; accountLogin: boolean; accountsOffered: boolean }): TeamStepKind {
  if (s.loginRunning) return "logging";
  if (!s.needsLogin) return "teams";
  return s.accountLogin || !s.accountsOffered ? "login" : "account";
}

// how soon after a team change the page sends none of its own (a stock server counts a team change in its spam score)
export const TEAM_CHANGE_GAP_MS = 5000;

// After a login went through, the team the player chose meanwhile is chosen again, unless a team change went to the
// server a moment ago (that one may still be on its way; a second one adds to the spam score)
export function teamAgainWanted(lastTeamChangeAt: number, now: number): boolean {
  return now - lastTeamChangeAt >= TEAM_CHANGE_GAP_MS;
}
