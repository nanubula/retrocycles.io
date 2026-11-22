// The watermark on a clip's video: RETROCYCLES.IO in the wordmark's face, drawn on a 2D canvas
// over each frame, in a corner (bottom right on the videos), at a size taken from the picture's short side. The words
// alone, no mark.

export type MarkCorner = "br" | "bl" | "tr" | "tl" | "off";

export const MARK_CORNERS: MarkCorner[] = ["br", "bl", "tr", "tl", "off"];

const TEXT = "RETROCYCLES.IO";
const FONT = '"Armagetron", "VCR OSD Mono", "Lucida Console", monospace';

// the face before the first frame (a canvas does not wait for a font)
export function loadMarkFont(): Promise<unknown> {
  return document.fonts ? document.fonts.load(`400 40px ${FONT}`, TEXT) : Promise.resolve();
}

// draws the mark into the canvas' corner, sized from its short side (scale 1: 1080 short side
// gives a 34 px line), at opacity alpha
export function drawMark(ctx: CanvasRenderingContext2D, width: number, height: number, corner: MarkCorner, scale = 1, alpha = 0.9) {
  if (corner === "off") return;
  const u = (Math.min(width, height) / 1080) * scale;
  const line = 34 * u;
  const margin = 40 * u;

  ctx.save();
  const size = line * 1.18;
  ctx.font = `400 ${size}px ${FONT}`;
  ctx.textBaseline = "alphabetic";
  // the wordmark's tracking (page.css .mark: -8/108 em) eased, it reads at a tenth of the size
  ctx.letterSpacing = `${(-size * 0.035).toFixed(2)}px`;
  const bold = size * (4 / 108);
  const textWidth = ctx.measureText(TEXT).width + bold;
  const left = corner === "br" || corner === "tr" ? width - margin - textWidth : margin;
  const top = corner === "tr" || corner === "tl" ? margin : height - margin - line;

  ctx.globalAlpha = alpha;
  ctx.shadowColor = "rgba(0, 0, 0, 0.65)";
  ctx.shadowBlur = 10 * u;

  // the wordmark's bitmap bold: the glyphs drawn again a font pixel to the right
  ctx.fillStyle = "#fff";
  const baseline = top + line;
  ctx.fillText(TEXT, left, baseline);
  ctx.shadowColor = "transparent";
  ctx.fillText(TEXT, left + bold, baseline);
  ctx.restore();
}
