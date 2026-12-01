// The pure part of desktopLinks.ts (tests/desktopLinks.test.ts)
import { parseAddress } from "../directAddress";

// the site's paths the desktop page opens as the page itself (src/tron/gDesktopLink.c has the same routes)
export const DESKTOP_ROUTE = /^\/(?:clip\/[\w-]{8,64}|replay\/[\w-]{32}|pickup\/\d{1,18}|tournaments(?:\/teams?)?(?:\/[\w-]{1,64})?)$/;

// the desktop page's path for a pasted text that is one of the site's links (any of its pages, /2/ too), else null; a
// match link keeps its moment (?round=<n>&t=<seconds>, pickupModel.ts pickupMomentOf), so it opens at that moment
export function deepLinkOf(text: string, siteUrl: string): string | null {
  let url: URL;
  try {
    url = new URL(text.trim());
  } catch {
    return null;
  }
  const site = (() => {
    try {
      return new URL(siteUrl).host;
    } catch {
      return "";
    }
  })();
  if (!/^https?:$/.test(url.protocol) || (url.host !== site && url.host !== "retrocycles.io" && url.host !== "www.retrocycles.io")) return null;
  const m = /\/(clip\/[\w-]{8,64}|replay\/[\w-]{32}|pickup\/\d{1,18})\/?$/.exec(url.pathname);
  if (!m) return null;
  const round = url.searchParams.get("round");
  const t = url.searchParams.get("t");
  const moment = m[1].startsWith("pickup/") && (round !== null || t !== null) && /^\d{1,3}$/.test(round ?? "1") && /^\d{1,5}$/.test(t ?? "0");
  return "/" + m[1] + (moment ? "?round=" + (round ?? "1") + "&t=" + (t ?? "0") : "");
}

// ---- the links the page makes for others to open ----

// the address they start with: the site's (siteUrl) where the page's own origin means nothing to others (`elsewhere`: the
// desktop client's webview, the Discord Activity's proxy), else the page's own directory
export function linkBaseOf(elsewhere: boolean, siteUrl: string, origin: string, root: string): string {
  return elsewhere ? siteUrl.replace(/\/+$/, "") + "/" : origin + root;
}

// an invite into a room: ?join=<server id>, or ?connect=<address> for a Direct Connect room; the campaign (c=invite) and
// the sender's invite code (l=)
export function inviteUrlOf(base: string, serverId: string, inviteCode: string | null, directAddress: string | null): string {
  const url = new URL(base);
  if (directAddress) url.searchParams.set("connect", directAddress);
  else url.searchParams.set("join", serverId);
  url.searchParams.set("c", "invite");
  if (inviteCode) url.searchParams.set("l", inviteCode);
  return url.toString();
}

// a clip's link: <base>clip/<token>, with the campaign clip and the clip's number (the platform's clip id, never the token,
// which is the key to watch it: l=), so a visit it brings counts for that clip. No number (a platform that does not say
// it yet): the plain link
export function clipUrlOf(base: string, token: string, id: string | null | undefined): string {
  return base + "clip/" + token + (id && /^\d{1,18}$/.test(id) ? "?c=clip&l=" + id : "");
}

// a duel's link: ?duel=<code>
export function duelUrlOf(base: string, code: string): string {
  const url = new URL(base);
  url.searchParams.set("duel", code);
  url.searchParams.set("c", "invite");
  return url.toString();
}

// ---- invites in the desktop client (src/tron/gDesktopLink.c has the same rules) ----
// retrocycles://join/<server id>[/<invite code>] and retrocycles://connect/<host:port>[/<invite code>]; the game gives
// the page their paths (/join/..., /connect/...). A connect link only fills Direct Connect's address

// the platform's server id as its signalling gateway routes one
const SERVER_ID = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
// the platform's invite code (session.ts myInviteCode)
const INVITE_CODE = /^[a-z0-9_-]{1,32}$/;
const IPV4 = /^(?:25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(?:\.(?:25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/;
const LABEL = "[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?";
const HOST_NAME = new RegExp("^(?=.{1,253}$)" + LABEL + "(?:[.]" + LABEL + ")+$");

function ipv6(text: string): boolean {
  if (!/^[0-9A-Fa-f:.]{2,45}$/.test(text) || !text.includes(":")) return false;
  try {
    new URL("http://[" + text + "]/");
    return true;
  } catch {
    return false;
  }
}

// host:port as the app takes it: a name of two labels or more, an IPv4 address or an IPv6 address in brackets, and the
// port 1-65535 without a leading zero
export function appHostPortOk(text: string): boolean {
  const m = /^(.+):([1-9]\d{0,4})$/.exec(text);
  if (!m || Number(m[2]) > 65535) return false;
  const host = m[1];
  if (host.startsWith("[")) return host.endsWith("]") && ipv6(host.slice(1, -1));
  if (!HOST_NAME.test(host)) return false;
  return /\.\d+$/.test(host) ? IPV4.test(host) : true;
}

export type AppInvite = { join: string; code: string | null } | { connect: string; code: string | null };

// the app's link for an invite the site was opened with, null where the app's rules take none: a server id of other
// characters, an address that is no host:port (a wss:// one). The address goes as Direct Connect keeps it (port and all)
export function appInviteLink(invite: { join: string } | { connect: string }, code: string | null): string | null {
  const tail = code && INVITE_CODE.test(code) ? "/" + code : "";
  if ("join" in invite) return SERVER_ID.test(invite.join) ? "retrocycles://join/" + invite.join + tail : null;
  const parsed = parseAddress(invite.connect);
  if ("error" in parsed || parsed.kind !== "ip" || !appHostPortOk(parsed.key)) return null;
  return "retrocycles://connect/" + parsed.key + tail;
}

// the invite of a path the game gave (/join/<id>[/<code>], /connect/<host:port>[/<code>]), else null
export function inviteOfRoute(path: string): AppInvite | null {
  const m = /^\/(join|connect)\/([^/]+)(?:\/([^/]+))?\/?$/.exec(path);
  if (!m) return null;
  const code = m[3] ?? null;
  if (code !== null && !INVITE_CODE.test(code)) return null;
  if (m[1] === "join") return SERVER_ID.test(m[2]) ? { join: m[2], code } : null;
  return appHostPortOk(m[2]) ? { connect: m[2], code } : null;
}

// ---- the website: an invite link opened in a desktop computer's browser ----

// the choice before the page joins (components/AppChoice.tsx): the app's link, or null where the page joins at once (not a
// desktop computer's browser, the desktop client itself, an embed, the visitor chose "always play in the browser", or an
// invite the app's rules do not take)
export function appOfferOf(invite: { join: string } | { connect: string } | null, code: string | null, where: { browser: boolean; computer: boolean; always: boolean }): string | null {
  if (!invite || !where.browser || !where.computer || where.always) return null;
  return appInviteLink(invite, code);
}
