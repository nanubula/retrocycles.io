// Direct messages and the account's event stream (contract "Messages" and
// `GET /v1/me/stream`). One EventSource per signed-in page while the platform has friends: it
// carries every message either way (the chat overlay shows them in a game, the Friends panel's
// conversation view anywhere), tells the friends store to read again when requests or friends
// change, and keeps the unread count (the messages cell) and the conversations with their own
// unread counts (the chat dock's tabs, the Friends rows), asked again whenever the stream says
// the count moved. EventSource
// reconnects by itself and resumes after the last message (Last-Event-ID); while it is down the
// page asks for the conversations every 30 s, so nothing waits for the stream to come back.
import { useEffect, useSyncExternalStore } from "react";
import * as api from "./client";
import { friendsAccount, refreshFriends, refreshFriendsSoon } from "./friends";
import { platformState, subscribePlatform } from "./session";
import { sseParser } from "./sse";
import type { ConversationInfo, MessageInfo } from "./types";

type Listener = (m: MessageInfo) => void;

let unread = 0;
const unreadListeners = new Set<() => void>();
const messageListeners = new Set<Listener>();
// the newest message id seen, so a message is handed on once (the stream and a fallback read can both bring it)
let newest = 0;
// how new messages reach the page: the stream ("live"), polling by design (a bearer session, a
// Discord Activity: "polling"), or polling because the stream went down ("down"; the dock says so)
export type StreamState = "live" | "polling" | "down";
let streamState: StreamState = "polling";
const streamListeners = new Set<() => void>();

function setStreamState(next: StreamState) {
  if (next === streamState) return;
  streamState = next;
  for (const l of streamListeners) l();
}

export function useStreamState(): StreamState {
  return useSyncExternalStore(
    (l) => {
      streamListeners.add(l);
      return () => {
        streamListeners.delete(l);
      };
    },
    () => streamState,
    () => streamState
  );
}

// the conversations, newest first, as last asked (each with its unread count and last message)
let conversations: ConversationInfo[] = [];
const conversationListeners = new Set<() => void>();

// A message from the other one that the conversations did not have before (by its id): their name in the friends
// list may be old, so the list is read again (friends.ts refreshFriendsSoon)
export function newFromOthers(before: readonly ConversationInfo[], after: readonly ConversationInfo[]): boolean {
  const had = new Map(before.map((c) => [c.user.userId, c.last?.id ?? 0]));
  return after.some((c) => !!c.last && c.last.from === c.user.userId && c.last.id > (had.get(c.user.userId) ?? 0));
}

// the conversations were read once (the first read finds history, not news)
let conversationsRead = false;

// the conversations' last messages newer than `seen`, oldest first: what a read of the conversations brings that the
// stream would have handed on (a bearer session has no stream: the desktop client, a Discord Activity)
export function newLastMessages(list: readonly ConversationInfo[], seen: number): MessageInfo[] {
  return list
    .map((c) => c.last)
    .filter((m): m is MessageInfo => !!m && m.id > seen)
    .sort((a, b) => a.id - b.id);
}

function setConversations(list: ConversationInfo[]) {
  if (conversationsRead && newFromOthers(conversations, list)) refreshFriendsSoon();
  // the first read is history, not news; after it a new last message is handed on as the stream's would be (once:
  // deliver keeps the newest id).
  const fresh = conversationsRead ? newLastMessages(list, newest) : [];
  if (!conversationsRead) newest = Math.max(newest, ...list.map((c) => c.last?.id ?? 0));
  conversationsRead = true;
  conversations = list;
  for (const l of conversationListeners) l();
  for (const m of fresh) deliver(m);
}

// the conversations with their unread counts (the dock's tabs, the Friends rows)
export function useConversations(): ConversationInfo[] {
  return useSyncExternalStore(
    (l) => {
      conversationListeners.add(l);
      return () => {
        conversationListeners.delete(l);
      };
    },
    () => conversations,
    () => conversations
  );
}

