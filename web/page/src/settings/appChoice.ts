// What an invite link (?join=, ?connect=) does in a computer's browser (components/AppChoice.tsx): ask first, the app or
// the browser, or play in the browser at once ("always play in the browser" on that panel). A page choice of this
// device, kept in localStorage (`rc.appChoice`: "browser", nothing for ask, the default). Settings > Player has its row
// (`app-choice`), so ALWAYS has an undo; only where the panel shows: a browser on a computer, not the desktop client,
// the embed, a phone or a tablet.
import { useSyncExternalStore } from "react";

export type AppChoice = "ask" | "browser";

export const APP_CHOICE_KEY = "rc.appChoice";

function read(): AppChoice {
  try {
    return localStorage.getItem(APP_CHOICE_KEY) === "browser" ? "browser" : "ask";
  } catch {
    // no storage: asked each time
    return "ask";
  }
}

let choice: AppChoice | null = null;
const listeners = new Set<() => void>();

export function appChoice(): AppChoice {
  if (choice === null) choice = read();
  return choice;
}

export function setAppChoice(next: AppChoice): void {
  if (next === appChoice()) return;
  choice = next;
  try {
    if (next === "browser") localStorage.setItem(APP_CHOICE_KEY, "browser");
    else localStorage.removeItem(APP_CHOICE_KEY);
  } catch {
    // not kept: the choice lasts for this page load
  }
  for (const fn of listeners) fn();
}

export function useAppChoice(): AppChoice {
  return useSyncExternalStore(
    (fn) => {
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    appChoice,
    appChoice
  );
}

// the row shows where the panel can show (desktopLinksModel.ts appOfferOf: a browser, on a computer)
export function appChoiceRowShown(s: { desktop: boolean; embed: boolean; device: "phone" | "tablet" | "desktop" }): boolean {
  return !s.desktop && !s.embed && s.device === "desktop";
}
