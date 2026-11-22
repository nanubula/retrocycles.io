// Sharing a clip outside the page: the rules alone, no DOM, so the tests read them.
// - A Discord Activity link: https://discord.com/activities/<app id>?custom_id=clip-<token> opens the Activity, which
//   reads custom_id at launch (discord.ts) and opens straight into the clip. "replay-<token>" does the same for a
//   replay share link. The app id is the Discord app's public client id (the platform's config, or the Activity's own
//   host inside Discord); never a secret.
// - The X player card frames <root>clip/<token>?embed=1 (the platform's ClipCard): the page plays the clip alone there
//   (components/ClipEmbed.tsx).

// the platform's link tokens: 32 characters of base64url (ReplayShare.TokenLength)
const TOKEN = /^[A-Za-z0-9_-]{32}$/;

export type SharedKind = "clip" | "replay";

export interface SharedLaunch {
  kind: SharedKind;
  token: string;
}

export function isLinkToken(token: string): boolean {
  return TOKEN.test(token);
}

// an Activity launch's custom_id as a clip or a replay link; anything else (a room, nothing, a malformed token) null
export function launchOf(customId: string | null | undefined): SharedLaunch | null {
  const m = /^(clip|replay)-(.*)$/.exec(customId ?? "");
  if (!m || !isLinkToken(m[2])) return null;
  return { kind: m[1] as SharedKind, token: m[2] };
}

// the Activity's custom_id for a clip or a replay link
export function customIdOf(kind: SharedKind, token: string): string {
  return kind + "-" + token;
}

// the link that opens the Activity on a clip (or a replay); null without an app id or with a bad token
export function discordActivityLink(appId: string | null | undefined, kind: SharedKind, token: string): string | null {
  if (!appId || !/^\d{5,25}$/.test(appId) || !isLinkToken(token)) return null;
  return "https://discord.com/activities/" + appId + "?custom_id=" + encodeURIComponent(customIdOf(kind, token));
}

// the clip a page address embeds: a clip's path (/clip/<token>, also under /2/) with ?embed; else null
export function clipEmbedTokenOf(path: string, search: string): string | null {
  if (!new URLSearchParams(search).has("embed")) return null;
  const m = /\/clip\/([A-Za-z0-9_-]{32})\/?$/.exec(path);
  return m ? m[1] : null;
}

// a clip link's token, from a link the page made (<root>clip/<token>)
export function clipTokenOfLink(link: string): string | null {
  const m = /\/clip\/([A-Za-z0-9_-]{32})\/?(?:[?#].*)?$/.exec(link);
  return m ? m[1] : null;
}
