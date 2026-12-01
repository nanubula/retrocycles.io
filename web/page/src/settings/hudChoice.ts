// The desktop client's classic HUD (Settings, HUD, under the HUD style CLASSIC): the 0.2.9 HUD or a 0.4 HUD.
// COCKPIT_FILE says it; MODERN or CLASSIC itself is INTERFACE_HUD (settings/hudStyle.ts followInterfaceHud).
import type { HostCockpit } from "../aa/host/interface";
import type { Option } from "./schema";

// the classic HUD row: the game's 0.2.9 HUD (COCKPIT_FILE empty) or one of the 0.4 HUDs that come with the game
// (COCKPIT_FILE its name; src/tron/cockpit/cCockpitFiles.cpp), then the player's own files in the cockpit folder, as the
// game lists them (interface.ts onHostCockpits)
export const HUD_029 = "0.2.9";
export const HUD_FILES_04: { file: string; label: string }[] = [
  { file: "Anonymous/standard-0.0.1.aacockpit.xml", label: "0.4 standard" },
  { file: "AATeam/classic.aacockpit.xml", label: "0.4 classic" }
];
export const CLASSIC_HUD_OPTIONS: Option[] = [
  { value: HUD_029, raw: "0.2.9" },
  ...HUD_FILES_04.map((h) => ({ value: h.file, raw: h.label }))
];

// a player's own file by its name, without the ending every HUD file has
export function ownHudLabel(file: string): string {
  return file.replace(/\.aacockpit\.xml$/i, "");
}

// the row's options: 0.2.9, the built-in 0.4 HUDs, the player's own files (the game's list; none before it says it), and a
// value COCKPIT_FILE has that is none of them, as itself
export function classicHudOptions(files: HostCockpit[] | null, cockpitFile = ""): Option[] {
  const options: Option[] = [...CLASSIC_HUD_OPTIONS];
  for (const f of files ?? []) {
    if (f.builtIn || options.some((o) => o.value === f.file)) continue;
    options.push({ value: f.file, raw: ownHudLabel(f.title || f.file) });
  }
  const now = classicHudChoice(cockpitFile);
  if (!options.some((o) => o.value === now)) options.push({ value: now, raw: ownHudLabel(now) });
  return options;
}

// a 0.4 HUD is chosen: COCKPIT_FILE names one
export function is04(cockpitFile: string): boolean {
  return cockpitFile.trim() !== "";
}

// the row's value from COCKPIT_FILE (a name the page does not know stays as it is), and the settings for a value
export function classicHudChoice(cockpitFile: string): string {
  return is04(cockpitFile) ? cockpitFile : HUD_029;
}
// a name with a blank, a quote or a backslash goes in quotes, " and \ escaped: the game writes it so too and reads it
// back without them (src/tron/cockpit/cCockpit.cpp cCockpitFileLine, cCockpitFileFromLine)
export function cockpitFileText(file: string): string {
  return /[\s"'\\]/.test(file) ? '"' + file.replace(/["\\]/g, "\\$&") + '"' : file;
}
export function classicHudValues(choice: string): [string, string][] {
  return [
    ["COCKPIT_FILE", choice === HUD_029 ? "" : cockpitFileText(choice)],
    ["SHOW_HUD", "1"]
  ];
}