// one conversation read here: its count drops at once, the platform is told, the counts asked again
export function markRead(userId: string): void {
  const c = conversations.find((x) => x.user.userId === userId);
  if (c && c.unread > 0) {
    setUnread(Math.max(0, unread - c.unread));
    setConversations(conversations.map((x) => (x === c ? { ...x, unread: 0 } : x)));
  }
  const p = platformState();
  if (p.mode !== "platform" || !friendsAccount(p)) return;
  void api.readConversation(p.apiUrl, userId).then(refreshUnread, () => {});
}

function setUnread(n: number) {
  if (n === unread) return;
  unread = n;
  for (const l of unreadListeners) l();
}

// unread messages to this account, over every conversation
export function useUnread(): number {
  return useSyncExternalStore(
    (l) => {
      unreadListeners.add(l);
      return () => {
        unreadListeners.delete(l);
      };
    },
    () => unread,
    () => unread
  );
}

// every new message either way, as it arrives (the chat overlay, an open conversation)
export function onMessage(fn: Listener): () => void {
  messageListeners.add(fn);
  return () => {
    messageListeners.delete(fn);
  };
}

// a line in the desktop client's own log (the game's standard output): where a message went, for a report
export function hostLog(text: string) {
  (window as unknown as { __rcDesktop?: { send?: (type: string, ...args: unknown[]) => void } }).__rcDesktop?.send?.("host_log", text);
}

function deliver(m: MessageInfo) {
  if (m.id <= newest) return;
  newest = m.id;
  hostLog("message " + m.id + " handed on (" + messageListeners.size + " listeners)");
  const p = platformState();
  if (p.mode === "platform" && p.user && m.from !== p.user.id) refreshFriendsSoon();
  for (const l of messageListeners) l(m);
}

// the unread count again (after a conversation was read here)
export async function refreshUnread(): Promise<void> {
  const p = platformState();
  if (p.mode !== "platform" || !friendsAccount(p)) {
    setConversations([]);
    return setUnread(0);
  }
  try {
    const list = await api.getConversations(p.apiUrl);
    setConversations(list.conversations);
    setUnread(list.unread);
  } catch (e) {
    console.info("conversations not read: " + String(e));
  }
}

// no byte of the stream for this long: it is opened again (the platform's heartbeat comes every 25 s)
const HEARTBEAT_GAP_MS = 60000;

