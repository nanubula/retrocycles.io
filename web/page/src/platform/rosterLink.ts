// Returning players: a roster row linked to an
// account, a player search hit as the find list shows it, the last event's roster put into the SIGN UP A
// TEAM form, and the row as the platform takes it (`who`). No words here: the components say them.
import type { PlayerHit, PlayerInput, PreviousTeam } from "./tournamentTypes";
import { MARK_MAX, markChars } from "./tournamentRules";

// the search asks with 2 to 32 characters (the platform answers nothing for others), 300 ms after the last key
export const FIND_MIN = 2;
export const FIND_MAX = 32;
export const FIND_WAIT_MS = 300;

// the most characters of a roster name (the form's wells)
export const NAME_MAX = 24;

// the text to search for, or null: too short or too long
export function findQuery(text: string): string | null {
  const q = text.trim();
  return q.length >= FIND_MIN && q.length <= FIND_MAX ? q : null;
}

// the account a row is linked to: a search hit's, or a previous roster entry's
export interface Linked {
  who: string; // sent back as `who`
  handle: string | null;
  auths: string[];
}

// a roster row of the sign-up and change forms: the name, and either a typed name@forums (or handle) or a link
export interface RosterRow {
  name: string;
  gid: string; // typed: a name@forums, or a handle ("" none)
  link: Linked | null;
  id?: string; // EDIT TEAM: the roster entry the row shows. It goes when the row is emptied or linked to a player
}

export const EMPTY_ROW: RosterRow = { name: "", gid: "", link: null };

export function linkOf(hit: { who: string; handle: string | null; auths: string[] }): Linked {
  return { who: hit.who, handle: hit.handle, auths: [...hit.auths] };
}

// the auth a linked row shows (the primary one), and how many more it has
export function linkLabel(link: Linked): { auth: string; more: number } {
  const auth = link.auths[0] ?? link.who;
  return { auth, more: Math.max(0, link.auths.length - 1) };
}

// a hit as the list shows it: the newest nickname as its title (else the handle, else its first auth),
// the other nicknames, the handle, every auth, and where it is in the event already (null: free to pick)
export interface HitView {
  title: string;
  also: string[];
  handle: string | null;
  auths: string[];
  taken: { teamName: string | null } | null;
}

export function hitView(hit: PlayerHit): HitView {
  const names = hit.nicknames.map((n) => n.trim()).filter((n, i, all) => n && all.findIndex((x) => x.toLowerCase() === n.toLowerCase()) === i);
  const title = names[0] ?? hit.handle ?? hit.auths[0] ?? hit.who;
  return { title, also: names.slice(1), handle: hit.handle, auths: hit.auths.length ? [...hit.auths] : [hit.who], taken: hit.inEvent ?? null };
}

// a pick: the row is linked to the hit; an empty name takes the hit's newest nickname (else its handle)
export function pickInto(row: RosterRow, hit: PlayerHit): RosterRow {
  const name = row.name.trim() ? row.name : (hit.nicknames.find((n) => n.trim()) ?? hit.handle ?? "").trim().slice(0, NAME_MAX);
  return { name, gid: "", link: linkOf(hit) };
}

// the row as the platform takes it, or null for a row with nothing in it. A link sends its `who`; typed
// text with an "@" is a name@forums (`gid`, as before), other typed text a handle (`who`). With `who` the
// name can be empty: the platform puts the player's newest nickname there
export function playerInput(row: RosterRow): PlayerInput | null {
  const name = row.name.trim();
  const id = row.id && !row.link ? { id: row.id } : {};
  if (row.link) return { name, who: row.link.who };
  const typed = row.gid.trim();
  if (typed && typed.includes("@")) return name ? { name, gid: typed, ...id } : null;
  if (typed) return { name, who: typed, ...id };
  return name ? { name, ...id } : null;
}

// the SIGN UP A TEAM form, filled from the last event (GET .../teams/previous): the name, the mark, the
// colour (only one of the page's colours that no team of this event has), my own name (row 1) and the
// players, at least `rows` of them (empty ones after) and at most `maxRows`; the captain's row among the
// players (-1: row 1)
export interface FormFill {
  name: string;
  tag: string;
  colour: string;
  captainName: string;
  players: RosterRow[];
  captain: number;
}

export function fillFromPrevious(prev: PreviousTeam, opts: { rows: number; maxRows: number; colours: readonly string[]; taken: ReadonlySet<string> }): FormFill {
  const c = prev.team.colour.toLowerCase();
  const colour = opts.colours.find((x) => x.toLowerCase() === c && !opts.taken.has(c)) ?? "";
  const kept = prev.players.filter((p) => p.name.trim() || p.who).slice(0, Math.max(0, opts.maxRows));
  const players: RosterRow[] = kept.map((p) => ({ name: p.name.trim().slice(0, NAME_MAX), gid: "", link: p.who ? linkOf({ who: p.who, handle: p.handle, auths: p.auths }) : null }));
  while (players.length < opts.rows) players.push({ ...EMPTY_ROW });
  const captain = kept.findIndex((p) => p.captain === true);
  return { name: prev.team.name, tag: markChars(prev.team.tag).slice(0, MARK_MAX).join(""), colour, captainName: prev.captainName.slice(0, NAME_MAX), players, captain };
}

// a row taken out of the form: the rest move up, and the form keeps at least `rows` rows
export function removeRow(list: RosterRow[], i: number, rows: number): RosterRow[] {
  const next = list.filter((_, j) => j !== i);
  while (next.length < rows) next.push({ ...EMPTY_ROW });
  return next;
}

// the players of a sign-up or change body (TeamBody.players): every row with something in it, in order
export function rosterBody(rows: RosterRow[]): PlayerInput[] {
  return rows.map(playerInput).filter((p): p is PlayerInput => p !== null);
}

// the captain's row as the body has it (TeamBody.captainRow: its place in rosterBody), or null: row 1 (a
// `captain` of -1, or a row with nothing in it)
export function captainRowOf(rows: RosterRow[], captain: number): number | null {
  if (captain < 0 || captain >= rows.length || !playerInput(rows[captain])) return null;
  return rows.slice(0, captain).filter((r) => playerInput(r) !== null).length;
}

// the captain's row after row `i` is taken out (removeRow): that row's captain goes back to row 1
export function captainAfterRemove(captain: number, i: number): number {
  return captain === i ? -1 : captain > i ? captain - 1 : captain;
}
