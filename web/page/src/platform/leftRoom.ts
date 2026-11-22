// The board is a poll behind: the platform asks each server for its players every 20 s and GET /v1/servers is cached
// 10 s, so for up to about 40 s after the player left a server its line still has them in it ("it
// said I was still in there even after refreshing"). For LEFT_FRESH_MS after a leave the page takes the player's own
// names out of that server's line itself: out of its roster, and one fewer player for each name taken out.
import type { ServerEntry } from "../aa/types";

export const LEFT_FRESH_MS = 60_000;

export interface LeftRoom {
  url: string; // the room's line on the board (ServerEntry.url)
  names: string[]; // the names this computer played under there
  at: number; // when the player left (ms)
}

// the game's color codes (0xRRGGBB) out, as the names are compared (no window here: the tests run it in node)
const plain = (name: string) => name.replace(/0x[0-9a-fA-F]{6}/g, "").trim().toLowerCase();

// the list with the player out of the room they just left; the same list when there is nothing to change
export function withoutLeft(list: ServerEntry[], left: LeftRoom | null, now: number): ServerEntry[] {
  if (!left || now - left.at > LEFT_FRESH_MS || left.names.length === 0) return list;
  const mine = new Set(left.names.map(plain).filter((n) => n !== ""));
  if (mine.size === 0) return list;
  let changed = false;
  const out = list.map((s) => {
    if (s.url !== left.url || !s.lobby?.roster) return s;
    const roster = s.lobby.roster.filter((p) => p.bot || !mine.has(plain(p.name ?? "")));
    const gone = s.lobby.roster.length - roster.length;
    if (gone === 0) return s;
    changed = true;
    const humans = typeof s.lobby.humans === "number" ? Math.max(0, s.lobby.humans - gone) : s.lobby.humans;
    return { ...s, lobby: { ...s.lobby, roster, humans } };
  });
  return changed ? out : list;
}
