// "show chat: only when typing" (settings/schema.ts, HUD & CHAT "chat"): the game's CHAT_ONLY_WHEN_TYPING, saved in
// user.cfg in the browser and on the desktop client. While it is 1 the players' chat at rest is not drawn in a game;
// the open panel (the chat line or the Console) shows every line, also the ones that came while the chat was hidden.
// The game applies the same rule to its own chat (src/engine/ePlayer.cpp se_ChatHidden): the classic console lines and
// the lines it draws in the page's look. The server's lines, the votes, the joins and leaves, the events and the kill
// feed (GameFeed.tsx), the center messages and the scores stay.
import type { Aa, AaConsoleEvent } from "../aa/types";
import type { ChatKind } from "./sort";

export const CHAT_ONLY_WHEN_TYPING = "CHAT_ONLY_WHEN_TYPING";

// the setting as the game has it now
export function chatOnlyWhenTyping(aa: Aa | null): boolean {
  return aa?.getConfig(CHAT_ONLY_WHEN_TYPING)?.value === "1";
}

// how often the watch reads the setting again: the page's own Settings and the account sync set it without a console line
export const WATCH_MS = 1000;

// calls fn with the setting now and again each time it changes: at once on the game's console line for it (the setting
// typed in the game's console or the Console), else at the next read. Returns the stop
export function watchChatOnlyWhenTyping(
  aa: Aa,
  fn: (on: boolean) => void,
  every: (read: () => void, ms: number) => () => void = (read, ms) => {
    const id = setInterval(read, ms);
    return () => clearInterval(id);
  }
): () => void {
  let last = chatOnlyWhenTyping(aa);
  fn(last);
  const read = () => {
    const now = chatOnlyWhenTyping(aa);
    if (now === last) return;
    last = now;
    fn(now);
  };
  const off = aa.on("console", (e: AaConsoleEvent) => {
    if (e.text.includes(CHAT_ONLY_WHEN_TYPING)) read();
  });
  const stop = every(read, WATCH_MS);
  return () => {
    off();
    stop();
  };
}

// the overlay's lines at rest are not drawn: the setting is on, a game runs (playing or spectating), the panel is
// closed and the player does not page back through the older lines (a page asked for with the scroll keys shows)
export function chatRestHidden(onlyWhenTyping: boolean, inGame: boolean, open: boolean, paged: boolean): boolean {
  return onlyWhenTyping && inGame && !open && !paged;
}

// the lines the setting hides: what a player wrote (say, team, whisper; src/tron/gHudChatSort.cpp gChatIsPlayerChat)
export function isPlayerChat(e: { kind: ChatKind }): boolean {
  return e.kind === "say" || e.kind === "team" || e.kind === "whisper";
}
