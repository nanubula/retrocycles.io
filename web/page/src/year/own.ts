// Which page of the year is the signed-in player's own. The platform knows the TronStats player behind an account (their Discord login, or a game login of theirs) and answers the
// player alone. Two answers have it: the key timing's (few players have one), and "My clips" (every linked player). For the home screen's announcement
// (components/yearReady/whose.ts). Pure but for fetch.

const YEAR_HANDS = "/v1/me/year/2026/hands"; // the key timing of the signed-in player
export const MY_LINK = "/v1/me/tronstats-clips";
const SLUG = /^[\w-]{1,64}$/;
export const slugIn = (v: unknown): string | null => (typeof v === "string" && SLUG.test(v) ? v : null);

// the page of a TronStats name; a name that two players have is nobody's here
export type PageOf = (name: string) => string | null | Promise<string | null>;
export function pageIn(index: { name: string; slug: string }[], name: string): string | null {
  const same = index.filter((e) => e.name.toLowerCase() === name.toLowerCase());
  return same.length === 1 ? slugIn(same[0]!.slug) : null;
}

// null: nobody is logged in, or they have no page; undefined: no answer (in time), so nobody knows. api: the platform's address; headers: the
// session's where it is no cookie (the desktop client, a Discord Activity: platform/client.ts bearerHeaders)
export async function ownPage(o: { api: string | null | Promise<string | null>; headers?: Record<string, string>; pageOf: PageOf; ms?: number; get?: typeof fetch }): Promise<string | null | undefined> {
  const get = o.get ?? fetch, stop = new AbortController();
  let timer: ReturnType<typeof setTimeout> | undefined;
  const late = new Promise<undefined>((done) => { timer = setTimeout(() => { stop.abort(); done(undefined); }, o.ms ?? 6000); });
  const asked = async (): Promise<string | null | undefined> => {
    const api = await o.api;
    if (!api) return undefined;
    // (401: nobody is logged in, an answer as well)
    const ask = (path: string): Promise<unknown> => get(api + path, { credentials: "include", cache: "no-store", headers: o.headers ?? {}, signal: stop.signal })
      .then((r) => (r.ok ? r.json() : r.status === 401 ? null : undefined)).catch(() => undefined);
    const [keys, link] = await Promise.all([ask(YEAR_HANDS), ask(MY_LINK)]);
    const byKeys = slugIn((keys as { hands?: { slug?: unknown } } | null | undefined)?.hands?.slug);
    if (byKeys) return byKeys;
    if (link === undefined) return undefined;
    const me = link as { linked?: unknown; nickname?: unknown } | null;
    return me?.linked === true && typeof me.nickname === "string" && me.nickname ? await o.pageOf(me.nickname) : null;
  };
  try {
    return await Promise.race([asked().catch(() => undefined), late]);
  } finally {
    clearTimeout(timer);
  }
}
