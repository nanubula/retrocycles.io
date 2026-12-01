// The platform's clock as the page sees it (tests/serverClock.test.ts): an offset to add to the device's
// Date.now(), from the HTTP Date header of the platform's answers (platform/client.ts gives it each one).
// Cross-origin, a browser lets the page read that header only when the platform names it in
// Access-Control-Expose-Headers; while it cannot be read the offset stays 0 (the device's clock).

const MAX_ROUND_TRIP_MS = 3000; // a slower answer says too little about when the platform wrote it

// the offset one answer gives: the Date header holds whole seconds, so its middle, against the middle of the
// request; null when there is no readable header or the round trip was too long
export function dateOffset(date: string | null, sentMs: number, gotMs: number): number | null {
  if (!date) return null;
  const at = Date.parse(date);
  if (!Number.isFinite(at) || gotMs < sentMs || gotMs - sentMs > MAX_ROUND_TRIP_MS) return null;
  return at + 500 - (sentMs + gotMs) / 2;
}

// the offset to keep: it moves only when an answer differs by more than the header's one-second step, so a
// clock on screen does not jump back and forth
export function nextOffset(kept: number, sample: number | null): number {
  if (sample === null) return kept;
  return Math.abs(sample - kept) > 1000 ? Math.round(sample) : kept;
}

let offset = 0;

export function noteServerDate(date: string | null, sentMs: number, gotMs: number) {
  offset = nextOffset(offset, dateOffset(date, sentMs, gotMs));
}

// now on the platform's clock, in milliseconds (the device's clock until an answer told otherwise)
export function serverNow(): number {
  return Date.now() + offset;
}
