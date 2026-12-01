// A finished clip in the viewer (Replay.tsx, a clip's link or one of the player's clips). The play is the page: the
// title and its maker stand as plain text under BACK and go with it at rest, and what can be done with the clip is in
// the dock's tools, as CLIP is in a replay: COPY LINK, and DOWNLOAD VIDEO, which opens the video's choices in the CLIP
// panel's place. The dock shows the clip alone (clipTrack: its own length and clock), and WATCH THE REST OF THE ROUND takes
// the rounds' place (a panel over the play, with the video's choices always open, was in the way).
import { useEffect, useRef, useState } from "react";
import { t } from "../../../../i18n";
import { Glyph } from "./parts";
import { VideoLine, secondsWord, type VideoLineProps } from "./ClipPanel";
import { clipCopied } from "../../../../platform/shareEvents";

export function ClipTitle({ title, by }: { title: string; by: string | null }) {
  return (
    <div className="rp-cliptag">
      <h1 className="rp-cliptag-title">{title || t("clip.untitled")}</h1>
      {by && <p className="rp-cliptag-by">{t("clip.by", { name: by })}</p>}
    </div>
  );
}

// COPY LINK: the clip's page (its card shows in Discord and on X). Where the clipboard is not to be had, the link in a
// field, selected, to copy by hand
export function ClipCopy({ link }: { link: string }) {
  const [said, setSaid] = useState<"copied" | "field" | null>(null);
  const field = useRef<HTMLInputElement>(null);
  useEffect(() => {
    if (said === "field") field.current?.select();
    if (said !== "copied") return;
    const timer = window.setTimeout(() => setSaid(null), 2200);
    return () => window.clearTimeout(timer);
  }, [said]);
  return (
    <span className="rp-share">
      <button
        type="button"
        className="rp-clip-open rp-clip-copy"
        aria-live="polite"
        aria-label={said === "copied" ? t("clip.copied") : t("clip.copy")}
        data-tip={t("clip.copy")}
        onClick={() => void navigator.clipboard.writeText(link).then(() => (setSaid("copied"), clipCopied()), () => setSaid("field"))}
      >
        <Glyph name={said === "copied" ? "check" : "share"} />
        {/* both words in one place: the button keeps its width as they change */}
        <span className="rp-clip-open-word rp-swap">
          <span className={said === "copied" ? "is-off" : ""}>{t("clip.copy")}</span>
          <span className={said === "copied" ? "" : "is-off"}>{t("clip.copied")}</span>
        </span>
      </button>
      {said === "field" && (
        <span className="rp-share-say rp-clip-byhand">
          <input ref={field} readOnly value={link} aria-label={t("clip.link")} spellCheck={false} onBlur={() => setSaid(null)} onKeyDown={(e) => e.key !== "Escape" && e.stopPropagation()} />
        </span>
      )}
    </span>
  );
}

// DOWNLOAD VIDEO's choices
export function ClipVideo({ onClose, ...line }: VideoLineProps & { onClose(): void }) {
  const busy = line.video?.phase === "recording" || line.video?.phase === "saving";
  return (
    <section className="rp-clip rp-clip-video" role="group" aria-label={t("clip.v.download")}>
      <header className="rp-clip-head">
        <h2 className="rp-clip-h">{t("clip.v.head")}</h2>
        <span className="rp-clip-len">{secondsWord(line.seconds)}</span>
        <button type="button" className="rp-icon-btn is-small rp-clip-x" onClick={onClose} disabled={busy} aria-label={t("clip.v.close")} data-tip={t("clip.v.close") + "  Esc"}>
          <Glyph name="close" />
        </button>
      </header>
      <VideoLine {...line} headed />
    </section>
  );
}
