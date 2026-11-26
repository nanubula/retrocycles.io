// What plays behind the home menu: the event highlights that the platform
// names (platform/home.ts), or always the attract scene. A page choice of this device, kept in localStorage
// (`rc.menuBackground`: "scene" while the scene is chosen, nothing for the highlights, the default).
import { useSyncExternalStore } from "react";

export type MenuBackground = "highlights" | "scene";

const KEY = "rc.menuBackground";

function read(): MenuBackground {
  try {
    return localStorage.getItem(KEY) === "scene" ? "scene" : "highlights";
  } catch {
    return "highlights";
  }
}

let choice: MenuBackground = read();
const listeners = new Set<() => void>();

export function menuBackground(): MenuBackground {
  return choice;
}

export function setMenuBackground(next: MenuBackground): void {
  if (next === choice) return;
  choice = next;
  try {
    if (next === "scene") localStorage.setItem(KEY, "scene");
    else localStorage.removeItem(KEY);
  } catch {
    // blocked storage: the choice lasts for this page load
  }
  for (const fn of listeners) fn();
}

export function useMenuBackground(): MenuBackground {
  return useSyncExternalStore(
    (fn) => {
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    menuBackground,
    menuBackground
  );
}
