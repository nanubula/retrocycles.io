// A persistent team's mark: its own mark and colour, else (an archive team, nothing
// chosen yet) its initials on a plain grey square, so no colour stands for a team that never chose one.
import type { TeamRef } from "../../../platform/tournamentTypes";
import { initialsOf } from "../../../platform/history";

export const PLAIN_COLOUR = "#2b333f";

export function plainTeam(t: { id: string; name: string; mark?: string | null; colour?: string | null }): TeamRef {
  return { id: t.id, name: t.name, tag: (t.mark ?? "").trim() || initialsOf(t.name), colour: t.colour || PLAIN_COLOUR };
}

// an archive event as its replay shows it: every team reference takes the plain grey, so the
// replay leaves the team's colour out and shows the game's own team colours (a Ladle match is blue
// against gold). The rest of the page shows each team's own colour (every
// team has a colour as part of its mark)
export function archiveLook<T extends { history?: unknown }>(e: T): T {
  if (!e.history) return e;
  const walk = (v: unknown): unknown => {
    if (Array.isArray(v)) return v.map(walk);
    if (!v || typeof v !== "object") return v;
    const o = v as Record<string, unknown>;
    const out: Record<string, unknown> = {};
    for (const k of Object.keys(o)) out[k] = walk(o[k]);
    if (typeof o.id === "string" && typeof o.name === "string" && "tag" in o && "colour" in o) out.colour = PLAIN_COLOUR;
    return out;
  };
  return walk(e) as T;
}
