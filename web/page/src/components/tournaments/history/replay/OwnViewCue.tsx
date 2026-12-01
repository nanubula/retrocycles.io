// The PLAYER'S VIEW cue: while a replay shows a player's own view, a small plate under the score bar
// says whose view it is and which glance the player holds now. Three cells, left, back and right, in a fixed place:
// the held one lights, so the plate never moves or changes its width. replayState().glance numbers the glance keys
// 0 forward, 1 back, 2 right, 3 left (-1 none); a forward glance lights nothing.
import type { CSSProperties } from "react";
import { t, type PlainKey } from "../../../../i18n";
import { Glyph } from "./parts";

const CELLS: { glance: number; glyph: "glance-left" | "glance-back" | "glance-right"; word: PlainKey }[] = [
  { glance: 3, glyph: "glance-left", word: "hist.rp.pov.left" },
  { glance: 1, glyph: "glance-back", word: "hist.rp.pov.back" },
  { glance: 2, glyph: "glance-right", word: "hist.rp.pov.right" }
];

export function OwnViewCue({ name, colour, glance }: { name: string; colour: string; glance: number }) {
  const held = CELLS.find((c) => c.glance === glance);
  return (
    <div className="rp-pov" style={{ "--who": colour } as CSSProperties} role="note" aria-label={t("hist.rp.pov.say", { name }) + (held ? " " + t(held.word) : "")}>
      <span className="rp-pov-head" aria-hidden="true">
        <span className="rp-pov-word">{t("hist.rp.pov.label")}</span>
        <span className="rp-pov-name">
          <i className="rp-swatch is-small" />
          {name}
        </span>
      </span>
      <span className="rp-pov-glance" aria-hidden="true">
        {CELLS.map((c) => (
          <span key={c.glyph} className={"rp-pov-cell" + (c.glance === glance ? " is-held" : "")} data-tip={t(c.word)}>
            <Glyph name={c.glyph} />
          </span>
        ))}
      </span>
    </div>
  );
}
