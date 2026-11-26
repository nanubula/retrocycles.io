// Fullscreen's display and refresh rate on the desktop client (Settings, GRAPHICS, display): ARMAGETRON_DISPLAY_INDEX and
// ARMAGETRON_REFRESH_RATE, 0.4's names and meanings (src/render/rScreen.cpp). The game lists its displays (interface.ts
// onHostDisplays); before it does, and in the browser, the rows have only automatic and the saved value.
import type { HostDisplay } from "../aa/host/interface";
import { t } from "../i18n";
import type { Option } from "./schema";

// 0: automatic, the display the window is on; 1 and up: that place in the game's list of displays
export const DISPLAY_AUTO = "0";
// 0: automatic, the rate the display runs at
export const RATE_AUTO = "0";

// a number the game takes, or 0 for text that is none
const whole = (text: string): number => {
  const n = Math.round(Number(text));
  return Number.isFinite(n) ? n : 0;
};

// a display by its name and its number as people count (1 is the first)
const displayLabel = (d: HostDisplay): string => `${d.name || t("settings.opt.display-unnamed")} (${d.index + 1})`;

// the display row's options: automatic, then each display after the first (the first is the one 0.4 calls 0, which is
// automatic here), and a saved display that is not connected as itself
export function displayOptions(displays: HostDisplay[] | null, saved: string): Option[] {
  const options: Option[] = [{ value: DISPLAY_AUTO, label: "settings.opt.automatic" }];
  for (const d of displays ?? []) if (d.index > 0) options.push({ value: String(d.index), raw: displayLabel(d) });
  const now = displayChoice(saved);
  if (!options.some((o) => o.value === now)) options.push({ value: now, raw: t("settings.opt.display-gone", { n: Number(now) + 1 }) });
  return options;
}

// the display fullscreen takes, as the game picks it (rScreen.cpp sr_FullscreenDisplayIndex): the saved one while it is
// connected, else the one the window is on, else the main display
export function fullscreenDisplay(displays: HostDisplay[] | null, saved: string): HostDisplay | null {
  if (!displays || displays.length === 0) return null;
  const index = whole(saved);
  return (index > 0 && displays.find((d) => d.index === index)) || displays.find((d) => d.window) || displays.find((d) => d.main) || displays[0];
}

// the refresh rate row's options: automatic (the display's rate now), the rates of the display fullscreen takes, and a
// saved rate that display does not have as itself
export function refreshOptions(displays: HostDisplay[] | null, displayIndex: string, saved: string): Option[] {
  const options: Option[] = [{ value: RATE_AUTO, label: "settings.opt.automatic" }];
  const display = fullscreenDisplay(displays, displayIndex);
  for (const rate of display?.rates ?? []) if (rate > 0) options.push({ value: String(rate), raw: `${rate} Hz` });
  const now = refreshChoice(saved);
  if (!options.some((o) => o.value === now)) options.push({ value: now, raw: `${now} Hz` });
  return options;
}

// the rows' values: what the game has, as the options name it (below 0 is automatic, as in the game)
export function displayChoice(saved: string): string {
  return String(Math.max(0, whole(saved)));
}
export function refreshChoice(saved: string): string {
  return String(Math.max(0, whole(saved)));
}
