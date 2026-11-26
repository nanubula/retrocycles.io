// Sharing a clip outside the page: the rules alone, no DOM, so the tests read them.
// - A Discord Activity launch on a clip ("custom_id" clip-<token>, replay-<token> for a replay share link) opens straight
//   into it (discord.ts). The page makes no such links any more (the PLAY on the message Discord posts for one opens
//   the game, not the clip); those made before still open. A clip is shared by its page's link.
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

// the clip a page address embeds: a clip's path (/clip/<token>, also under /2/) with ?embed; else null
export function clipEmbedTokenOf(path: string, search: string): string | null {
  if (!new URLSearchParams(search).has("embed")) return null;
  const m = /\/clip\/([A-Za-z0-9_-]{32})\/?$/.exec(path);
  return m ? m[1] : null;
}
