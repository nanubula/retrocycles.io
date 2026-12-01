// The first value of the sign-up's "email me news" box. It is checked only where the platform says
// that this visitor needs no consent first (googleAnalytics.consentRequired false: outside the EEA,
// the UK and Switzerland). There, and when the country is not known, it is unchecked: a box that
// is already checked is not consent under their law.
import type { PlatformState } from "./types";

export function newsDefault(state: PlatformState): boolean {
  return state.mode === "platform" && state.config.googleAnalytics?.consentRequired === false;
}
