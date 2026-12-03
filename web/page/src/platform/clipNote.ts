// The clip key's note in words (components/ClipNote.tsx): its head and its sentence, and the whole
// as one line of text for the desktop client's game console (its page is hidden in a game). No React, so the tests read
// it alone (tests/clipNote.test.ts).
import { num, t } from "../i18n";
import { comboLabel } from "./clipKey";
import type { ClipSay } from "./clipsModel";

// the head and the sentence; \u0001 in the sentence is the key's place
export function noteWords(say: ClipSay, seconds: number): { head: string; say: string } {
  const head = say.kind === "kept" ? t("game.clip.saved") : say.kind === "on" ? t("game.clip.on") : t("game.clip.notSaved");
  let text: string;
  if (say.kind === "kept")
    text =
      (say.last ? t("game.clip.lastRound") + " " : "") +
      (say.short ? t(say.short === "round" ? "game.clip.shortRound" : "game.clip.shortRecording", { n: num(say.seconds) }) + " " : "") +
      t(say.pickup ? "game.clip.findPickup" : "game.clip.find");
  else if (say.kind === "wait")
    text =
      say.why === "off"
        ? t("game.clip.waitOff", { key: "\u0001" })
        : say.why === "dropped"
          ? t("game.clip.waitDropped")
          : say.why === "between"
            ? t("game.clip.waitBetween")
            : t("game.clip.wait");
  else if (say.kind === "local") text = t("game.clip.local");
  else if (say.kind === "on") text = t("game.clip.onSay", { key: "\u0001", n: num(seconds) });
  else text = t("game.clip.off", { key: "\u0001" });
  return { head, say: text };
}

// the note as one line
export function clipNoteText(say: ClipSay, clipKey: string, seconds: number): string {
  const w = noteWords(say, seconds);
  const head = w.head.charAt(0).toUpperCase() + w.head.slice(1);
  const n = say.kind === "kept" ? " (" + t("clip.seconds", { n: num(say.seconds) }) + ")" : "";
  return head + n + ". " + w.say.replace("\u0001", comboLabel(clipKey));
}
