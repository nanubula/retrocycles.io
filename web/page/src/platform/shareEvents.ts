// The usage events of sharing and watching (analytics.ts; the contract plans/analytics-gaps-20261130.md): a link copied
// (what kind of link), a clip saved and shared, a replay watched (what kind), a tournament sign-up (its result). Codes
// only: never a token, a name or a title.
import { track } from "./analytics";

export type LinkWhat = "invite" | "clip" | "replay" | "pickup" | "moment";

// a share link went on the clipboard (or the system's share sheet): invite the in-game INVITE, clip a clip's link, replay
// a replay share link (/replay/<token>), pickup a pickup match's link, moment a link to a second of a replay (a pickup
// match's or a tournament's)
export function linkCopied(what: LinkWhat) {
  track("link_copied", { what });
}

// a clip's link copied: the link, and the clip shared that way
export function clipCopied() {
  linkCopied("clip");
  track("clip_shared", { via: "copy" });
}

// a clip saved (POST /v1/clips): its length
export function clipSaved(seconds: number) {
  track("clip_saved", { ms: Number.isFinite(seconds) && seconds > 0 ? seconds * 1000 : undefined });
}

export type WatchKind = "pickup" | "tournament" | "player" | "clip";

// what the replay viewer plays (Replay.tsx): a clip (its window loops), a pickup match (its share button links a moment of
// it), another of the player's replays (a device's session, a room's, a share link's), else a tournament's match
export function watchKindOf(local: { play?: unknown; link?: unknown } | null | undefined): WatchKind {
  if (!local) return "tournament";
  if (local.play) return "clip";
  return local.link ? "pickup" : "player";
}

// once per watch: the viewer opened on it
export function replayWatched(kind: WatchKind) {
  track("replay_watched", { kind });
}

// a tournament sign-up sent: the platform took it, or it failed
export function tournamentSignup(ok: boolean) {
  track("tournament_signup", { result: ok ? "ok" : "failed" });
}
