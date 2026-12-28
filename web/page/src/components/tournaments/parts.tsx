// The tournament pages' small parts: a team's generated mark, the event's state chip,
// the live word and tag, the lines of a time, and the rules' few markdown forms.
import { Fragment, createContext, useContext, useEffect, useState, type ReactNode } from "react";
import type { Match, TeamRef, TournamentDetail, TournamentState, TournamentSummary } from "../../platform/tournamentTypes";
import { markInk, platformAsset } from "../../platform/tournaments";
import { isSolo, playerFaces } from "../../platform/solo";
import { markFit } from "../../platform/tournamentRules";
import { Icon } from "../Icons";
import { t, type PlainKey } from "../../i18n";

// The pictures of a 1v1 event's players, by the player's team id and by name (playerFaces): under this context a side is a player, so its mark is the
// player's picture, or the name's first letter on grey (no team colors). null: a team event
export const Faces = createContext<ReadonlyMap<string, string> | null>(null);

export function facesOf(e: TournamentSummary | TournamentDetail | null | undefined): ReadonlyMap<string, string> | null {
  if (!isSolo(e)) return null;
  return playerFaces(e && "signups" in e ? e.signups : null, e && "teams" in e ? e.teams : null);
}

// The way from a match to its replay, from wherever it is drawn (Tournaments.tsx gives it): the viewer opens on the
// match's start, and its Back comes back here. null: no way
export const PlayReplay = createContext<((m: Match) => void) | null>(null);

// the play button of a match with a recording: beside the match's own button, never in it. word: with "Replay" on it
export function ReplayButton({ m, word = false, className }: { m: Match; word?: boolean; className: string }) {
  const play = useContext(PlayReplay);
  if (!play) return null;
  const say = t("hist.play", { a: m.a?.name ?? "?", b: m.b?.name ?? "?" });
  return (
    <button type="button" className={className} aria-label={say} data-tip={say} onClick={() => play(m)}>
      <Icon name="play" className="ko-rep-icon" />
      {word && t("hist.replay")}
    </button>
  );
}

export function PlayerFace({ name, url, size = "m" }: { name: string; url?: string | null; size?: "s" | "m" | "l" | "xl" }) {
  const [failed, setFailed] = useState(false);
  useEffect(() => setFailed(false), [url]);
  if (url && !failed) return <img className={"tn-mark is-face is-" + size} src={platformAsset(url)} alt="" loading="lazy" decoding="async" onError={() => setFailed(true)} />;
  const letter = [...name.trim()].find((c) => /[\p{L}\p{N}]/u.test(c)) ?? [...name.trim()][0] ?? "?";
  return (
    <span className={"tn-mark is-face is-one is-" + size} aria-hidden="true">
      {letter.toUpperCase()}
    </span>
  );
}

// a team's mark: its tag (1 to 4 characters, as the captain typed it) on its colour, square (logos
// come later, with moderation); one character larger, four smaller. A side that is not known yet is
// an empty square (a player's: a circle)
export function TeamMark({ team, size = "m" }: { team: TeamRef | null; size?: "s" | "m" | "l" | "xl" }) {
  const faces = useContext(Faces);
  if (!team) return <span className={"tn-mark is-empty is-" + size + (faces ? " is-face" : "")} aria-hidden="true" />;
  if (faces) return <PlayerFace name={team.name} url={faces.get(team.id) ?? faces.get(team.name.toLowerCase())} size={size} />;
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
  const digits = e.number != null ? String(e.number) : null;
  if (!digits || !e.name.endsWith(digits)) return <>{e.name}</>;
  const n = e.name.endsWith("#" + digits) ? "#" + digits : digits;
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
  if (mode === "sumo_1v1") return t("s1.mode");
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
