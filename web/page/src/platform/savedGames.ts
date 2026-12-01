// Saved games: each round this device records goes to the platform too, when the player is signed in
// (not a guest). Rounds only, never the chat. The platform keeps one copy of each match round: the room's own recording
// when the room recorded it (the answer is then "covered" and nothing is stored), else the players' recordings merged.
// Saved rounds show in the player's recent games like a room's, for 7 days or while kept.
// - One upload at a time, in the order the rounds came. A failure is not tried again, except a "slow down" once: the
//   round stays on this device.
// - 404 (saved games off on this platform) stops the uploads until the page loads again.
import { PlatformError, postSavedRound } from "./client";
import { platformState } from "./session";
import { savedMeta, type RecordRoundEvent } from "./localGamesModel";

let off = false;
let chain: Promise<void> = Promise.resolve();

function signedInApi(): string | null {
  const p = platformState();
  return p.mode === "platform" && p.user && !p.user.isGuest ? p.apiUrl : null;
}

async function send(apiUrl: string, e: RecordRoundEvent, bytes: Uint8Array<ArrayBuffer>, view: Uint8Array<ArrayBuffer> | null): Promise<void> {
  for (let tries = 0; tries < 2; tries++) {
    try {
      await postSavedRound(apiUrl, savedMeta(e, Date.now()), bytes, view);
      return;
    } catch (err) {
      if (err instanceof PlatformError && err.status === 404) off = true;
      if (!(err instanceof PlatformError && err.status === 429 && err.code === "slow_down") || tries > 0) throw err;
      await new Promise((r) => setTimeout(r, Math.min(120, err.retryAfter ?? 30) * 1000));
    }
  }
}

// a recorded round, as the device keeps it (localGames.ts keepRound)
export function saveRound(e: RecordRoundEvent, bytes: Uint8Array<ArrayBuffer>, view: Uint8Array<ArrayBuffer> | null = null): void {
  if (off) return;
  const apiUrl = signedInApi();
  if (!apiUrl) return;
  chain = chain
    .then(() => (off ? undefined : send(apiUrl, e, bytes, view)))
    .catch((err) => console.info("saved games: round not sent: " + String(err instanceof Error ? err.message : err)));
}
