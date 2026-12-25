// "This is me": a viewer marks one player's page as their own. The slug is kept on this
// device only (localStorage, one key) and nothing is sent anywhere; the community's film then marks that player's
// name where a chapter names them, and its end leads to their page first. Pure: the storage
// is handed in.
export const ME_KEY = "rc.year2026.me";

type Store = Pick<Storage, "getItem" | "setItem" | "removeItem">;
const SLUG = /^[\w-]{1,64}$/;

// the marked slug, null: none (or a storage that cannot be read, or something else under the key)
export function readMe(store: Store | null | undefined): string | null {
  try {
    const v = store?.getItem(ME_KEY) ?? null;
    return v && SLUG.test(v) ? v : null;
  } catch {
    return null;
  }
}

// mark a slug, or with null take the mark away; false: the storage did not take it
export function writeMe(store: Store | null | undefined, slug: string | null): boolean {
  try {
    if (!store) return false;
    if (slug === null) store.removeItem(ME_KEY);
    else if (SLUG.test(slug)) store.setItem(ME_KEY, slug);
    else return false;
    return true;
  } catch {
    return false;
  }
}

// the browser's storage, null where it is not allowed (private windows of some browsers)
export function deviceStore(): Store | null {
  try {
    return typeof localStorage === "undefined" ? null : localStorage;
  } catch {
    return null;
  }
}

// a sentence's value (a name, or names in a row: "A, B, and C") cut where the marked name stands as a whole name
export function markName(text: string, name: string | null | undefined): { text: string; me: boolean }[] {
  if (!name || !text.includes(name)) return [{ text, me: false }];
  const out: { text: string; me: boolean }[] = [];
  for (const part of text.split(/(, and | and |, )/)) {
    if (part === "") continue;
    const me = part === name;
    const last = out[out.length - 1];
    if (!me && last && !last.me) last.text += part; else out.push({ text: part, me });
  }
  return out;
}
