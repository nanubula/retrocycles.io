// The settings a bug report sends: the graphics and HUD rows of the Settings sheet, then a few the sheet does
// not show that change what the game draws and where (which parts are the page's, the window, the gauges' size and place).
// Pure (tests/bugSettings.test.ts). The instant chat lines are the player's own words: never sent.
import { ALL_ROWS, rowNames } from "../settings/schema";
import { SETTINGS_MAX } from "./report";

export const DIAGNOSTIC_SETTINGS = [
  "INTERFACE_MENU",
  "INTERFACE_CHAT",
  "INTERFACE_SCORES",
  "INTERFACE_HUD",
  "NATIVE_FRAME_DIRECT",
  "DESKTOP_CLOSE_PAGE_IN_GAME",
  "TEXT_OUT",
  "WINDOW_BORDERLESS",
  "FULLSCREEN",
  "MOUSE_GRAB",
  "HUD_MAX_WIDTH",
  "HUD_GAUGE_KEEP_ASPECT",
  "SPEED_GAUGE_SIZE",
  "SPEED_GAUGE_LOCX",
  "SPEED_GAUGE_LOCY",
  "RUBBER_GAUGE_SIZE",
  "RUBBER_GAUGE_LOCX",
  "RUBBER_GAUGE_LOCY",
  "BRAKE_GAUGE_SIZE",
  "BRAKE_GAUGE_LOCX",
  "BRAKE_GAUGE_LOCY"
] as const;

// the config names, each once, at most SETTINGS_MAX less the page's own (reserved: the page's HUD style and the like)
export function reportSettingNames(reserved = 1): string[] {
  const names = new Set<string>();
  for (const p of ALL_ROWS) {
    if ((p.tab !== "graphics" && p.tab !== "hud") || p.row.kind === "instant-chats") continue;
    for (const name of rowNames(p.row)) names.add(name);
  }
  for (const name of DIAGNOSTIC_SETTINGS) names.add(name);
  return [...names].slice(0, Math.max(0, SETTINGS_MAX - reserved));
}
