// The clip card's player (links.ts CLIP_EMBED: /clip/<token>?embed, which X frames in a post; the platform's ClipCard):
// the clip plays alone, its window in a loop with its camera (the replay viewer, Replay.tsx, with none of its layers),
// and over it only this: RETROCYCLES.IO at the top left, the sound cell at the top right (silent until a tap; any tap
// on the frame turns it on, the cell turns it off again), and at the foot the clip's title and maker with the way out,
// WATCH ON RETROCYCLES.IO, which opens the clip on the whole page in a tab of its own (links.ts clipOutLink).
import { useEffect, useState } from "react";
import { Icon } from "./Icons";
import { embedSoundIsOn, setEmbedSound } from "../embedSound";
import { flush, track } from "../platform/analytics";
import { t } from "../i18n";

interface ClipEmbedProps {
  title: string;
  by: string | null;
  href: string;
}

export function ClipEmbed({ title, by, href }: ClipEmbedProps) {
  const [sound, setSound] = useState(embedSoundIsOn);
  // the first tap anywhere on the frame (not on the cell or the way out, which act for themselves) turns the sound on
  useEffect(() => {
    if (sound) return;
    const tap = (ev: PointerEvent) => {
      const el = ev.target instanceof Element ? ev.target : null;
      if (el?.closest(".ce-sound, .ce-out")) return;
      setSound(setEmbedSound(true));
    };
    window.addEventListener("pointerdown", tap, true);
    return () => window.removeEventListener("pointerdown", tap, true);
  }, [sound]);
  return (
    <div className="ce" id="clip-embed">
      <p className="ce-mark" aria-hidden="true">
        {t("clip.e.mark")}
      </p>
      <button
        type="button"
        className={"ce-sound" + (sound ? " is-on" : "")}
        id="clip-embed-sound"
        aria-pressed={sound}
        aria-label={sound ? t("clip.e.soundOff") : t("clip.e.soundOn")}
        onClick={(e) => {
          e.currentTarget.blur();
          setSound(setEmbedSound(!sound));
        }}
      >
        <Icon name={sound ? "volume" : "volume-off"} className="ce-sound-icon" />
        {!sound && <span className="ce-sound-word">{t("clip.e.tapSound")}</span>}
      </button>
      <div className="ce-foot">
        <div className="ce-tag">
          <h1 className="ce-title">{title}</h1>
          {by && <p className="ce-by">{t("clip.by", { name: by })}</p>}
        </div>
        <a
          className="ce-out"
          id="clip-embed-out"
          href={href}
          target="_blank"
          rel="noopener"
          onClick={() => {
            track("full_game_opened");
            flush(true);
          }}
        >
          <span>{t("clip.e.watch")}</span>
          <Icon name="external" className="ce-out-icon" />
        </a>
      </div>
    </div>
  );
}
