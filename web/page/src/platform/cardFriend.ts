// ADD FRIEND on a player's card in a game (GameMenu.tsx).
// Who the player is to the platform: in an official room the account or guest its server verified (GET /v1/rooms/{id}/players,
// by network id); on another server the login the server lists for the name (GET /v1/servers/nicknames), which names an
// account when it is the account's own login (handle@<communityAuthority>, or handle@<authority>), or by a linked old ID
// (name@forums: GET /v1/me/friend-logins says the state, never the account). The room learns a
// player from its next heartbeat (10 s), so a card opened soon after a join, or by a page that just came back (the
// desktop client), asks again before it says that a player has no account.
import type { FriendsList, FriendState, RoomPlayerInfo } from "./types";

// asking: no answer yet; room: the account or guest an official room verified; handle: an account by its login on another
// server (friend: what the friends list says of it); linked: an account by the old ID it linked (login, as the server lists
// it; friend: what the platform says); guest: a guest; none: no login the platform knows (no account, a stock client, an old
// ID nobody linked)
export type FriendReach =
  | { kind: "asking" }
  | { kind: "room"; info: RoomPlayerInfo }
  | { kind: "handle"; handle: string; friend: FriendState }
  | { kind: "linked"; login: string; friend: FriendState }
  | { kind: "guest" }
  | { kind: "none" };

// the account's handle in a login, or null: only the platform's own logins ("dorian@retrocycles.io"), never a guest's or an
// account's id ("g-7f3a9c01@retrocycles"), which has no handle
export function handleOfLogin(login: string | null | undefined, authorities: readonly (string | null | undefined)[]): string | null {
  const text = (login ?? "").trim().toLowerCase();
  const at = text.lastIndexOf("@");
  if (at <= 0) return null;
  const handle = text.slice(0, at);
  const authority = text.slice(at + 1);
  if (!authorities.some((a) => a && a.trim().toLowerCase() === authority)) return null;
  if (/^g-/.test(handle) || !/^[a-z0-9_.-]{1,32}$/.test(handle)) return null;
  return handle;
}

// a login of another authority than the platform's own ("vet@forums"): it can name an account only by a link; null for the
// platform's own logins, a local login ("name@") or none
export function oldIdOfLogin(login: string | null | undefined, authorities: readonly (string | null | undefined)[]): string | null {
  const text = (login ?? "").trim();
  const at = text.lastIndexOf("@");
  if (at <= 0 || at === text.length - 1) return null;
  const authority = text.slice(at + 1).toLowerCase();
  if (authorities.some((a) => a && a.trim().toLowerCase() === authority)) return null;
  return text;
}

// what an official room's answer says of a player
export function reachOfRoom(info: RoomPlayerInfo | undefined): FriendReach {
  if (!info) return { kind: "none" };
  return info.user.isGuest ? { kind: "guest" } : { kind: "room", info };
}

// how the account relates to a handle, from its friends list (null: not read)
export function friendStateOf(list: FriendsList | null, handle: string): FriendState {
  if (!list) return "none";
  const is = (h: string) => h.toLowerCase() === handle;
  if (list.friends.some((f) => is(f.user.handle))) return "friends";
  if (list.outgoing.some((r) => is(r.user.handle))) return "outgoing";
  if (list.incoming.some((r) => is(r.user.handle))) return "incoming";
  return "none";
}

// the login a server lists for a player's name; none when two players of the game have the name
export function loginOfName(name: string, logins: readonly { name: string; auth: string | null }[], namesNow: readonly string[]): string | null {
  if (namesNow.filter((n) => n === name).length > 1) return null;
  return logins.find((l) => l.name === name)?.auth ?? null;
}
