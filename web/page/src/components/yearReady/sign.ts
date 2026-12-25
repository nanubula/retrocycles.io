// "2026" as the cycles write it (year/gridcharts.ts writing): one line a sign, on a sign height of 1. The announcement's
// lines and the status bar's cell are drawn from it, so the number on the grid can become the one in the cell.
export type Pt = [number, number]; // x to the right, y up

const WIDE = 0.56, SPACE = 0.36; // of the height, as in writing()
const LINES: Record<string, Pt[]> = {
  "0": [[0, 1], [0, 0], [1, 0], [1, 1], [0, 1]],
  "2": [[0, 1], [1, 1], [1, 0.5], [0, 0.5], [0, 0], [1, 0]],
  "6": [[1, 1], [0, 1], [0, 0], [1, 0], [1, 0.5], [0, 0.5]]
};
export const YEAR = "2026";
export const LANES = 2, GAP = 0.15; // the walls beside each other in a sign's line, and how far apart (of the height)
export const SIGNS: Pt[][] = [...YEAR].map((c, i) => LINES[c]!.map(([x, y]): Pt => [i * (WIDE + SPACE) + x * WIDE, y]));
export const SIGNS_WIDE = YEAR.length * WIDE + (YEAR.length - 1) * SPACE;

export const pointsOf = (way: Pt[]): string => way.map(([x, y]) => x.toFixed(2) + "," + y.toFixed(2)).join(" ");

const ease = (t: number) => 1 - (1 - Math.min(1, Math.max(0, t))) ** 4;
// the way from the grid to the cell, t from 0 to 1: each sign leaves a little after the one on its right (the cell is up
// there), goes across first and then up
export function between(from: Pt, to: Pt, sign: number, t: number): Pt {
  const late = (YEAR.length - 1 - sign) * 0.06, u = (t - late) / (1 - (YEAR.length - 1) * 0.06);
  const x = ease(u), y = ease(u * 1.15 - 0.15);
  return [from[0] + (to[0] - from[0]) * x, from[1] + (to[1] - from[1]) * y];
}
