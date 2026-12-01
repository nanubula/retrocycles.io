// The desktop client's classic list while the Server Browser is open (ServerBrowser.tsx): how often the game asks the
// shown servers again and the page gets the platform's list again, and the R and P keys' limits (as the classic
// browser's, gServerBrowser.cpp).

// the game asks the shown servers again (fresh pings and counts)
export const CLASSIC_GAME_MS = 10000;
// the page gets the platform's list again (communityList.ts); one that fails keeps the list there is
export const CLASSIC_PLATFORM_MS = 15000;
// R: the whole list again, at most this often
export const REFRESH_KEY_MS = 2000;
// P: one row's server asked again, at most this often per row
export const PING_KEY_MS = 500;

// true when the action for key may go now (and counts it), false while its last one is nearer than ms
export function keyGate(ms: number): (key: string, now: number) => boolean {
  const last = new Map<string, number>();
  return (key, now) => {
    const at = last.get(key);
    if (at !== undefined && now - at < ms) return false;
    last.set(key, now);
    return true;
  };
}

export interface ClassicPollHooks {
  // the game asks the servers it lists (host_master)
  askGame(): void;
  // the platform's list, to the game when it is good; nothing when it fails
  askPlatform(): Promise<void>;
  // the game still asks the master servers or polls the servers: a quiet ask waits for the next turn
  busy(): boolean;
}

export interface PollTimers {
  every(fn: () => void, ms: number): unknown;
  stop(id: unknown): void;
}

const windowTimers: PollTimers = {
  every: (fn, ms) => setInterval(fn, ms),
  stop: (id) => clearInterval(id as ReturnType<typeof setInterval>),
};

// the quiet polls while the browser is open; the function it gives stops them. A poll never starts on one not done:
// the game's while it is busy, the platform's while the last one has not come back (the game does not start its poll again
// on a list that comes while one is under way)
export function startClassicPoll(hooks: ClassicPollHooks, timers: PollTimers = windowTimers, gameMs = CLASSIC_GAME_MS,
  platformMs = CLASSIC_PLATFORM_MS): () => void {
  let stopped = false;
  let platformOut = false;
  const game = timers.every(() => {
    if (!stopped && !hooks.busy()) hooks.askGame();
  }, gameMs);
  const platform = timers.every(() => {
    if (stopped || platformOut) return;
    platformOut = true;
    hooks
      .askPlatform()
      .catch(() => {})
      .then(() => {
        platformOut = false;
      });
  }, platformMs);
  return () => {
    stopped = true;
    timers.stop(game);
    timers.stop(platform);
  };
}

// the game's address of a classic row ("udp://host:port"), or null for any other row
export function classicAddress(key: string): { host: string; port: number } | null {
  if (!key.startsWith("udp://")) return null;
  const rest = key.slice("udp://".length);
  const colon = rest.lastIndexOf(":");
  const port = Number(rest.slice(colon + 1));
  const host = rest.slice(0, colon);
  if (colon <= 0 || !Number.isInteger(port) || port < 1 || port > 65535) return null;
  return { host, port };
}

// R or P on the board, or null: never with Ctrl, Alt or Meta, and never while a text field (FIND) takes the typing.
// onBoard: the keys are the list's (the list, the page's body or the game's canvas has the focus)
export function classicKey(e: { key: string; ctrlKey: boolean; metaKey: boolean; altKey: boolean }, typing: boolean,
  onBoard: boolean): "refresh" | "ping" | null {
  if (typing || !onBoard || e.ctrlKey || e.metaKey || e.altKey) return null;
  const k = e.key.toLowerCase();
  return k === "r" ? "refresh" : k === "p" ? "ping" : null;
}
