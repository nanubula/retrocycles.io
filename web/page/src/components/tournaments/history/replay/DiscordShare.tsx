// SHARE TO DISCORD for a saved clip: in the clip's view (Replay.tsx, the clip tag) and in the CLIP
// panel once the clip is saved (ClipPanel.tsx). On the site it copies the link that opens the Discord Activity on the
// clip (platform/clips.ts clipDiscordLink); inside the Activity it opens Discord's own share sheet (discord.ts
// discordShareClip), and copies the link where Discord does not offer the sheet. No Discord app: no button.
import { useEffect, useState } from "react";
import { clipDiscordLink } from "../../../../platform/clips";
import { discordShareClip } from "../../../../discord";
import { DISCORD } from "../../../../links";
import { t } from "../../../../i18n";
import { Glyph } from "./parts";

export function DiscordShare({ token, wide = false }: { token: string; wide?: boolean }) {
  const [done, setDone] = useState<"copied" | "shared" | "failed" | null>(null);
  useEffect(() => {
    if (!done) return;
    const timer = window.setTimeout(() => setDone(null), 2200);
    return () => window.clearTimeout(timer);
  }, [done]);
  const link = clipDiscordLink(token);
  if (!link) return null;
  const copy = async () => {
    try {
      await navigator.clipboard.writeText(link);
      return true;
    } catch {
      return false;
    }
  };
  return (
    <button
      type="button"
      className={"rp-clip-btn is-quiet rp-clip-discord" + (wide ? " is-wide" : "") + (done === "copied" || done === "shared" ? " is-done" : "")}
      aria-live="polite"
      title={DISCORD ? undefined : t("clip.discordSay")}
      onClick={() =>
        void (async () => {
          if (DISCORD && (await discordShareClip(token))) return setDone("shared");
          setDone((await copy()) ? "copied" : "failed");
        })()
      }
    >
      <Glyph name={done === "copied" || done === "shared" ? "check" : "share"} />
      {done === "copied" ? t("clip.discordCopied") : done === "shared" ? t("clip.discordShared") : done === "failed" ? t("clip.discordFailed") : t("clip.discord")}
    </button>
  );
}
