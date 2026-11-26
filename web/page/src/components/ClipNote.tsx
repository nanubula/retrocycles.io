// The clip key's answer in a game: one small panel low at the left, over the XP line's place. It says
// what the press did in a head, its seconds at the right, and one sentence: where the clip is, why it is shorter than
// Settings says (the round or the recording is younger), or that nothing records and the key pressed again turns it on.
// It takes no pointer, no focus and no key (the key's press is App.tsx's) and goes by itself.
import { num, t } from "../i18n";
import { comboLabel } from "../platform/clipKey";
import type { ClipSay } from "../platform/clipsModel";

// how long it stays: read at a glance while riding; longer where the key can be pressed again
export const CLIP_NOTE_MS: Record<ClipSay["kind"], number> = { kept: 4000, wait: 4000, on: 5000, off: 7000 };

// a sentence with the key in a key cell
function WithKey({ text, label }: { text: string; label: string }) {
  const [before, after] = text.split("\u0001");
  return (
    <>
      {before}
      <kbd className="clip-note-key">{label}</kbd>
      {after}
    </>
  );
}

export function ClipNote({ say, clipKey, seconds }: { say: ClipSay; clipKey: string; seconds: number }) {
  const label = comboLabel(clipKey);
  const head = say.kind === "kept" ? t("game.clip.saved") : say.kind === "on" ? t("game.clip.on") : t("game.clip.notSaved");
  return (
    <div className="clip-note" id="clip-note" role="status">
      <p className="clip-note-h">
        <span>{head}</span>
        {say.kind === "kept" && <span className="clip-note-n">{t("clip.seconds", { n: num(say.seconds) })}</span>}
      </p>
      <p className="clip-note-say">
        {say.kind === "kept" ? (
          <>
            {say.last && t("game.clip.lastRound") + " "}
            {say.short && t(say.short === "round" ? "game.clip.shortRound" : "game.clip.shortRecording", { n: num(say.seconds) }) + " "}
            {t("game.clip.find")}
          </>
        ) : say.kind === "wait" ? (
          t("game.clip.wait")
        ) : say.kind === "on" ? (
          <WithKey text={t("game.clip.onSay", { key: "\u0001", n: num(seconds) })} label={label} />
        ) : (
          <WithKey text={t("game.clip.off", { key: "\u0001" })} label={label} />
        )}
      </p>
    </div>
  );
}
