// Clips in a game: the rules the page has for the clip viewer, a second copy of the
// desktop game that plays the real replay over the running game. Pure (tests/clipViewer.test.ts).
import type { AaPlayer } from "./aa/types";

// the page's own Esc menu offers CLIPS while the local player has no live cycle: dead, watching, or no player yet. The
// game checks again when it opens the viewer (between rounds the winner's cycle still lives here, and the game says yes)
export function clipsOffered(players: readonly AaPlayer[]): boolean {
  const me = players.find((p) => p.local);
  return !me || me.spectating || me.alive === false;
}

// Esc goes back to the game on its release, so the game never gets the press: only a release after a press here
export class EscapeKey {
  private down = false;

  press(key: string, repeat: boolean): boolean {
    if (key !== "Escape") return false;
    if (!repeat) this.down = true;
    return true;
  }

  release(key: string): boolean {
    if (key !== "Escape") return false;
    const was = this.down;
    this.down = false;
    return was;
  }

  // the window hid or showed: a press from before does not count
  reset(): void {
    this.down = false;
  }
}
