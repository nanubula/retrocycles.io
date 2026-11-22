// The organiser's announcement, pure (tests/announce.test.ts; types only): the event
// page's band shows it to everyone; a player who follows the event (match day: on a roster, a captain,
// a free agent) also gets it as a line in the "Your match" panel, and once as a notice on the home
// screen and the other pages, until CLOSE. What was closed is kept per event (localStorage
// rc.announceSeen: the slug and the announcement's `at`): a newer announcement shows again.
//
// The text is plain: no markdown, nothing made clickable. An https address in it is set apart as
// text the player can select and copy (one press selects it all), not a link: the box is the
// organiser's and is not reviewed, and a link a player presses from a trusted panel is the easy way
// to a fake sign-in page.
import type { Announcement, TournamentDetail } from "./tournamentTypes";

export const MAX_LENGTH = 280;

// the event's announcement, or null (none, cleared, or empty)
export function announcementOf(e: TournamentDetail | null | undefined): Announcement | null {
  const a = e?.announcement;
  if (!a || typeof a.text !== "string" || !Number.isFinite(a.at)) return null;
  const text = a.text.trim().slice(0, MAX_LENGTH);
  return text ? { text, at: a.at, by: typeof a.by === "string" ? a.by.trim() : "" } : null;
}

// does this player follow the event (a roster entry, a captain, a free agent)?
export function follows(e: TournamentDetail): boolean {
  return !!e.me && (!!e.me.teamId || !!e.me.freeAgentId);
}

export interface Notice {
  slug: string;
  event: string; // "Ladle 184"
  announcement: Announcement;
}

export type Dismissed = Record<string, number>; // slug -> the `at` closed

// the notice to show: the newest announcement of a followed event, unless it was closed
export function noticeOf(events: readonly TournamentDetail[], dismissed: Dismissed): Notice | null {
  let best: Notice | null = null;
  for (const e of events) {
    if (!follows(e) || e.state === "cancelled") continue;
    const a = announcementOf(e);
    if (!a || (dismissed[e.slug] ?? 0) >= a.at) continue;
    if (!best || a.at > best.announcement.at) best = { slug: e.slug, event: e.name, announcement: a };
  }
  return best;
}

// ---- what was closed --------------------------------------------------------------------------

export const DISMISSED_KEY = "rc.announceSeen";
const DISMISSED_MAX = 20;

export function parseDismissed(raw: string | null): Dismissed {
  try {
    const v: unknown = JSON.parse(raw ?? "{}");
    if (!v || typeof v !== "object" || Array.isArray(v)) return {};
    const out: Dismissed = {};
    for (const [k, at] of Object.entries(v as Record<string, unknown>)) if (typeof at === "number" && Number.isFinite(at)) out[k] = at;
    return keepNewest(out);
  } catch {
    return {};
  }
}

// CLOSE: this announcement (and any older one of the event) is not shown again
export function dismiss(dismissed: Dismissed, slug: string, at: number): Dismissed {
  return keepNewest({ ...dismissed, [slug]: Math.max(at, dismissed[slug] ?? 0) });
}

function keepNewest(d: Dismissed): Dismissed {
  const keys = Object.keys(d);
  if (keys.length <= DISMISSED_MAX) return d;
  const keep = keys.sort((a, b) => d[b] - d[a]).slice(0, DISMISSED_MAX);
  return Object.fromEntries(keep.map((k) => [k, d[k]]));
}

// ---- the text ---------------------------------------------------------------------------------

export interface TextPart {
  text: string;
  url: boolean; // a plain https address: shown as text to copy
}

// the text in parts: the https addresses apart (a full stop or a bracket after one stays text)
export function textParts(text: string): TextPart[] {
  const out: TextPart[] = [];
  const re = /https:\/\/[^\s<>"]+/g;
  let last = 0;
  for (const m of text.matchAll(re)) {
    let url = m[0];
    const trail = /[.,;:!?)\]}'"]+$/.exec(url);
    if (trail) url = url.slice(0, -trail[0].length);
    if (url.length <= "https://".length) continue;
    const at = m.index ?? 0;
    if (at > last) out.push({ text: text.slice(last, at), url: false });
    out.push({ text: url, url: true });
    last = at + url.length;
  }
  if (last < text.length) out.push({ text: text.slice(last), url: false });
  return out;
}
