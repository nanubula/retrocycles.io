// Whether the chat dock may say "You and X are no longer friends" (ChatDock.tsx). A direct
// message needs a friendship, so the page's friends list can be older than the conversation: a
// desktop page (a bearer session) has no event stream to say that the friends changed and reads
// the list once a minute, and never in a game. The dock says it only when a list read after the
// conversation opened, or after their newest message came, still does not have them; until then
// it asks the list again.
import type { FriendsList } from "./types";

// the conversation, and how many lists the page had read when it opened or their newest message came
export interface GoneCheck {
  userId: string;
  reads: number;
}

// friends: in the list; ask: not in it, but the list is not newer than the check (read it again);
// gone: not in a list read after the check
export type GoneState = "friends" | "ask" | "gone";

export function friendGoneState(list: FriendsList | null, userId: string, check: GoneCheck | null, readsNow: number): GoneState {
  if (!list || list.friends.some((f) => f.user.userId === userId)) return "friends";
  if (!check || check.userId !== userId || readsNow <= check.reads) return "ask";
  return "gone";
}
