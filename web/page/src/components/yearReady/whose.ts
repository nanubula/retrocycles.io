// Who is told that the year review is ready, and which film is theirs.
//
// The switch is a file of the year's data: /2026/data/who.json. While the site does not have it there is no word of
// the review on the home screen, and with it the announcement is on, for the page and
// for every desktop client that has this code, whenever that one was made. The site lets the client read this file.
import { ownPage, slugIn } from "../../year/own";
import { deviceStore, readMe } from "../../year/me";

// what the home screen does with the answer. known: somebody who has played before gets the announcement, once a device; anybody else the
// cell alone, the way to everyone's film ("when not logged in I don't see anything about 2026 for the community").
// now: where it is already (a visitor who signs in had the cell). look: ?announce=1
export function nextPhase<P extends string>(now: P | "off" | "cell" | "wait", o: { known: boolean; told: boolean; look: boolean }): P | "off" | "cell" | "wait" {
  if (!o.known && !o.look) return "cell";
  if (now === "off") return o.look || !o.told ? "wait" : "cell";
  return now === "cell" && o.known && !o.told ? "wait" : now;
}

// how it names the player: a name the game gave ("Player 1", the desktop client's first) is nobody's
export const yearName = (name: string, handle: string | null): string => (handle && /^(player ?\d*)?$/i.test(name.trim()) ? handle : name);

// the device holds games played on it (platform/localGames.ts HAS_GAMES_KEY)
export function playedOnDevice(store = deviceStore()): boolean {
  try { return store?.getItem("rc.hasRecentGames") === "1"; } catch { return false; }
}
export const YEAR_KEY = "rc.year2026.told"; // on this device: the announcement was seen
export const PAGE_KEY = "rc.year2026.page"; // on this device: whose page the account has

// ?announce=1: the animation again, for a look at it (the test slot and the dev server)
export const yearAgain = (root: string, search: string, dev: boolean): boolean => (dev || /\/2\/?$/.test(root)) && new URLSearchParams(search).get("announce") === "1";

type Store = ReturnType<typeof deviceStore>;
export function wasTold(store: Store): boolean {
  // (a device that keeps nothing would show it at every visit: there the cell alone)
  try { return !store || store.getItem(YEAR_KEY) === "1"; } catch { return true; }
}
export function noteTold(store: Store): void {
  try { store?.setItem(YEAR_KEY, "1"); } catch { /* the cell stays */ }
}

// who.json: the pickup players' pages by their TronStats name in small letters (none for a name that two have), and the browser players'
// pages by their handle in small letters (not by the page's name: "no_aces" and "no.aces" are two players)
export interface Who { players: Record<string, unknown>; browser: Record<string, unknown> }
export async function readWho(base: string, get: typeof fetch = fetch): Promise<Who | null> {
  try {
    const r = await get(base + "/2026/data/who.json", { credentials: "omit" });
    const w = r.ok ? ((await r.json()) as Partial<Who> | null) : null;
    const map = (v: unknown): v is Record<string, unknown> => typeof v === "object" && v !== null && !Array.isArray(v);
    return w && map(w.players) && map(w.browser) ? { players: w.players, browser: w.browser } : null;
  } catch { return null; }
}

const pageOf = (list: Record<string, unknown>, name: string): string | null => (Object.hasOwn(list, name.toLowerCase()) ? slugIn(list[name.toLowerCase()]) : null);

// the player's own film; slug null: none that we know of (then everyone's). null: no announcement now (the review is not out, or the platform did
// not answer: the next visit asks again). In this order: the page they marked as theirs, the account's own page (year/own.ts: the platform knows
// the TronStats player behind it), the browser player's page of their handle. Never by a name alone. handle: null for a guest, whom no other site knows
export interface YearAsk { base: string; api: string | null; headers?: Record<string, string>; handle: string | null; store: Store; get?: typeof fetch }
export async function ownYear(o: YearAsk): Promise<{ slug: string | null } | null> {
  const get = o.get ?? fetch, who = await readWho(o.base, get);
  if (!who) return null;
  const marked = readMe(o.store);
  if (marked) return { slug: marked };
  if (!o.handle) return { slug: null };
  const kept = keptPage(o.store, o.handle);
  if (kept !== undefined) return { slug: kept };
  const own = await ownPage({ api: o.api, ...(o.headers ? { headers: o.headers } : {}), pageOf: (name) => pageOf(who.players, name), get });
  if (own === undefined) return null;
  const slug = own ?? pageOf(who.browser, o.handle);
  try { o.store?.setItem(PAGE_KEY, JSON.stringify({ handle: o.handle, slug, day: today() })); } catch { /* asked again */ }
  return { slug };
}

// the answer stays on this device for the handle it was given to (a page for good, none for the day), so not every visit asks for it
const today = () => new Date().toISOString().slice(0, 10);
export function keptPage(store: Store, handle: string, day = today()): string | null | undefined {
  try {
    const k = JSON.parse(store?.getItem(PAGE_KEY) ?? "null") as { handle?: unknown; slug?: unknown; day?: unknown } | null;
    if (!k || k.handle !== handle) return undefined;
    return slugIn(k.slug) ?? (k.day === day ? null : undefined);
  } catch { return undefined; }
}

// the film's address. base: the site's (the desktop client, whose links open in the player's browser), or the page's own directory without its slash
export const yearAddress = (base: string, slug: string | null): string => base + "/2026" + (slug ? "/" + encodeURIComponent(slug) : "");
export { deviceStore };
