// The desktop client's classic HUD (Settings, HUD, under the HUD style CLASSIC): the 0.2.9 HUD or a 0.4 HUD.
// COCKPIT_FILE says it; MODERN or CLASSIC itself is INTERFACE_HUD (settings/hudStyle.ts followInterfaceHud).
import type { Option } from "./schema";

// the classic HUD row: the game's 0.2.9 HUD (COCKPIT_FILE empty) or one of the 0.4 HUDs that come with the game
// (COCKPIT_FILE its name; src/tron/cockpit/cCockpitFiles.cpp)
export const HUD_029 = "0.2.9";
export const HUD_FILES_04: { file: string; label: string }[] = [
  { file: "Anonymous/standard-0.0.1.aacockpit.xml", label: "0.4 standard" },
  { file: "AATeam/classic.aacockpit.xml", label: "0.4 classic" }
];
export const CLASSIC_HUD_OPTIONS: Option[] = [
  { value: HUD_029, raw: "0.2.9" },
  ...HUD_FILES_04.map((h) => ({ value: h.file, raw: h.label }))
];

// a 0.4 HUD is chosen: COCKPIT_FILE names one (a name the game no longer has reads as its default, the first)
export function is04(cockpitFile: string): boolean {
  return cockpitFile.trim() !== "";
}

// the row's value from COCKPIT_FILE, and the settings for a value
export function classicHudChoice(cockpitFile: string): string {
  if (!is04(cockpitFile)) return HUD_029;
  return HUD_FILES_04.some((h) => h.file === cockpitFile) ? cockpitFile : HUD_FILES_04[0].file;
}
export function classicHudValues(choice: string): [string, string][] {
  const file = HUD_FILES_04.some((h) => h.file === choice) ? choice : "";
  return [
    ["COCKPIT_FILE", file],
    ["SHOW_HUD", "1"]
  ];
}
