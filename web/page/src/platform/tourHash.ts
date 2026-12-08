// An event page's hash: its match (#match-<id>) or its replay (#watch-<id>), and a shared moment of the replay,
// #watch-<id>/<recording>.<round>/<seconds>[/<player>] (the player URI-encoded: the camera follows them there).
// Pure (no page state), so tests read it as the page does.

export type TourHash =
  | { kind: "match"; matchId: string }
  | { kind: "replay"; matchId: string; rec: number; round: number; at?: { round: number; t: number; follow?: string } };

export function tourHashOf(hash: string): TourHash | null {
  const sub = /^#(match|watch)-([\w-]{1,80})(?:\/(\d{1,3})\.(\d{1,4})\/(\d{1,6})(?:\/([^/]{1,120}))?)?$/.exec(hash);
  if (!sub) return null;
  if (sub[1] === "match") return sub[3] ? null : { kind: "match", matchId: sub[2] };
  if (!sub[3]) return { kind: "replay", matchId: sub[2], rec: -1, round: 0 };
  const round = Number(sub[4]);
  let follow: string | undefined;
  try {
    follow = sub[6] ? decodeURIComponent(sub[6]).slice(0, 40) || undefined : undefined;
  } catch {
    follow = undefined; // a broken escape: the moment without a player
  }
  return { kind: "replay", matchId: sub[2], rec: Number(sub[3]), round, at: { round, t: Number(sub[5]), ...(follow ? { follow } : {}) } };
}

// the hash of a replay's moment (none: the whole replay)
export function watchHash(matchId: string, rec: number, at?: { round: number; t: number; follow?: string }): string {
  return "#watch-" + matchId + (at ? "/" + rec + "." + at.round + "/" + at.t + (at.follow ? "/" + encodeURIComponent(at.follow) : "") : "");
}