// the stream for whoever is signed in now; App mounts it once
export function useEventStream(): void {
  const user = useSyncExternalStore(subscribePlatform, () => {
    const p = platformState();
    return p.mode === "platform" && friendsAccount(p) && p.user ? p.apiUrl + "|" + p.user.id : "";
  });

  useEffect(() => {
    if (!user) {
      setUnread(0);
      setConversations([]);
      return;
    }
    const apiUrl = user.slice(0, user.indexOf("|"));
    let source: EventSource | null = null;
    let poll = 0;
    let closed = false;
    // the stream's read events come in bursts (a message, then its read): one ask after them
    let again = 0;
    const askAgain = () => {
      window.clearTimeout(again);
      again = window.setTimeout(() => void refreshUnread(), 250);
    };

    const startPolling = () => {
      if (poll) return;
      void refreshUnread();
      // while the stream is down the messages come by this read (setConversations hands them on)
      poll = window.setInterval(() => void refreshUnread(), api.hasBearer() ? 10000 : 30000);
    };
    const stopPolling = () => {
      window.clearInterval(poll);
      poll = 0;
    };

    // an event of the stream, from EventSource or read by hand
    const onEvent = (event: string, data: string) => {
      try {
        if (event === "ready") {
          stopPolling();
          setStreamState("live");
          const after = Number((JSON.parse(data) as { after?: number }).after);
          // the first ready says where this page starts: what came before is history, not news
          if (Number.isFinite(after) && newest === 0) newest = after;
        } else if (event === "message") deliver(JSON.parse(data) as MessageInfo);
        else if (event === "read") {
          setUnread(Number((JSON.parse(data) as { unread?: number }).unread) || 0);
          askAgain();
        } else if (event === "friends") void refreshFriends().catch(() => {});
      } catch {
        /* a malformed line: ignored */
      }
    };
    const down = () => {
      if (closed) return;
      setStreamState("down");
      startPolling();
    };

    // the conversations as they stand when the page opens (the stream only says what changes)
    void refreshUnread();

    // a bearer session (the desktop client, a Discord Activity): EventSource cannot send its Authorization header, so
    // the stream is read with fetch() (sse.ts), and opened again after a drop, from the last message (Last-Event-ID).
    // Messages come at once; the conversations are read only while it is down
    if (api.hasBearer()) {
      let abort: AbortController | null = null;
      let retryTimer = 0;
      let fails = 0;
      let lastId: string | null = null;
      const open = async () => {
        if (closed) return;
        abort = new AbortController();
        const here = abort;
        const parser = sseParser();
        // no byte for HEARTBEAT_GAP_MS (the platform's heartbeat is 25 s): a connection that went quiet is opened again
        let quiet = 0;
        const watch = () => {
          window.clearTimeout(quiet);
          quiet = window.setTimeout(() => here.abort(), HEARTBEAT_GAP_MS);
        };
        let wait = 3000;
        try {
          // a reconnect resumes after the last message as ?after= (the platform's CORS lets no Last-Event-ID header through)
          const headers: Record<string, string> = { Accept: "text/event-stream", ...api.bearerHeaders() };
          const url = api.streamUrl(apiUrl) + (lastId && /^\d+$/.test(lastId) ? "?after=" + lastId : "");
          watch();
          hostLog("event stream: opening" + (lastId ? " after " + lastId : ""));
          const res = await fetch(url, { headers, signal: here.signal, cache: "no-store" });
          if (!res.ok || !res.body) throw new Error("HTTP " + res.status);
          const reader = res.body.getReader();
          const text = new TextDecoder();
          for (;;) {
            const { value, done } = await reader.read();
            if (done) break;
            watch();
            for (const e of parser.feed(text.decode(value, { stream: true }))) {
              if (e.event === "ready") {
                fails = 0;
                hostLog("event stream: live");
              } else if (e.event === "message") hostLog("event stream: message " + (e.id ?? ""));
              onEvent(e.event, e.data);
            }
            lastId = parser.lastId() ?? lastId;
          }
          wait = parser.retry() ?? wait;
        } catch (e) {
          if (!closed) {
            console.info("event stream: " + String(e instanceof Error ? e.message : e));
            hostLog("event stream: failed: " + String(e instanceof Error ? e.message : e));
          }
        } finally {
          window.clearTimeout(quiet);
        }
        if (closed) return;
        down();
        // again soon, then less often while it keeps failing (at most a minute)
        fails++;
        retryTimer = window.setTimeout(() => void open(), Math.min(60000, wait * Math.min(fails, 20)));
      };
      void open();
      return () => {
        closed = true;
        window.clearTimeout(again);
        window.clearTimeout(retryTimer);
        abort?.abort();
        stopPolling();
      };
    }

    try {
      source = new EventSource(api.streamUrl(apiUrl), { withCredentials: true });
    } catch (e) {
      console.info("event stream not opened: " + String(e));
      setStreamState("down");
      startPolling();
      return () => stopPolling();
    }
    for (const name of ["ready", "message", "read", "friends"])
      source.addEventListener(name, (e) => onEvent(name, String((e as MessageEvent).data ?? "")));
    // down (the platform restarted, the network went): EventSource retries; meanwhile the count by polling
    source.onerror = down;
    return () => {
      closed = true;
      window.clearTimeout(again);
      source?.close();
      stopPolling();
    };
  }, [user]);
}
