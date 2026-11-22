// Dates of past events: the archive knows days only (startsAt is noon UTC of the day),
// so an archive event's day is written in UTC: in the visitor's own zone noon UTC can fall on the
// next or the day before. A new event's day is the visitor's, as on the rest of the pages.
import { currentLang } from "../../../i18n";

// "Sun, Nov 1, 2026" (year: false: "Sun, Nov 1"); short: "Nov 1, 2026" without the weekday
export function dayText(at: number, archive: boolean, year = true, weekday = true): string {
  return new Intl.DateTimeFormat(currentLang(), {
    ...(weekday ? { weekday: "short" } : {}),
    month: "short",
    day: "numeric",
    ...(year ? { year: "numeric" } : {}),
    ...(archive ? { timeZone: "UTC" } : {})
  }).format(at * 1000);
}

// "Nov 2009" (a name's first or last use on a team page)
export function monthText(at: number): string {
  return new Intl.DateTimeFormat(currentLang(), { month: "short", year: "numeric", timeZone: "UTC" }).format(at * 1000);
}

// the year in UTC
export function yearText(at: number): string {
  return String(new Date(at * 1000).getUTCFullYear());
}
