// An event's public change stream that
// stays open. EventSource reconnects by itself after a dropped connection, but not after an answer
// that is not a 200 (a restart of the platform, a proxy's 502): it then closes for good, and match day
// fell back to its read of the list every 4 minutes. Here a closed stream is opened again after a
// wait that doubles (1 s, 2 s, 4 s ... 30 s, with some jitter), and set back to 1 s once it is open.
// Pure, no imports (tests/tourStream.test.ts): platform/tournaments.ts gives it the real EventSource.

export const STREAM_CLOSED = 2; // EventSource.CLOSED

// what the stream needs of an EventSource
export interface StreamLike {
  readonly readyState: number;
  addEventListener(type: string, fn: (e: { data?: unknown }) => void): void;
  close(): void;
}

export interface StreamTimers {
  setTimer(fn: () => void, ms: number): number;
  clearTimer(id: number): void;
}

export interface StreamHandlers {
  changed(): void; // `changed`, and each (re)open: what changed meanwhile is read again
  match(data: string): void; // a `match` event's JSON
}

const FIRST_MS = 1000;
const MAX_MS = 30000;

// the wait before open number `attempt` (0: the first reopen), +-20 % so many pages do not come back at once
export function backoffMs(attempt: number, rand: () => number = Math.random): number {
  const base = Math.min(MAX_MS, FIRST_MS * 2 ** Math.max(0, Math.min(attempt, 10)));
  return Math.round(base * (0.8 + 0.4 * rand()));
}

// opens the stream and keeps it open until the returned stop; `open` null (it threw): tried again too
export function keepOpen(open: () => StreamLike | null, on: StreamHandlers, timers: StreamTimers, rand: () => number = Math.random): () => void {
  let source: StreamLike | null = null;
  let attempt = 0;
  let timer: number | null = null;
  let stopped = false;

  const again = () => {
    if (stopped || timer !== null) return;
    source?.close();
    source = null;
    timer = timers.setTimer(() => {
      timer = null;
      start();
    }, backoffMs(attempt++, rand));
  };

  const start = () => {
    if (stopped) return;
    let s: StreamLike | null = null;
    try {
      s = open();
    } catch {
      s = null;
    }
    if (!s) return again();
    source = s;
    s.addEventListener("changed", () => on.changed());
    s.addEventListener("match", (e) => on.match(typeof e.data === "string" ? e.data : ""));
    s.addEventListener("open", () => {
      attempt = 0;
      on.changed();
    });
    // a dropped connection: EventSource tries again itself (CONNECTING); closed: this does
    s.addEventListener("error", () => {
      if (source === s && s.readyState === STREAM_CLOSED) again();
    });
  };

  start();
  return () => {
    stopped = true;
    if (timer !== null) timers.clearTimer(timer);
    timer = null;
    source?.close();
    source = null;
  };
}
