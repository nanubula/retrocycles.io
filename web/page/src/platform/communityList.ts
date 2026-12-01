// The desktop client's classic list from the platform (GET /v1/servers/community): the masters' list with what each server
// answered last, kept by the platform, so the Server Browser shows it at once. The game then asks the shown servers itself,
// only for this player's ping and fresh counts. When the platform's list does not come in time, fails, is empty or is too
// old, the game asks the master servers itself, as before (requestMasterServers).

// how long the platform's list is waited for
export const COMMUNITY_LIST_WAIT_MS = 3000;
// the oldest list taken (its ageSeconds, by the platform's clock)
export const COMMUNITY_LIST_MAX_AGE_S = 600;

// a server as the game takes it (gBrowserDesktop.cpp host_master_list): as a master lists it, with what it said last
export interface CommunityServer {
  host: string;
  port: number;
  name: string;
  players: number;
  maxPlayers: number;
  release: string;
}

const text = (v: unknown, max: number): string => (typeof v === "string" ? v.slice(0, max) : "");
const count = (v: unknown): number => (typeof v === "number" && Number.isInteger(v) && v >= 0 && v < 100000 ? v : 0);

// the servers of an answer, or null when it cannot be used: not a list, too old, or no server in it
export function usableCommunityList(answer: unknown, maxAgeS = COMMUNITY_LIST_MAX_AGE_S): CommunityServer[] | null {
  if (!answer || typeof answer !== "object") return null;
  const { ageSeconds, servers } = answer as { ageSeconds?: unknown; servers?: unknown };
  if (typeof ageSeconds !== "number" || !Number.isFinite(ageSeconds) || ageSeconds < 0 || ageSeconds > maxAgeS) return null;
  if (!Array.isArray(servers)) return null;
  const list: CommunityServer[] = [];
  for (const s of servers as Record<string, unknown>[]) {
    if (!s || typeof s !== "object") continue;
    const host = text(s.address, 255).trim();
    const port = s.port;
    if (!host || typeof port !== "number" || !Number.isInteger(port) || port < 1 || port > 65535) continue;
    list.push({
      host,
      port,
      name: text(s.name, 200),
      players: count(s.players),
      maxPlayers: count(s.maxPlayers),
      release: text(s.release, 100) || text(s.version, 100),
    });
  }
  return list.length ? list : null;
}

// the platform's list within waitMs, or null: no answer in time, an error, or a list that cannot be used. get takes a
// signal that ends the request when the time is up
export async function fetchCommunityList(get: (signal: AbortSignal) => Promise<unknown>, waitMs = COMMUNITY_LIST_WAIT_MS,
  maxAgeS = COMMUNITY_LIST_MAX_AGE_S): Promise<CommunityServer[] | null> {
  const abort = new AbortController();
  let timer: ReturnType<typeof setTimeout> | undefined;
  const late = new Promise<null>((resolve) => {
    timer = setTimeout(() => {
      abort.abort();
      resolve(null);
    }, waitMs);
  });
  try {
    const answer = await Promise.race([get(abort.signal).catch(() => null), late]);
    return usableCommunityList(answer, maxAgeS);
  } finally {
    clearTimeout(timer);
  }
}
