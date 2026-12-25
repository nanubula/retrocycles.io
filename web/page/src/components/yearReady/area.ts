// The part of the home screen that is free for the announcement: right of the menu, between the bar at the top and the lines at the foot. On an
// upright phone the menu goes for these seconds, so it is the upper half.
import { SIGNS_WIDE, type Pt } from "./sign";
import type { Area } from "./scene";

// what else can stand over the bare home screen: a question, a challenge, an invite, the winners of an event, a hint, the cookies, a chat
export const busyHome = (): boolean => boxes("[role=dialog], [role=alertdialog], .rewards-duel-home, .update-notice, .desktop-return, .ck-banner, .hs-hint, .dm-window").length > 0;

const boxes = (q: string) => [...document.querySelectorAll<HTMLElement>(q)].map((e) => e.getBoundingClientRect()).filter((r) => r.width > 0 && r.height > 0);
export const upright = (w = window.innerWidth, h = window.innerHeight) => w <= 760 && h > w;
export function freeArea(): Area {
  const w = window.innerWidth, h = Math.max(1, window.innerHeight), bar = Math.max(0, ...boxes("#status, .frame > .mark, #tour-scorebar").map((b) => b.bottom));
  const t = Math.min(0.4, (bar + 24) / h);
  if (upright(w, h)) return { l: 0.07, r: 0.93, t, b: Math.max(t + 0.12, h <= 620 ? 0.43 : 0.47) };
  const menu = Math.max(0, ...boxes(".strip > .tile").map((b) => b.right));
  const l = Math.min(0.6, menu / w + 0.07);
  return { l, r: 0.96, t, b: Math.max(t + 0.15, h <= 540 ? 0.58 : 0.66) };
}
// the number where the page draws it itself: its box in px, and a sign's points in it
export function flatBox(a: Area): { left: number; top: number; right: number; bottom: number } {
  const w = window.innerWidth, h = window.innerHeight, high = Math.min(((a.r - a.l) * w) / SIGNS_WIDE, (a.b - a.t) * h);
  const left = a.l * w + ((a.r - a.l) * w - high * SIGNS_WIDE) / 2, bottom = a.b * h;
  return { left, top: bottom - high, right: left + high * SIGNS_WIDE, bottom };
}
export const inBox = (b: { left: number; top: number; bottom: number }, [x, y]: Pt): Pt => [b.left + x * (b.bottom - b.top), b.bottom - y * (b.bottom - b.top)];
