// The room's chat lines as a store, read where they are drawn (ChatOverlay, GameFeed) and not through App's state: a kill
// or a chat line then renders those two and not the whole page, whose render shares the main thread with the game (a busy
// room prints several lines a second). The listeners hear after the game's frame, once for the lines of one frame.
import { useMemo, useSyncExternalStore } from "react";
import type { ChatEntry } from "./sort";

export interface ChatStore {
  get(): ChatEntry[];
  set(change: (list: ChatEntry[]) => ChatEntry[]): void;
  subscribe(fn: () => void): () => void;
}

export function createChatStore(): ChatStore {
  let list: ChatEntry[] = [];
  let due = false;
  const listeners = new Set<() => void>();
  return {
    get: () => list,
    set(change) {
      const next = change(list);
      if (next === list) return;
      list = next;
      if (due) return;
      due = true;
      setTimeout(() => {
        due = false;
        for (const fn of [...listeners]) fn();
      }, 0);
    },
    subscribe(fn) {
      listeners.add(fn);
      return () => {
        listeners.delete(fn);
      };
    }
  };
}

// the lines the overlay shows: a muted player's chat is left out, their events stay. Muted by
// name for this room (`mutes`), or through the platform (`mutedIds`: the network ids of the
// room's players whose user this player muted)
export function audible(entries: ChatEntry[], mutes: ReadonlySet<string>, mutedIds: ReadonlySet<number> = new Set()): ChatEntry[] {
  if (!mutes.size && !mutedIds.size) return entries;
  return entries.filter((e) => !(e.from && !e.from.local && (mutes.has(e.from.name.trim().toLowerCase()) || (e.from.id !== null && mutedIds.has(e.from.id)))));
}

// the audible lines, followed
export function useHeard(store: ChatStore, mutes: ReadonlySet<string>, mutedIds: ReadonlySet<number>): ChatEntry[] {
  const entries = useSyncExternalStore(store.subscribe, store.get);
  return useMemo(() => audible(entries, mutes, mutedIds), [entries, mutes, mutedIds]);
}

// someone said something after the line `seen`: a render only when the answer changes
export function useChatUnread(store: ChatStore, mutes: ReadonlySet<string>, mutedIds: ReadonlySet<number>, seen: number): boolean {
  return useSyncExternalStore(store.subscribe, () =>
    audible(store.get(), mutes, mutedIds).some((e) => e.id > seen && (e.kind === "say" || e.kind === "team" || e.kind === "whisper") && !e.from?.local)
  );
}
