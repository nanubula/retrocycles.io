// The page's own settings that a profile or a control step may set: the HUD tab's page switches. Each by its
// localStorage key, with the value a profile or a step keeps ("1"/"0", or the HUD style's name: not the stored form,
// where "not set" means the default) and the setter the Settings rows use, so what is on screen follows at once.
import { aliveCount, classicKillFeed, hudStyle, killFeed, rubberGlow, setAliveCount, setClassicKillFeed, setHudStyle, setKillFeed, setRubberGlow } from "./hudStyle";

export interface PageSetting {
  row: string; // the Settings row (schema.ts id) that edits it
  values: readonly string[];
  get(): string;
  set(value: string): void;
  stored(value: string): string | null; // the localStorage form (sync.ts PAGE_KEYS)
}

const onOff = (row: string, get: () => boolean, set: (on: boolean) => void, stored: (on: boolean) => string | null): PageSetting => ({
  row,
  values: ["0", "1"],
  get: () => (get() ? "1" : "0"),
  set: (v) => set(v === "1"),
  stored: (v) => stored(v === "1")
});

export const PAGE_SETTINGS: Readonly<Record<string, PageSetting>> = {
  "rc.hudStyle": {
    row: "hud-style",
    values: ["modern", "classic"],
    get: () => hudStyle(),
    set: (v) => setHudStyle(v === "classic" ? "classic" : "modern"),
    stored: (v) => (v === "classic" ? "classic" : null)
  },
  "rc.rubberGlow": onOff("rubber-glow", rubberGlow, setRubberGlow, (on) => (on ? null : "off")),
  "rc.aliveCount": onOff("alive-count", aliveCount, setAliveCount, (on) => (on ? "1" : null)),
  "rc.killFeed": onOff("kill-feed", killFeed, setKillFeed, (on) => (on ? null : "off")),
  "rc.killFeedClassic": onOff("kill-feed-classic", classicKillFeed, setClassicKillFeed, (on) => (on ? "1" : null))
};

export function isPageSetting(name: string): boolean {
  return Object.prototype.hasOwnProperty.call(PAGE_SETTINGS, name);
}

// the page setting a Settings row edits
export function pageSettingOfRow(rowId: string): string | null {
  for (const [key, s] of Object.entries(PAGE_SETTINGS)) if (s.row === rowId) return key;
  return null;
}
