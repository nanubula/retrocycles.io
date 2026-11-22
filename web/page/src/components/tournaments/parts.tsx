// The tournament pages' small parts: a team's generated mark, the event's state chip,
// the live word and tag, the lines of a time, and the rules' few markdown forms.
import { Fragment, type ReactNode } from "react";
import type { TeamRef, TournamentState, TournamentSummary } from "../../platform/tournamentTypes";
import { markInk } from "../../platform/tournaments";
import { markFit } from "../../platform/tournamentRules";
import { t, type PlainKey } from "../../i18n";

// a team's mark: its tag (1 to 4 characters, as the captain typed it) on its colour, square (logos
// come later, with moderation); one character larger, four smaller. A side that is not known yet is
// an empty square
export function TeamMark({ team, size = "m" }: { team: TeamRef | null; size?: "s" | "m" | "l" | "xl" }) {
  if (!team) return <span className={"tn-mark is-empty is-" + size} aria-hidden="true" />;
  const fit = markFit(team.tag);
  return (
    <span className={"tn-mark is-" + size + (fit ? " " + fit : "")} style={{ background: team.colour, color: markInk(team.colour) }} aria-hidden="true">
      {team.tag}
    </span>
  );
}

const CHIP: Record<TournamentState, PlainKey> = {
  registration: "tour.chip.registration",
  registration_closed: "tour.chip.closed",
  check_in: "tour.chip.checkIn",
  ready: "tour.chip.ready",
  live: "tour.chip.live",
  finished: "tour.chip.finished",
  cancelled: "tour.chip.cancelled"
};

// the event's state; live is the chip filled red (the screen's one tag), or the red word where the
// screen has its tag already (quiet)
// An event past its start time that the organizer has not started: "starting soon" (or an open sign-up)
// would be false, so the chip says who it waits for.
export function eventLate(e: { state: TournamentState; startsAt: number }, now = Date.now()): boolean {
  return e.state !== "live" && e.state !== "finished" && e.state !== "cancelled" && now > e.startsAt * 1000;
}

export function StateChip({ state, quiet, startsAt }: { state: TournamentState; quiet?: boolean; startsAt?: number }) {
  if (state === "live") return <LiveMark tag={!quiet} />;
  if (startsAt != null && eventLate({ state, startsAt })) return <span className="tn-chip is-ready is-late">{t("tour.chip.late")}</span>;
  return <span className={"tn-chip is-" + state}>{t(CHIP[state])}</span>;
}

// live play is red, and only live play. The way the score sites do it: a match's live state is a
// word in the slot where its time or result goes ("Live", "Game 2"), with its running score beside
// it; a screen has at most one filled tag, on the thing to watch (the hub's card, the home bar, the
// event's hero). No dot, no square, nothing that pulses
export function LiveMark({ text, tag }: { text?: string; tag?: boolean }) {
  return <span className={tag ? "tn-live-tag" : "tn-live"}>{text ?? t("tour.chip.live")}</span>;
}

// the event's name with its number in the accent: LADLE + 184
export function EventName({ e }: { e: Pick<TournamentSummary, "name" | "number"> }) {
  const n = e.number != null ? String(e.number) : null;
  if (!n || !e.name.endsWith(n)) return <>{e.name}</>;
  return (
    <>
      {e.name.slice(0, e.name.length - n.length).trimEnd()} <span className="tn-num">{n}</span>
    </>
  );
}

// the mode's word ("fortress" -> Fortress)
export function modeWord(mode: string): string {
  if (mode === "fortress") return t("home.mode.fort");
  if (mode === "sumo") return t("tour.mode.sumo");
  return mode.charAt(0).toUpperCase() + mode.slice(1);
}

// the rules: headings (##), lists (-), paragraphs and **bold**; nothing else is read as markup
export function Rules({ text }: { text: string }) {
  const blocks: ReactNode[] = [];
  let list: string[] = [];
  let para: string[] = [];
  const flush = () => {
    if (para.length) blocks.push(<p key={blocks.length}>{inline(para.join(" "))}</p>);
    if (list.length)
      blocks.push(
        <ul key={blocks.length}>
          {list.map((l, i) => (
            <li key={i}>{inline(l)}</li>
          ))}
        </ul>
      );
    para = [];
    list = [];
  };
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    const head = /^#{1,4}\s+(.*)$/.exec(line);
    const item = /^[-*]\s+(.*)$/.exec(line);
    if (!line) flush();
    else if (head) {
      flush();
      blocks.push(<h3 key={blocks.length}>{head[1]}</h3>);
    } else if (item) {
      if (para.length) flush();
      list.push(item[1]);
    } else {
      if (list.length) flush();
      para.push(line);
    }
  }
  flush();
  return <div className="tn-rules">{blocks}</div>;
}

function inline(text: string): ReactNode {
  const parts = text.split(/\*\*(.+?)\*\*/g);
  return parts.map((p, i) => (i % 2 ? <strong key={i}>{p}</strong> : <Fragment key={i}>{p}</Fragment>));
}
