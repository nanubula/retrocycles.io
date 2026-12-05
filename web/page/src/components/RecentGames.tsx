// Replays: the home menu's REPLAYS line, a full opaque page in the Server Browser's frame (its
// BACK, plate, a context line, the board and the docked details; servers.css, recent.css, replays.css), as
// the Leaderboards page is. Two sections in the plate beside the title: MY GAMES (below) and PICKUP
// MATCHES (PickupMatches.tsx: public replays of our pickup rooms, with no sign-in; FIND a player in the
// plate). The section chosen last stays for the browser session; at first My games when the player has
// games, else Pickup matches. While the platform has pickup replays off (404) there are no sections.
// MY GAMES: the player's own games in one list, newest first, one row a session (one visit to a
// server: until the player leaves it or goes to another; pickup matches: in a row in one room,
// recentModel.ts recentRows), and the focused row's details at the right. A session of more than one
// match opens onto its matches, in the order played (the row or its arrow; Right and Left): a match's
// row shows its own result, and its details watch from it. Where every match is one round (Quick
// Play) the matches are counted and won, not the rounds (localGamesModel.ts oneRoundEach):
// - Games our rooms recorded (tier 1, platform/playerReplays.ts): only the players of a round see them,
//   for 7 days. Their details read the rounds from the platform (each round's winner, YOU WON when
//   it was the player's team, its length and the player's score), WATCH plays the session's pack, SHARE makes a share link of the
//   session and the share mark on a round one of that round. No KEEP or DELETE: the platform deletes
//   them after 7 days.
// - Games recorded on this device (tier 3, "Record my games on this device", platform/localGames.ts):
//   WATCH (from the first round, or from a round pressed in the list), KEEP and DELETE; no SHARE yet
//   (clip upload comes later). A device session that is the same game as a room's session is not
//   listed: the room's copy is (recentModel.ts sameGame), and its details say so in one quiet line.
// - The rows never name the map (its file name means nothing to a player): the mode, and in a round's
//   row the winner (YOU WON when it was the player's team); a room's round from before the rooms sent the winner, or one that nobody won,
//   says the player's place by score.
// - SHARE LINKS (a tab beside GAMES while the platform has replays for this player): the links the
//   player made, what each shows, when it stops working; the focused one's address with COPY, WATCH
//   (the link as others see it) and DELETE LINK (asks once).
// - WATCH plays in the replay viewer of the tournament history (tournaments/history/Replay.tsx, its
//   `local` form) on this page; BACK there comes back here. The chat of the room's games is their
//   public chat, for their players; a share link has no chat.
// - A pickup match's link opened (`match`, the /pickup/<id> path, App): the viewer on the match as WATCH
//   plays it, over PICKUP MATCHES (BACK goes to the list); a link that does not work says so.
// - A share link opened (`shared`, the /replay/<token> path, App): the viewer on the link's game with
//   no sign-in, BACK goes into the game; a dead link says so calmly, with a way into the game.
// - The line is always in the home menu. The context line: the tabs (with the
//   platform), SAVE GAMES ON THIS DEVICE with OFF ON (the same setting as the Settings row,
//   RECORD_LOCAL), SETTINGS (the space), the space the device's games use of the cap, and DELETE ALL
//   in the plate for the device's games (asks once).
// - The empty state says plainly which games show here: our rooms (and some community servers) record
//   them for signed-in players; this device saves them on any server, with no sign-in. Its acts turn
//   saving on and, signed out, open the sign-in. With replays off on the platform it does not talk
//   about the rooms.
// - A client without the replay calls (a bundle built without the player) lists the games and says it cannot
//   play them yet.
// - CLIPS: the third section while the platform has clips on
//   (404: none, and no CLIP in the viewer). The viewer's CLIP panel saves clips of the player's room
//   rounds, of pickup matches and of rounds on this device (that one round is uploaded); a clip's
//   link (/clip/<token>, App) plays in ClipView here, its window in a loop. My games: KEEP keeps a
//   room's game past 7 days (429 kept_full: one calm line with the cap), DOWNLOAD saves its record
//   (.rcgp).
// - Keys (App hands them here first): Up/Down move along the rows (the details follow), Home / End,
//   Right opens a session and goes into it, Left goes out and closes it, Enter watches; Esc is App's (on a phone it closes the details first). In the viewer, its own keys.
// - A phone: the board alone; a row opens its details full width, BACK goes to the list.
import { Fragment, forwardRef, useCallback, useEffect, useImperativeHandle, useMemo, useRef, useState, useSyncExternalStore, type ReactNode } from "react";
import type { ReplayEngine, GraphicsSettings } from "../platform/replay";
import type { ReplayPack } from "../platform/replayPack";
import type { TourSource } from "../platform/tournaments";
import { deleteAll, deleteSession, roundBytes, roundView, setKeep, setRecordOn, useLocalSessions, useRecordPrefs, type LocalRound, type LocalSession } from "../platform/localGames";
import { platformState, subscribePlatform } from "../platform/session";
import { Switch } from "./settings/controls";
import { localMatches, oneRoundEach, summaryOf, youWon, type SessionMatch } from "../platform/localGamesModel";
import { deviceRoundOf, mergeSessions, pickupKey, recentRows, roundResult, serverMatches, serverModeOf, serverSeconds, type PickupVisit, type RecentEntry, type RecentRow, type ReplayShare, type ServerRound, type ServerSession, type ServerSessionDetail, type RoundResult } from "../platform/recentModel";
import { PlatformError } from "../platform/client";
import { isGone, loadShared, roundViews, shareLink, useServerGames, useSessionDetails, type ServerGames, type SessionDetails } from "../platform/playerReplays";
import { clipViewer, laterViewer, oneRecording, packViewer, viewerEvent, viewerSource } from "../platform/recentViewer";
import { clockText } from "../platform/history";
import { Replay, type ReplayHandle } from "./tournaments/history/Replay";
import { Colored, stripColors } from "./Colored";
import { Icon } from "./Icons";
import { num, t, type PlainKey } from "../i18n";
import { MatchDetails, PickupMatches, Scoreline, pickupModeWord, type PickupHandle } from "./PickupMatches";
import { LIVE_PICKUP, pickupLink, usePickupList } from "../platform/pickupReplays";
import { dayGroups, firstSection, pickupIdOf, pickupMomentOf, shownSection, withoutMoment, type PickupFilter, type PickupMatch, type PickupMode, type Section } from "../platform/pickupModel";
import { recordTeamColour } from "./tournaments/history/replay/pure";
import { ClipsSection, type ClipsHandle } from "./ClipsSection";
import { clipLink, clipOfSave, isKeptFull, LIVE_CLIPS, saveFile, useClips, type ClipsApi } from "../platform/clips";
import { linkCopied } from "../platform/shareEvents";
import { CLIP_EMBED, EMBED, clipOutLink, fullPageLink, pageRoot } from "../links";
import { isDesktop } from "../aa/host/interface";
import { fileStem, type ClipInfo, type ClipOrigin, type MyClip, type TronstatsClip } from "../platform/clipsModel";
import type { ClipHost, ClipPlay } from "./tournaments/history/Replay";
import { removeDraft, useDrafts, type ClipDraft } from "../platform/liveClips";
import { pickupAtPress, roundAtPress } from "../platform/clipsModel";

export interface RecentGamesHandle {
  key(e: KeyboardEvent): boolean;
}


interface RecentGamesProps {
  open: boolean;
  engine: ReplayEngine | null; // null: the client cannot play recordings (or is not ready)
  graphics?: GraphicsSettings | null;
  onBack(): void;
  // the Settings sheet on REPLAYS, where the switch and the space are; none (the desktop client's clip viewer:
  // it never changes the player's settings): no SETTINGS and no save switch
  onSettings?: (() => void) | null;
  // the sign-in, for the room's games; none (the clip viewer): no sign-in act in the list
  onSignIn?: (() => void) | null;
  shared?: string | null; // a share link's token: the page plays that link's game (the share view)
  clip?: string | null; // a clip link's token: the page plays that clip (ClipView)
  match?: string | null; // a pickup match link's id: the page plays that match once it is read
  onMatch?(): void; // it plays: the link is done with
  onMatchLeft?(): void; // its viewer is closed
}

type Tab = "games" | "links";

type Watch =
  | { kind: "local"; id: string; round: number }
  | { kind: "server"; id: number; round: number }
  | { kind: "link"; token: string }
  | { kind: "pickup"; m: PickupMatch; round: number; t?: number } // t: from that second of the round (a link's moment)
  | { kind: "clip"; c: MyClip } // one of the player's clips, as its link plays it
  | { kind: "tronstats"; c: TronstatsClip }; // a tronstats clip from our copy of its pickup match

// the section the player chose last, for this browser session
const SECTION_KEY = "rc.replaysSection";

function rememberedSection(): string | null {
  try {
    return sessionStorage.getItem(SECTION_KEY);
  } catch {
    return null;
  }
}

// the newest draft the player has seen on this page (its press, ms)
const DRAFTS_SEEN_KEY = "rc.clipDraftsSeen";

function seenDrafts(): number {
  try {
    return Number(localStorage.getItem(DRAFTS_SEEN_KEY)) || 0;
  } catch {
    return Infinity;
  }
}

function saveSeenDrafts(at: number): void {
  try {
    localStorage.setItem(DRAFTS_SEEN_KEY, String(at));
  } catch {
    /* not remembered */
  }
}

function rememberSection(s: Section): void {
  try {
    sessionStorage.setItem(SECTION_KEY, s);
  } catch {
    /* not remembered */
  }
}

// a share link being made or shown in the details (of a session, or one of its rounds)
interface Sharing {
  key: string; // the entry's key
  what: { sessionId: number } | { roundId: number };
  round: number | null; // the round's number in the session, for its label
  state: "making" | "ready" | "failed";
  token: string | null;
  error: string | null;
}

const MODE_KEY: Record<string, PlainKey> = {
  deathmatch: "recent.mode.deathmatch",
  fortress: "recent.mode.fortress",
  "1v1": "recent.mode.1v1",
  sumo: "recent.mode.sumo",
  ctf: "recent.mode.ctf"
};

export function modeWord(mode: string | null): string | null {
  return mode && MODE_KEY[mode] ? t(MODE_KEY[mode]) : null;
}

export function sizeWords(bytes: number): string {
  if (bytes <= 0) return t("recent.mb", { n: num(0) });
  const mb = bytes / (1024 * 1024);
  if (mb >= 1) return t("recent.mb", { n: num(mb, { maximumFractionDigits: mb < 10 ? 1 : 0 }) });
  return t("recent.kb", { n: num(Math.max(1, Math.round(bytes / 1024))) });
}

// "Today 21:30", "Yesterday 9:05", else the date and the time in the player's language
export function whenWords(ms: number): string {
  const d = new Date(ms);
  const time = d.toLocaleTimeString(undefined, { hour: "numeric", minute: "2-digit" });
  const day = (x: Date) => new Date(x.getFullYear(), x.getMonth(), x.getDate()).getTime();
  const days = Math.round((day(new Date()) - day(d)) / 86400000);
  if (days === 0) return t("recent.today", { time });
  if (days === 1) return t("recent.yesterday", { time });
  const sameYear = d.getFullYear() === new Date().getFullYear();
  return d.toLocaleDateString(undefined, { month: "short", day: "numeric", ...(sameYear ? {} : { year: "numeric" }) }) + "  " + time;
}

// a day: "Nov 26"
function dayWords(ms: number): string {
  const d = new Date(ms);
  const sameYear = d.getFullYear() === new Date().getFullYear();
  return d.toLocaleDateString(undefined, { month: "short", day: "numeric", ...(sameYear ? {} : { year: "numeric" }) });
}

// the time of day only, for a row under its day's head: "21:30"
export function timeWords(ms: number): string {
  return new Date(ms).toLocaleTimeString(undefined, { hour: "numeric", minute: "2-digit" });
}

// a day's head over its rows: TODAY, YESTERDAY, else the date
export function dayHead(g: { day: number; rel: 0 | 1 | null }): string {
  return g.rel === 0 ? t("recent.day.today") : g.rel === 1 ? t("recent.day.yesterday") : dayWords(g.day);
}

// the team's colour in the game (a round's winner), for its square; none: no square
function teamSwatch(name: string | null) {
  const c = name ? recordTeamColour(name) : null;
  return c ? <i className="rg-swatch" style={{ background: c }} aria-hidden="true" /> : null;
}

const RETENTION_MS = 7 * 86400000; // the platform keeps a round 7 days

const serverName = (s: LocalSession) => (s.server ? s.server : s.address ? s.address.replace(/^wss?:\/\//, "") : t("recent.unknownServer"));

// what a row shows, of either kind
interface RowFacts {
  name: string;
  mode: string | null;
  where: string | null; // a quiet word under the name: "community server", "on this device"
  at: number; // ms
  seconds: number;
  rounds: number;
  matches: number; // 1 where they are not known
  each: boolean; // every match is one round: the matches are counted and won
  score: number | null;
  won: number | null; // the rounds (each: the matches) the player's team won; null: no round says who won
  watched: boolean; // the player only watched
  kept: boolean;
}

// the player's result in a row or the details: YOU WON n OF m, NO ROUNDS WON or WATCHED, the score
function Result({ f, big = false }: { f: RowFacts; big?: boolean }) {
  return (
    <span className={"rg-result" + (big ? " is-big" : "")}>
      <span className="rg-result-top">
        {f.watched ? (
          <span className="rg-result-quiet">{t("recent.result.watched")}</span>
        ) : f.won !== null && f.won > 0 ? (
          <>
            <span className="rg-youwon">{t("recent.result.youWon")}</span>
            <span className="rg-of">
              {t("recent.result.of", { won: num(f.won), n: num(f.each ? f.matches : f.rounds) })}{" "}
              <span className="rg-of-word">{f.each ? t("recent.result.matches", { n: f.matches }) : t("recent.result.rounds", { n: f.rounds })}</span>
            </span>
          </>
        ) : f.won === 0 ? (
          <span className="rg-result-quiet">{f.each ? t("recent.result.noMatches") : t("recent.result.none")}</span>
        ) : null}
      </span>
      {f.score !== null && !f.watched && (
        <span className="rg-result-score">
          {t("recent.result.score")} <span className="rg-result-n">{num(f.score)}</span>
        </span>
      )}
    </span>
  );
}

// the matches of a session (none known: a room's rounds not read yet)
function matchesOf(e: RecentEntry, details: SessionDetails): SessionMatch[] {
  if (e.kind === "local") return localMatches(e.s);
  if (e.kind === "pickup") return [];
  const d = details.get(e.s.id);
  return d && d !== "failed" ? serverMatches(d.rounds, e.s.mode) : [];
}

function factsOf(e: RecentRow, mixed: boolean, details: SessionDetails): RowFacts {
  if (e.kind === "visit") {
    const first = e.items[0].p.m;
    const last = e.items[e.items.length - 1].p.m;
    return {
      name: first.room,
      mode: pickupModeWord(first.mode),
      where: t("replays.pickup"),
      at: first.startedAt * 1000,
      seconds: Math.max(0, last.endedAt - first.startedAt),
      rounds: e.items.reduce((a, x) => a + x.p.m.rounds, 0),
      matches: e.items.length,
      each: true,
      score: null,
      won: e.items.filter((x) => x.p.won).length,
      watched: false,
      kept: false
    };
  }
  if (e.kind === "pickup") {
    // a pickup match: public (as in Pickup matches), always kept
    const m = e.p.m;
    return {
      name: m.room,
      mode: pickupModeWord(m.mode),
      where: t("recent.pickup"),
      at: m.startedAt * 1000,
      seconds: Math.max(0, m.endedAt - m.startedAt),
      rounds: m.rounds,
      matches: 1,
      each: false,
      score: null,
      won: null,
      watched: false,
      kept: false
    };
  }
  if (e.kind === "server") {
    const s = e.s;
    const ms = matchesOf(e, details);
    const quick = serverModeOf(s.mode) === "deathmatch" && s.rounds > 1; // known before the rounds are read
    return {
      name: s.server,
      mode: modeWord(serverModeOf(s.mode)),
      where: s.source === "community" ? t("recent.community") : null,
      at: s.startedAt * 1000,
      seconds: serverSeconds(s),
      rounds: s.rounds,
      matches: quick ? s.rounds : Math.max(1, ms.length),
      each: quick || oneRoundEach(ms),
      score: s.score,
      won: typeof s.roundsWon === "number" ? s.roundsWon : null,
      watched: false,
      kept: !!s.kept
    };
  }
  const sum = summaryOf(e.s);
  const ms = localMatches(e.s);
  const watched = e.s.rounds.length > 0 && e.s.rounds.every((r) => r.spectating);
  const told = e.s.rounds.some((r) => !r.spectating && r.winner && r.team);
  return {
    name: serverName(e.s),
    mode: modeWord(e.s.mode),
    where: mixed ? t("recent.here") : null,
    at: e.s.startedAt,
    seconds: sum.seconds,
    rounds: sum.rounds,
    matches: Math.max(1, ms.length),
    each: oneRoundEach(ms),
    score: sum.score,
    won: told ? e.s.rounds.filter(youWon).length : null,
    watched,
    kept: e.s.keep
  };
}

// "5 matches", else "8 rounds": the second line of a row's length
function countWords(f: Pick<RowFacts, "matches" | "rounds">): string {
  return f.matches > 1 ? t("recent.matches", { n: f.matches }) : t("pickup.rounds", { n: f.rounds });
}

// ---- a session's matches -----------------------------------------------------------------------

// a row under an open session: one of its matches, or a pickup match of a pickup session
type Child = { id: string; kind: "match"; m: SessionMatch } | { id: string; kind: "pickup"; e: PickupVisit["items"][number] };

const matchId = (key: string, n: number) => key + "#" + n;

function childrenOf(row: RecentRow, details: SessionDetails): Child[] {
  if (row.kind === "visit") return row.items.map((e) => ({ id: e.key, kind: "pickup", e }));
  if (row.kind === "pickup") return [];
  const ms = matchesOf(row, details);
  if (ms.length > 1) return ms.map((m) => ({ id: matchId(row.key, m.n), kind: "match", m }));
  return [];
}

// does it open: it has more than one match (a room's Quick Play session is known to before its rounds are read)
function opens(row: RecentRow, details: SessionDetails): boolean {
  if (row.kind === "visit") return true;
  if (row.kind === "server" && serverModeOf(row.s.mode) === "deathmatch" && row.s.rounds > 1) return details.get(row.s.id) !== "failed";
  return childrenOf(row, details).length > 1;
}

// a round's result in words: YOU WON, or the winner with its team's colour
function RoundWords({ result, watched = false, cut = false }: { result: RoundResult | null; watched?: boolean; cut?: boolean }) {
  if (watched) return <>{t("recent.d.watchedRound")}</>;
  if (!result) return <>{cut ? t("recent.d.cut") : ""}</>;
  if (result.kind === "you") return <>{t("recent.d.youWon")}</>;
  if (result.kind === "place") return <>{t("recent.d.place", { place: num(result.place), of: num(result.of) })}</>;
  return (
    <>
      {teamSwatch(result.team)}
      {t("recent.d.wonBy", { team: stripColors(result.team) })}
    </>
  );
}

function localResult(r: LocalRound): RoundResult | null {
  return youWon(r) ? { kind: "you" } : r.winner ? { kind: "team", team: r.winner } : null;
}

// a round as the details list it
interface RoundLine {
  key: string;
  i: number; // its place in the session
  result: RoundResult | null;
  watched: boolean;
  cut: boolean;
  seconds: number;
  score: number | null;
  shareId: number | null; // a room's round: its link
}

function localLines(s: LocalSession): RoundLine[] {
  return s.rounds.map((r, i) => ({ key: r.serial + ":" + r.unixTime, i, result: localResult(r), watched: r.spectating, cut: !!r.cut, seconds: r.length, score: r.spectating ? null : r.score, shareId: null }));
}

function serverLines(rounds: ServerRound[]): RoundLine[] {
  return rounds.map((r, i) => ({ key: String(r.id), i, result: roundResult(r), watched: false, cut: false, seconds: Math.max(0, r.endedAt - r.startedAt), score: r.score, shareId: r.id }));
}

// a match's result: its one round's, else how many of its rounds the player's team won
function MatchResult({ m, line, big = false }: { m: SessionMatch; line: RoundLine | null; big?: boolean }) {
  if (m.rounds > 1 || !line)
    return <Result f={{ name: "", mode: null, where: null, at: m.at, seconds: m.seconds, rounds: m.rounds, matches: 1, each: false, score: m.score, won: m.won, watched: m.watched, kept: false }} big={big} />;
  const you = line.result?.kind === "you" && !line.watched;
  return (
    <span className={"rg-result" + (big ? " is-big" : "")}>
      <span className="rg-result-top">
        {(line.watched || line.result || line.cut) && (
          <span className={you ? "rg-youwon" : "rg-wonby"}>
            <RoundWords result={line.result} watched={line.watched} cut={line.cut} />
          </span>
        )}
      </span>
      {m.score !== null && !m.watched && (
        <span className="rg-result-score">
          {t("recent.result.score")} <span className="rg-result-n">{num(m.score)}</span>
        </span>
      )}
    </span>
  );
}

// the rounds in the details, pressed to watch from there: under a head for each match; where every match is one round, the
// matches themselves
function RoundList({ lines, matches, canWatch, onWatch, onShare }: { lines: RoundLine[]; matches: SessionMatch[]; canWatch: boolean; onWatch(i: number): void; onShare?(id: number, n: number): void }) {
  const each = oneRoundEach(matches);
  const heads = matches.length > 1 && !each;
  return (
    <ol className="sb-roster rg-rounds">
      {lines.map((r) => {
        const m = matches.find((x) => r.i >= x.first && r.i < x.first + x.rounds);
        const n = each ? r.i + 1 : r.i - (m?.first ?? 0) + 1;
        return (
          <Fragment key={r.key}>
            {heads && m && m.first === r.i && (
              <li className="rg-round-head">
                <span>{t("recent.d.match", { n: m.n })}</span>
                <span className="rg-round-head-at">{timeWords(m.at)}</span>
              </li>
            )}
            <li className={r.shareId !== null ? "rg-round-line" : undefined}>
              <button type="button" className="rg-round" disabled={!canWatch} onClick={() => onWatch(r.i)}>
                <span className="rg-round-n">{each ? t("recent.d.match", { n }) : t("recent.d.round", { n })}</span>
                <span className={"rg-round-won" + (r.result?.kind === "you" && !r.watched ? " is-you" : "")}>
                  <RoundWords result={r.result} watched={r.watched} cut={r.cut} />
                </span>
                <span className="rg-round-len">{clockText(r.seconds)}</span>
                <span className="rg-round-score">{r.score === null ? "" : num(r.score)}</span>
              </button>
              {r.shareId !== null && onShare && (
                <button type="button" className="rg-round-share" aria-label={t("recent.shareRound", { n })} data-tip={t("recent.shareRound", { n })} onClick={() => onShare(r.shareId as number, n)}>
                  <Icon name="link" />
                </button>
              )}
            </li>
          </Fragment>
        );
      })}
    </ol>
  );
}

// ---- the viewer's side ------------------------------------------------------------------------

// a device session: its rounds' files from IndexedDB, one pack, its chat
function localSource(s: LocalSession, bytes: (session: string, serial: number) => Promise<ArrayBuffer | null>): TourSource {
  const index = oneRecording(
    s.id,
    s.startedAt,
    s.rounds.map((r) => ({ n: r.serial, fileUrl: "local/" + s.id + "/" + r.serial + ".rcgr", won: !!r.winner })),
    s.chat.length > 0,
    "local/" + s.id + "/pack"
  );
  const pack = async (): Promise<ReplayPack> => {
    const rounds = new Map<string, ArrayBuffer>();
    for (const r of s.rounds) {
      const b = await bytes(s.id, r.serial);
      if (b) rounds.set(r.serial + ".rcgr", b);
    }
    return { rounds, chat: s.chat, sides: [], names: null, events: null };
  };
  return viewerSource({
    replays: () => Promise.resolve(index),
    file: async (url) => {
      const serial = Number(url.split("/").pop()?.replace(/\.rcgr$/, ""));
      const b = await bytes(s.id, serial);
      if (!b) throw new Error("gone");
      return b;
    },
    chat: () => Promise.resolve(s.chat),
    pack
  });
}

// ---- copying a link ---------------------------------------------------------------------------

export async function copyText(text: string, field: HTMLInputElement | null): Promise<boolean> {
  try {
    await navigator.clipboard.writeText(text);
    return true;
  } catch {
    if (!field) return false;
    field.focus();
    field.select();
    try {
      return document.execCommand("copy");
    } catch {
      return false;
    }
  }
}

const PHONE = typeof window !== "undefined" && window.matchMedia ? window.matchMedia("(max-width: 760px)") : ({ matches: false } as MediaQueryList);

const roundsOf = (details: SessionDetails, id: number): ServerRound[] | null => {
  const d = details.get(id);
  return d && d !== "failed" ? d.rounds : null;
};

// ---- the page ---------------------------------------------------------------------------------

export const RecentGames = forwardRef<RecentGamesHandle, RecentGamesProps>(function RecentGames({ open, engine, graphics = null, onBack, onSettings, onSignIn, shared = null, clip = null, match = null, onMatch, onMatchLeft }, ref) {
  const stored = useLocalSessions();
  const prefs = useRecordPrefs();
  const platform = useSyncExternalStore(subscribePlatform, platformState);
  const server: ServerGames = useServerGames(open && !shared && !clip);
  const list = stored;
  const on = prefs.on;
  const setOn = setRecordOn;
  // null while the platform is not known yet: no word about signing in until it is
  const signedIn = platform.mode === "loading" ? null : platform.mode === "platform" && !!platform.user;
  const cap = prefs.capMb * 1024 * 1024;
  const bytes = roundBytes;
  const local = useMemo(() => (Array.isArray(list) ? list : []), [list]);
  const serverOn = server.status === "ready";
  const entries = useMemo(() => mergeSessions(serverOn ? server.sessions : [], local, serverOn ? server.pickup ?? [] : []), [serverOn, server.sessions, server.pickup, local]);
  const shares = useMemo(() => (serverOn ? server.shares ?? [] : []), [serverOn, server.shares]);
  const mixed = entries.some((e) => e.kind === "server") && entries.some((e) => e.kind === "local");
  const [tab, setTab] = useState<Tab>("games");
  const [focus, setFocus] = useState<string | null>(null);
  const [openRows, setOpenRows] = useState<ReadonlySet<string>>(() => new Set());
  const [linkFocus, setLinkFocus] = useState<string | null>(null);
  const [detail, setDetail] = useState(false); // a phone: the details instead of the list
  const [watch, setWatch] = useState<Watch | null>(null);
  const [sure, setSure] = useState<"one" | "all" | "link" | null>(null);
  const [draftOpen, setDraftOpen] = useState<ClipDraft | null>(null);
  const [draftNote, setDraftNote] = useState<{ id: string; text: string } | null>(null);
  const [sharing, setSharing] = useState<Sharing | null>(null);
  const rootRef = useRef<HTMLDivElement>(null);
  const wasOn = useRef<string | null>(null); // the row pressed last
  const listRef = useRef<HTMLElement | null>(null);
  const setList = useCallback((el: HTMLElement | null) => {
    listRef.current = el;
  }, []);
  const replayRef = useRef<ReplayHandle | null>(null);
  const pickupRef = useRef<PickupHandle>(null);
  const clipsRef = useRef<ClipsHandle>(null);
  const findRef = useRef<HTMLInputElement>(null);

  // Pickup matches: the list for the mode and the player searched (sent 350 ms after the last key)
  const pickupSource = LIVE_PICKUP;
  const [player, setPlayer] = useState("");
  const [askPlayer, setAskPlayer] = useState(player);
  const [pickupMode, setPickupMode] = useState<PickupMode | null>(null);
  const [pickFocus, setPickFocus] = useState<string | null>(null);
  useEffect(() => {
    const timer = window.setTimeout(() => setAskPlayer(player), 350);
    return () => window.clearTimeout(timer);
  }, [player]);
  const filter: PickupFilter = useMemo(() => ({ mode: pickupMode, player: askPlayer }), [pickupMode, askPlayer]);
  const pickup = usePickupList(pickupSource, open && !shared && !clip, filter);
  // Clips: read when the page opens (404: clips off, no word about them anywhere)
  const clipsApi = LIVE_CLIPS;
  const who = platform.mode === "platform" && platform.user ? platform.user.id : null;
  const clips = useClips(clipsApi, open && !shared && !clip, who);
  // the clip key's drafts from games (Clips v2): the one opened in the viewer, and why one did not open
  const drafts = useDrafts();
  // drafts show with the platform's clips off too: they are on this device
  const clipsOn = clips.status === "ready" || clips.status === "signedOut" || clips.status === "failed";
  const clipsShown = clipsOn || drafts.length > 0;
  const clipSignedIn = clips.status !== "signedOut" && platform.mode === "platform" && !!platform.user;
  // the section shows once the platform answered with matches or an error other than off (404)
  const [pickupSeen, setPickupSeen] = useState(false);
  useEffect(() => {
    if (pickup.list.status === "ready" || pickup.list.status === "limited" || pickup.list.status === "failed") setPickupSeen(true);
  }, [pickup.list.status]);
  const pickupShown = pickupSeen && pickup.list.status !== "off";

  // a pickup match's link: the match read, then the viewer on it as from the list
  const [linkFail, setLinkFail] = useState<"dead" | "limited" | "failed" | null>(null);
  const [linkTries, setLinkTries] = useState(0);
  const linked = useRef<string | null>(null);
  useEffect(() => {
    if (!open || !match) return;
    let gone = false;
    setLinkFail(null);
    pickupSource.detail({ id: match }).then(
      ({ match: m }) => {
        if (gone) return;
        linked.current = m.id;
        setChosen("pickup");
        setPickFocus(m.id);
        // the link's moment (?round=&t=), else the match from its start
        const at = pickupMomentOf(location.search);
        setWatch({ kind: "pickup", m, round: at?.round ?? 0, t: at?.t ?? 0 });
        onMatch?.();
      },
      (e: unknown) => !gone && setLinkFail(isGone(e) ? "dead" : e instanceof PlatformError && e.status === 429 ? "limited" : "failed")
    );
    return () => {
      gone = true;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [open, match, linkTries, pickupSource]);
  const mineWaiting = list === null || (server.status === "loading" && !local.length);
  // the section: the one chosen in this session, else My games when the player has games
  const [chosen, setChosen] = useState<Section | null>(() => rememberedSection() as Section | null);
  const sectionsShown = pickupShown || clipsShown;
  const section: Section = sectionsShown ? shownSection(chosen ?? firstSection(null, mineWaiting || entries.length > 0, pickupShown), { pickup: pickupShown, clips: clipsShown }) : "mine";
  // decided once the player's games are known: deleting the last game does not change the section
  useEffect(() => {
    if (!chosen && sectionsShown && !mineWaiting) setChosen(firstSection(rememberedSection(), entries.length > 0, pickupShown));
  }, [chosen, sectionsShown, pickupShown, mineWaiting, entries.length]);
  // clips made in a game since Replays was last open: the page opens on them
  useEffect(() => {
    if (!open || shared || clip) return;
    const newest = drafts.reduce((a, d) => Math.max(a, d.at), 0);
    if (newest > seenDrafts()) {
      setChosen("clips");
      saveSeenDrafts(newest);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [open]);
  const pickSection = useCallback((x: Section) => {
    setChosen(x);
    rememberSection(x);
    setDetail(false);
    setSure(null);
  }, []);

  const linksTab = serverOn && tab === "links";
  const sessions = useMemo(() => recentRows(entries), [entries]);
  // a room's session: its rounds are read where the list cannot say how many matches it has (the newest ones), and for the
  // focused and the open ones
  const wanted = useMemo(
    () => entries.flatMap((e) => (e.kind === "server" ? [e.s] : [])).filter((s, i) => (i < 12 && s.rounds > 1 && serverModeOf(s.mode) !== "deathmatch") || (focus ?? "").split("#")[0] === "server-" + s.id || openRows.has("server-" + s.id) || (!focus && i === 0)),
    [entries, focus, openRows]
  );
  const details = useSessionDetails(server, wanted);
  // the rows as they show: each session, the matches under an open one
  const flat = useMemo(
    () => sessions.flatMap((row): { id: string; row: RecentRow; child: Child | null }[] => [{ id: row.key, row, child: null }, ...(openRows.has(row.key) && opens(row, details) ? childrenOf(row, details).map((child) => ({ id: child.id, row, child })) : [])]),
    [sessions, openRows, details]
  );
  // the focused row; a match whose session is closed: the session
  const at = flat.find((x) => x.id === focus) ?? (focus ? flat.find((x) => !x.child && (focus.startsWith(x.id + "#") || (x.row.kind === "visit" && x.row.items.some((e) => e.key === focus)))) : undefined) ?? flat[0] ?? null;
  const now: RecentRow | null = at ? (at.child?.kind === "pickup" ? at.child.e : at.row) : null;
  const nowMatch = at?.child?.kind === "match" ? at.child.m : null;
  const setOpen = useCallback((key: string, open: boolean) => setOpenRows((x) => {
    if (x.has(key) === open) return x;
    const next = new Set(x);
    if (open) next.add(key);
    else next.delete(key);
    return next;
  }), []);
  const link = shares.find((s) => s.token === linkFocus) ?? shares[0] ?? null;
  const used = local.reduce((a, s) => a + s.size, 0);
  const canWatch = !!engine;
  const rows = linksTab ? shares.map((s) => s.token) : flat.map((x) => x.id);
  const nowRow = linksTab ? link?.token ?? null : at?.id ?? null;

  // the links tab goes when the platform has no replays for this player
  useEffect(() => {
    if (!serverOn && tab === "links") setTab("games");
  }, [serverOn, tab]);
  // a deleted row's focus goes to the first
  useEffect(() => {
    const key = focus?.split("#")[0];
    if (key && !entries.some((e) => e.key === key) && !sessions.some((x) => x.key === key)) setFocus(sessions[0]?.key ?? null);
  }, [entries, sessions, focus]);
  useEffect(() => setSure(null), [nowRow, tab]);
  useEffect(() => {
    if (sharing && sharing.key !== nowRow) setSharing(null);
  }, [nowRow, sharing]);

  // the first focus once the page shows: the focused row, else the empty state's act
  useEffect(() => {
    if (!open || watch || shared || clip || match) return;
    const timer = window.setTimeout(() => {
      if (rootRef.current?.contains(document.activeElement)) return;
      const root = rootRef.current;
      const first = [".rg-row.is-on", ".rg-row", ".rg-none .sb-act", ".rg-save .st-switch"].map((q) => root?.querySelector<HTMLElement>(q)).find(Boolean);
      first?.focus({ preventScroll: true });
    }, 120);
    return () => window.clearTimeout(timer);
  }, [open, watch, list, server.status, tab, shared, match, section, pickup.list.status]);

  const focusRow = useCallback(
    (id: string) => {
      if (linksTab) setLinkFocus(id);
      else setFocus(id);
      requestAnimationFrame(() => listRef.current?.querySelector<HTMLElement>('[data-id="' + CSS.escape(id) + '"]')?.focus({ preventScroll: false }));
    },
    [linksTab]
  );

  const startWatch = useCallback(
    (e: RecentRow, round = 0) => {
      if (!canWatch) return;
      if (e.kind === "visit") {
        setWatch({ kind: "pickup", m: e.items[0].p.m, round });
        return;
      }
      if (e.kind === "local") {
        if (e.s.rounds.length) setWatch({ kind: "local", id: e.s.id, round });
      } else if (e.kind === "pickup") setWatch({ kind: "pickup", m: e.p.m, round });
      else setWatch({ kind: "server", id: e.s.id, round });
    },
    [canWatch]
  );

  // the address follows a pickup match in the viewer (/pickup/<id>, the match's link: it can be copied from the address
  // bar), and goes back to the page's own when the viewer closes. A moment the link had goes once it plays (the
  // share button copies the moment now). Not in an embed or the desktop client (its folder has no such path)
  const addressed = useRef(false);
  useEffect(() => {
    if (EMBED || isDesktop()) return;
    const id = open && watch?.kind === "pickup" ? watch.m.id : null;
    if (id) {
      addressed.current = true;
      const to = pageRoot() + "pickup/" + id + withoutMoment(location.search) + location.hash;
      if (to !== location.pathname + location.search + location.hash) history.replaceState(history.state, "", to);
    } else if (addressed.current) {
      addressed.current = false;
      if (pickupIdOf(location.pathname)) history.replaceState(history.state, "", pageRoot() + withoutMoment(location.search) + location.hash);
    }
  }, [open, watch]);
  // the address goes back with the page too (Esc, HOME)
  useEffect(
    () => () => {
      if (addressed.current && pickupIdOf(location.pathname)) history.replaceState(history.state, "", pageRoot() + withoutMoment(location.search) + location.hash);
    },
    []
  );

  const backFromWatch = useCallback(() => {
    const was = watch;
    setWatch(null);
    setDraftOpen(null);
    if (!was) return;
    if (linked.current) {
      linked.current = null;
      onMatchLeft?.();
    }
    if (was.kind === "pickup" && section === "mine") window.setTimeout(() => focusRow(pickupKey(was.m.id)), 60);
    else if (was.kind === "pickup") window.setTimeout(() => pickupRef.current?.focusList(), 60);
    else if (was.kind === "clip" || was.kind === "tronstats") window.setTimeout(() => clipsRef.current?.focusList(), 60);
    else if (was.kind === "link") window.setTimeout(() => focusRow(was.token), 60);
    else {
      // the row it was started from: the session's, or one of its matches'
      const key = was.kind === "local" ? "local-" + was.id : "server-" + was.id;
      window.setTimeout(() => focusRow(focus?.split("#")[0] === key ? focus : key), 60);
    }
  }, [watch, focusRow, section, focus, onMatchLeft]);

  // SHARE: the link made, then shown in the details
  const share = useCallback(
    (e: RecentEntry, what: Sharing["what"], round: number | null) => {
      setSharing({ key: e.key, what, round, state: "making", token: null, error: null });
      server.share(what).then(
        (token) => setSharing((x) => (x && x.key === e.key && x.what === what ? { ...x, state: "ready", token } : x)),
        (err: unknown) => {
          const code = err && typeof err === "object" && "code" in err ? (err as { code: string | null }).code : null;
          setSharing((x) => (x && x.key === e.key && x.what === what ? { ...x, state: "failed", error: code === "too_many_shares" ? t("recent.sh.tooMany") : t("recent.sh.failed") } : x));
        }
      );
    },
    [server]
  );


  // KEEP on a room's game: its rounds stay past 7 days; off again round by round. The mark shows at
  // once; the next list read has the platform's
  const [kept, setKept] = useState<Record<number, boolean>>({});
  // Off reads the game's rounds from the platform first: the details on screen can be from before a KEEP made in
  // this view (all "not kept"), or not read yet, and then nothing was sent while the mark said "not kept"
  const keepSession = useCallback(
    async (s: ServerSession, on: boolean, rounds: ServerRound[] | null) => {
      if (on) await clipsApi.keep({ sessionId: s.id });
      else {
        const now = await server.detail(s.id).then((d) => d.rounds, () => rounds);
        if (!now) throw new Error("rounds not read");
        for (const r of now) if (r.kept !== false) await clipsApi.unkeep(r.id);
      }
      setKept((x) => ({ ...x, [s.id]: on }));
    },
    [clipsApi, server]
  );

  useImperativeHandle(
    ref,
    () => ({
      key(e: KeyboardEvent) {
        if (watch || shared || clip || match) {
          if (replayRef.current) return replayRef.current.key(e);
          // a share link's message: Esc goes into the game, as BACK does
          if ((shared || clip || match) && e.key === "Escape") {
            e.preventDefault();
            onBack();
            return true;
          }
          return false;
        }
        if (section === "pickup") {
          // / finds a player, as in the Server Browser
          if (e.key === "/" && document.activeElement !== findRef.current && !(document.activeElement instanceof HTMLInputElement)) {
            e.preventDefault();
            findRef.current?.focus();
            return true;
          }
          return pickupRef.current?.key(e) ?? false;
        }
        if (section === "clips") return clipsRef.current?.key(e) ?? false;
        if (e.key === "Escape" && detail) {
          e.preventDefault();
          setDetail(false);
          if (nowRow) focusRow(nowRow);
          return true;
        }
        const inList = !!listRef.current?.contains(document.activeElement);
        if (!inList || !rows.length) return false;
        const here = Math.max(0, rows.indexOf(nowRow ?? ""));
        let to = -1;
        // a session's matches, as in a tree: Right opens it, then goes in; Left goes out, then closes it
        if (!linksTab && at && (e.key === "ArrowRight" || e.key === "ArrowLeft") && !e.ctrlKey && !e.altKey && !e.metaKey) {
          const isOpen = openRows.has(at.row.key) && opens(at.row, details);
          if (e.key === "ArrowRight" && !at.child && opens(at.row, details)) {
            e.preventDefault();
            if (!isOpen) setOpen(at.row.key, true);
            else if (here + 1 < rows.length && flat[here + 1].child) focusRow(rows[here + 1]);
            return true;
          }
          if (e.key === "ArrowLeft" && (at.child || isOpen)) {
            e.preventDefault();
            if (at.child) focusRow(at.row.key);
            else setOpen(at.row.key, false);
            return true;
          }
          return false;
        }
        if (e.key === "ArrowDown") to = Math.min(rows.length - 1, here + 1);
        else if (e.key === "ArrowUp") to = Math.max(0, here - 1);
        else if (e.key === "Home") to = 0;
        else if (e.key === "End") to = rows.length - 1;
        else if (e.key === "Enter") {
          e.preventDefault();
          if (linksTab && link && canWatch) setWatch({ kind: "link", token: link.token });
          else if (!linksTab && now) startWatch(now, nowMatch ? nowMatch.first : 0);
          return true;
        }
        if (to < 0) return false;
        e.preventDefault();
        focusRow(rows[to]);
        return true;
      }
    }),
    [watch, shared, clip, match, section, detail, nowRow, rows, focusRow, linksTab, link, now, nowMatch, at, flat, openRows, details, setOpen, canWatch, startWatch, onBack]
  );

  // a draft opens on the round that ran at its press: the room's copy (the session of that room then, its round then),
  // else this device's; neither yet (the room uploads a round when it ends): one line says so
  const openDraft = async (d: ClipDraft) => {
    if (!canWatch) return;
    setDraftNote(null);
    if (d.kind === "room" && server.status === "ready") {
      const s = server.sessions.find((x) => (!d.serverId || x.serverId === d.serverId) && x.startedAt * 1000 - 60_000 <= d.at && d.at <= x.endedAt * 1000 + 60_000);
      if (s) {
        try {
          const det = await server.detail(s.id);
          const i = roundAtPress(det.rounds.map((r) => ({ startedAt: r.startedAt * 1000, endedAt: r.endedAt * 1000 })), d.at);
          if (i >= 0) {
            setDraftOpen(d);
            setWatch({ kind: "server", id: s.id, round: i });
            return;
          }
        } catch {
          // the device's copy, else the line
        }
      }
    }
    // a pickup server's: its match in the platform's pickup matches (the player's, of that mode, at the press), its round
    if (d.kind === "pickup") {
      try {
        const page = await pickupSource.list({ mode: d.mode ?? null, player: d.self ?? "" }, null);
        const k = pickupAtPress(page.matches, d.at, d.mode, d.self);
        if (k >= 0) {
          const det = await pickupSource.detail(page.matches[k]);
          const i = roundAtPress(det.rounds.map((r) => ({ startedAt: r.startedAt * 1000, endedAt: r.endedAt * 1000 })), d.at);
          if (i >= 0) {
            setDraftOpen(d);
            setWatch({ kind: "pickup", m: det.match, round: i });
            return;
          }
        }
      } catch {
        // the device's copy, else the line
      }
    }
    for (const s of local) {
      if (d.address && s.address && s.address !== d.address) continue;
      const i = d.round ? s.rounds.findIndex((r) => r.unixTime === d.round) : roundAtPress(s.rounds.map((r) => ({ startedAt: r.unixTime * 1000, endedAt: r.unixTime * 1000 + r.length * 1000 })), d.at);
      if (i >= 0) {
        setDraftOpen(d);
        setWatch({ kind: "local", id: s.id, round: i });
        return;
      }
    }
    setDraftNote({ id: d.id, text: t(d.kind === "room" ? "clips.draft.notYet" : d.kind === "pickup" ? "clips.draft.pickupNotYet" : "clips.draft.gone") });
  };

  // CLIP in the viewer: the host saves through the platform and puts the new clip in the list
  const hostOf = (origin: ClipHost["origin"], place: string, mode: string | null, startedAt: number | null, players: string[]): ClipHost | null =>
    clipsShown
      ? {
          signedIn: clipSignedIn,
          signIn: onSignIn ?? (() => {}),
          origin,
          save: !clipsOn ? null : async (o, w, camera, title) => {
            const made = await clipsApi.save(o, w, camera, title);
            clips.changed({ saved: clipOfSave(made, { kind: o.kind, title, from: w.from, to: w.to, camera, mode, startedAt, place, players, pickupMatchId: o.kind === "pickup" ? o.matchId : null }) });
            return { link: clipLink(made.token, made.id) };
          }
        }
      : null;

  // the viewer's match and source for what plays
  const viewer = useMemo(() => {
    if (!watch) return null;
    if (watch.kind === "local") {
      const s = local.find((x) => x.id === watch.id);
      if (!s) return null;
      // a device round: that one round is uploaded with the clip
      const origin = async (fileUrl: string): Promise<ClipOrigin | null> => {
        const serial = Number(fileUrl.split("/").pop()?.replace(/\.rcgr$/, ""));
        const r = s.rounds.find((x) => x.serial === serial);
        return r
          ? { kind: "device", mode: s.mode, server: stripColors(serverName(s)), startedAt: r.unixTime, bytes: () => bytes(s.id, serial), recordId: r.selfId ?? null, view: r.hasView ? () => roundView(s.id, serial) : undefined }
          : null;
      };
      // the player's own view of a round this device recorded with RECORD_LOCAL_VIEW
      const views = (fileUrl: string) => {
        const serial = Number(fileUrl.split("/").pop()?.replace(/\.rcgr$/, ""));
        return s.rounds.some((x) => x.serial === serial && x.hasView) ? roundView(s.id, serial).catch(() => null) : Promise.resolve(null);
      };
      return { key: "local-" + s.id, views, ...viewerEvent("local-" + s.id, stripColors(serverName(s)), s.mode, s.startedAt), source: localSource(s, bytes), title: [stripColors(serverName(s)), modeWord(s.mode)], round: watch.round, self: s.self || null, clip: hostOf(origin, stripColors(serverName(s)), s.mode, Math.floor(s.startedAt / 1000), []) };
    }
    if (watch.kind === "pickup" || watch.kind === "tronstats") {
      const m: Pick<PickupMatch, "id" | "pack"> & Partial<PickupMatch> = watch.kind === "pickup" ? watch.m : { id: watch.c.pickup!.matchId, pack: null };
      const id = "pickup-" + m.id;
      const pack = pickupSource.pack(m);
      // a pickup round: the match and the round's number (its file's, else its place in the pack)
      const origin = async (fileUrl: string): Promise<ClipOrigin | null> => {
        const p = await pack.catch(() => null);
        const file = fileUrl.slice(fileUrl.lastIndexOf("/") + 1);
        const n = /-r?(\d+)\.rcgr$/.exec(file);
        const at = p ? [...p.rounds.keys()].indexOf(file) : -1;
        const round = n ? Number(n[1]) : at >= 0 ? at + 1 : null;
        return round ? { kind: "pickup", matchId: String(m.id), round } : null;
      };
      const room = m.room ? stripColors(m.room) : watch.kind === "tronstats" ? watch.c.title || t("clip.untitled") : "";
      const host = hostOf(origin, room, m.mode ?? null, m.startedAt ?? null, []);
      if (watch.kind === "pickup")
        // the pickup pack: its public chat, and the names it links
        return { key: id, ...viewerEvent(id, room, m.mode ?? null, (m.startedAt ?? 0) * 1000), source: laterViewer(pack, id, true, true), title: [room, pickupModeWord(m.mode ?? null)], round: watch.round, t: watch.t ?? 0, shades: true, clip: host, link: (round: number, t: number) => pickupLink(String(m.id), { round, t }) };
      const c = watch.c;
      const pk = c.pickup!;
      // the camera on the clip's player, as tronstats shows it (else the auto camera)
      const play: ClipPlay = { win: { from: pk.from, to: pk.to }, camera: c.focus ? { cam: "follow", name: c.focus } : { cam: "auto" }, title: c.title, by: null };
      // the viewer finds its match by the key: the event is made under it (under the pack's id it found none, and drew nothing)
      const key = id + "-ts-" + c.id;
      return { key, ...viewerEvent(key, room, c.mode, (c.createdAt ?? 0) * 1000), source: laterViewer(pack, id, true, true), title: [pickupModeWord(c.mode)], round: Math.max(0, pk.round - 1), shades: true, clip: host, play };
    }
    if (watch.kind === "clip") return null;
    if (watch.kind === "server") {
      const s = server.sessions.find((x) => x.id === watch.id);
      if (!s) return null;
      const id = "server-" + s.id;
      const pack = server.load({ session: s.id });
      // the player's own view of a round this device recorded, when the platform gives none
      const device =
        !engine
          ? undefined
          : async (bytes: ArrayBuffer) => {
              const info = await engine.info(bytes);
              const d = info && typeof info.unixTime === "number" ? deviceRoundOf(s, local, { serial: info.serial, unixTime: info.unixTime }) : null;
              return d ? roundView(d.session, d.serial) : null;
            };
      return { key: id, views: roundViews(pack, undefined, device), ...viewerEvent(id, stripColors(s.server), s.mode, s.startedAt * 1000), source: laterViewer(pack, id, true), title: [stripColors(s.server), modeWord(serverModeOf(s.mode))], round: watch.round, clip: hostOf(roomOrigin(pack), stripColors(s.server), s.mode, s.startedAt, []) };
    }
    const l = shares.find((x) => x.token === watch.token);
    if (!l) return null;
    const id = "link-" + l.token;
    const pack = server.load({ token: l.token });
    return { key: id, views: roundViews(pack, l.token), ...viewerEvent(id, stripColors(l.server), l.mode, l.startedAt * 1000), source: laterViewer(pack, id, false), title: [stripColors(l.server), modeWord(serverModeOf(l.mode))], round: 0, clip: hostOf(roomOrigin(pack), stripColors(l.server), l.mode, l.startedAt, []) };
    // the sources stay for one watch: a new list read does not start the viewer again
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [watch, clipsOn, clipsShown, clipSignedIn]);

  if (shared) return <SharedView token={shared} engine={engine} graphics={graphics} onLeave={onBack} handle={replayRef} />;
  if (clip) return <ClipView token={clip} api={clipsApi} engine={engine} graphics={graphics} onLeave={onBack} handle={replayRef} />;
  if (match && !watch) return <MatchLink state={linkFail} onRetry={() => setLinkTries((n) => n + 1)} onLeave={onBack} />;
  if (watch?.kind === "clip") return <ClipView token={watch.c.token} clipId={watch.c.id} api={clipsApi} engine={engine} graphics={graphics} onLeave={backFromWatch} handle={replayRef} own />;

  if (watch && viewer)
    return (
      <div className="rg-watch" id="recent-games">
        <Replay
          key={viewer.key}
          e={viewer.e}
          matchId={viewer.key}
          rec={0}
          at={viewer.round > 0 || ("t" in viewer && (viewer.t ?? 0) > 0) ? { round: viewer.round, t: "t" in viewer ? viewer.t ?? 0 : 0 } : undefined}
          source={viewer.source}
          engine={engine}
          graphics={graphics}
          go={backFromWatch}
          handle={replayRef}
          local={{
            title: viewer.title.filter(Boolean).join("   "),
            back: backFromWatch,
            shades: "shades" in viewer && !!viewer.shades,
            clip: viewer.clip,
            play: "play" in viewer ? viewer.play : null,
            link: "link" in viewer ? viewer.link : null,
            self: "self" in viewer ? viewer.self : null,
            views: "views" in viewer ? viewer.views : null,
            draft: draftOpen && (watch.kind === "server" || watch.kind === "local" || watch.kind === "pickup") ? { gameTime: draftOpen.gameTime, seconds: draftOpen.seconds, self: draftOpen.follow ?? draftOpen.self, onSaved: () => removeDraft(draftOpen.id) } : null
          }}
        />
      </div>
    );

  const failed = list === "failed";
  const waiting = mineWaiting;
  const empty = !waiting && !entries.length;

  return (
    <div className={"sb rg" + (detail ? " is-detail" : "")} id="recent-games" ref={rootRef}>
      <button className="sb-home" type="button" aria-label={t("connect.browser.home")} tabIndex={-1} onClick={onBack} />
      <button className="sb-back" type="button" aria-keyshortcuts="Escape" onClick={() => (detail ? setDetail(false) : onBack())}>
        <Icon name="arrow-left" className="sb-back-icon" />
        {t("connect.browser.back")}
      </button>

      <header className="sb-plate ry-plate">
        <div className="ry-title">
          <h2 className="sb-h">{t("recent.title")}</h2>
          {sectionsShown && (
            <div className="ry-sections" role="group" aria-label={t("replays.sections")}>
              {(["mine", "pickup", "clips"] as Section[])
                .filter((x) => x === "mine" || (x === "pickup" ? pickupShown : clipsShown))
                .map((x) => (
                  <button key={x} type="button" aria-pressed={section === x} className={"ry-section" + (section === x ? " is-on" : "")} onClick={() => pickSection(x)}>
                    {x === "mine" ? t("replays.mine") : x === "pickup" ? t("replays.pickup") : t("replays.clips")}
                  </button>
                ))}
            </div>
          )}
        </div>
        {section === "pickup" ? (
          <div className="sb-tools">
            <label className="sb-find pk-find">
              <span className="sb-find-key">{t("pickup.find")}</span>
              <input
                ref={findRef}
                type="search"
                value={player}
                spellCheck={false}
                autoComplete="off"
                maxLength={32}
                aria-label={t("pickup.findLabel")}
                aria-keyshortcuts="/"
                onChange={(e) => setPlayer(e.target.value)}
                onKeyDown={(e) => {
                  if (e.key === "Escape") {
                    e.preventDefault();
                    e.stopPropagation();
                    if (player) {
                      setPlayer("");
                      setAskPlayer("");
                    } else pickupRef.current?.focusList();
                  } else if (e.key === "ArrowDown" || e.key === "Enter") {
                    e.preventDefault();
                    setAskPlayer(player);
                    pickupRef.current?.focusList();
                  }
                }}
              />
              {!player && <kbd className="sb-find-kbd">/</kbd>}
            </label>
          </div>
        ) : section === "clips" ? null : local.length > 0 && (
          // kept (unseen) under SHARE LINKS, so the plate keeps its height from tab to tab
          <div className={"sb-tools" + (linksTab ? " rg-unseen" : "")} aria-hidden={linksTab || undefined}>
            <button className={"sb-cell" + (sure === "all" ? " is-sure" : "")} type="button" tabIndex={linksTab ? -1 : undefined} onClick={() => (sure === "all" ? (setSure(null), void deleteAll()) : setSure("all"))} onBlur={() => sure === "all" && setSure(null)}>
              {sure === "all" ? (mixed ? t("recent.deleteAllHereSure") : t("recent.deleteAllSure")) : mixed ? t("recent.deleteAllHere") : t("recent.deleteAll")}
            </button>
          </div>
        )}
      </header>

      {section === "clips" ? (
        <ClipsSection
          ref={clipsRef}
          clips={clips}
          api={clipsApi}
          canWatch={canWatch}
          onSignIn={onSignIn ?? (() => {})}
          onPlay={(c) => canWatch && setWatch({ kind: "clip", c })}
          onPlayTronstats={(c) => canWatch && c.pickup && setWatch({ kind: "tronstats", c })}
          detail={detail}
          onDetail={setDetail}

          drafts={drafts}
          onOpenDraft={(d) => void openDraft(d)}
          draftNote={draftNote}
        />
      ) : section === "pickup" ? (
        <PickupMatches
          ref={pickupRef}
          open={open}
          source={pickupSource}
          handle={pickup}
          filter={{ mode: pickupMode, player: askPlayer }}
          onMode={(m) => {
            setPickupMode(m);
            setDetail(false);
          }}
          onClearSearch={() => {
            setPlayer("");
            setAskPlayer("");
            findRef.current?.focus();
          }}
          canWatch={canWatch}
          focus={pickFocus}
          onFocus={setPickFocus}
          detail={detail}
          onDetail={setDetail}
          onWatch={(m, round) => canWatch && setWatch({ kind: "pickup", m, round })}
        />
      ) : (
      <>
      <div className={"rg-context" + (serverOn ? " has-tabs" : "")}>
        {serverOn && (
          <>
            <div className="sb-scopes rg-tabs" role="group" aria-label={t("recent.tabs")}>
              {(["games", "links"] as Tab[]).map((x) => (
                <button
                  key={x}
                  type="button"
                  aria-pressed={tab === x}
                  className={"sb-tab" + (tab === x ? " is-on" : "")}
                  onClick={() => {
                    setTab(x);
                    setDetail(false);
                  }}
                >
                  {x === "games" ? t("recent.tab.games") : t("recent.tab.links")}
                  <span className="sb-tab-n">{num(x === "games" ? sessions.length : shares.length)}</span>
                </button>
              ))}
            </div>
            {!linksTab && <span className="sb-sep" aria-hidden="true" />}
          </>
        )}
        {!linksTab && (
          <>
            {onSettings && (
              <>
                <span className={"rg-save" + (on ? " is-on" : "")} data-tip={t("recent.sendsSay")}>
                  <span className="rg-state" id="st-rg-save-key">
                    {t("recent.save")}
                  </span>
                  <Switch id="rg-save" on={on} onChange={setOn} />
                </span>
                <button type="button" className="rg-line-act" onClick={onSettings}>
                  {t("recent.settings")}
                  <Icon name="arrow-right" className="rg-line-icon" />
                </button>
              </>
            )}
            {!failed && (local.length > 0 || on) && (
              <span className="rg-used">
                <span className="rg-meter" aria-hidden="true">
                  <i style={{ width: Math.min(100, (used / cap) * 100) + "%" }} />
                </span>
                {t("recent.used", { used: sizeWords(used), cap: sizeWords(cap) })}
              </span>
            )}
          </>
        )}
      </div>

      <div className="sb-main rg-main">
        {linksTab ? (
          <section className="sb-board rg-board" aria-label={t("recent.links")}>
            {!shares.length ? (
              <div className="sb-none rg-none">
                <h3 className="sb-none-h">{t("recent.l.noneH")}</h3>
                <p className="sb-none-say">{t("recent.l.noneSay")}</p>
              </div>
            ) : (
              <>
                <div className="rg-head rg-links" aria-hidden="true">
                  <span>{t("recent.col.link")}</span>
                  <span className="rg-c-when">{t("recent.col.made")}</span>
                  <span className="rg-c-when">{t("recent.col.stops")}</span>
                </div>
                <ul className="rg-list" ref={setList} role="listbox" aria-label={t("recent.links")}>
                  {shares.map((s) => {
                    const isOn = s.token === link?.token;
                    const mode = modeWord(serverModeOf(s.mode));
                    return (
                      <li
                        key={s.token}
                        data-id={s.token}
                        className={"rg-row rg-links" + (isOn ? " is-on" : "")}
                        role="option"
                        aria-selected={isOn}
                        tabIndex={isOn ? 0 : -1}
                        onFocus={() => setLinkFocus(s.token)}
                        onClick={() => {
                          setLinkFocus(s.token);
                          setDetail(true);
                        }}
                        onDoubleClick={() => canWatch && setWatch({ kind: "link", token: s.token })}
                      >
                        <span className="rg-name">
                          <span className="rg-name-line">
                            <span className="rg-name-text">
                              <Colored text={s.server} />
                            </span>
                          </span>
                          <span className="sb-sub rg-sub is-always">
                            {mode && <span>{mode}</span>}
                            <span>{s.kind === "round" ? t("recent.l.round") : t("recent.l.rounds", { n: s.rounds })}</span>
                            <span className="rg-sub-plain">{whenWords(s.startedAt * 1000)}</span>
                          </span>
                        </span>
                        <span className="rg-when">{whenWords(s.createdAt * 1000)}</span>
                        <span className="rg-when">{dayWords(s.expiresAt * 1000)}</span>
                      </li>
                    );
                  })}
                </ul>
              </>
            )}
          </section>
        ) : (
          <section className="sb-board rg-board" aria-label={t("recent.list")}>
            {failed && !entries.length && !waiting ? (
              <div className="sb-none rg-none">
                <p className="sb-none-say">{t("recent.failed")}</p>
              </div>
            ) : waiting ? null : empty ? (
              <div className="sb-none rg-none">
                <h3 className="sb-none-h">{t("recent.noneH")}</h3>
                {/* the rooms: for signed-in players (replays off on the platform: no word about them) */}
                {serverOn ? (
                  <p className="sb-none-say">{t("recent.roomsSay")}</p>
                ) : signedIn === false ? (
                  <p className="sb-none-say">{t("recent.roomsSignInSay")}</p>
                ) : null}
                {/* this device: on any server, with no sign-in */}
                <p className={"sb-none-say" + (serverOn || signedIn === false ? " rg-none-more" : "")}>
                  {(on ? t("recent.deviceOnSay") : signedIn === false ? t("recent.deviceOffSignedOutSay") : t("recent.deviceOffSay")) + " " + t("recent.sendsSay")}
                </p>
                {((!on && onSettings) || (signedIn === false && onSignIn)) && (
                  <div className="rg-none-acts">
                    {!on && onSettings && (
                      <button type="button" className="sb-act" onClick={() => setOn(true)}>
                        {t("recent.saveAct")}
                      </button>
                    )}
                    {signedIn === false && onSignIn && (
                      <button type="button" className="sb-act" onClick={onSignIn}>
                        {t("recent.signInAct")}
                      </button>
                    )}
                  </div>
                )}
              </div>
            ) : (
              <>
                {server.status === "failed" && <p className="rg-off-say">{t("recent.serverFailed")}</p>}
                {!on && entries.some((e) => e.kind === "local") && <p className="rg-off-say">{t("recent.offSome")}</p>}
                <div className="rg-list" ref={setList} role="tree" aria-label={t("recent.list")}>
                  {dayGroups(sessions, (e) => factsOf(e, mixed, details).at).map((g) => {
                    const head = dayHead(g);
                    return (
                      <div key={g.day} className="rg-day" role="group" aria-label={head}>
                        <div className="rg-day-h" aria-hidden="true">
                          {head}
                        </div>
                        {g.items.map((e) => {
                          const f = factsOf(e, mixed, details);
                          const isOn = e.key === nowRow;
                          const can = opens(e, details);
                          const isOpen = can && openRows.has(e.key);
                          const kids = isOpen ? childrenOf(e, details) : [];
                          const lines = kids.length && e.kind === "local" ? localLines(e.s) : kids.length && e.kind === "server" ? serverLines(roundsOf(details, e.s.id) ?? []) : [];
                          return (
                            <Fragment key={e.key}>
                            <div
                              data-id={e.key}
                              className={"rg-row rg-game" + (isOn ? " is-on" : "") + (isOpen ? " is-open" : "")}
                              role="treeitem"
                              aria-level={1}
                              aria-selected={isOn}
                              aria-expanded={can ? isOpen : undefined}
                              tabIndex={isOn ? 0 : -1}
                              onFocus={() => setFocus(e.key)}
                              onClick={(ev) => {
                                // a press opens the session, a press on the open focused one closes it; on a phone the row
                                // goes to the details, its arrow opens it
                                if (can && ev.detail < 2 && !PHONE.matches) setOpen(e.key, !(isOpen && wasOn.current === e.key));
                                wasOn.current = e.key;
                                setFocus(e.key);
                                setDetail(true);
                              }}
                              onDoubleClick={() => startWatch(e)}
                            >
                              <span className="pk-at">
                                <span className="pk-time">{timeWords(f.at)}</span>
                                {f.mode && <span className="pk-mode">{f.mode}</span>}
                              </span>
                              <span className="rg-name">
                                <span className="rg-name-line">
                                  <span className="rg-name-text">
                                    <Colored text={f.name} />
                                  </span>
                                  {f.kept && <span className="sb-badge rg-kept">{t("recent.kept")}</span>}
                                </span>
                                {f.where && (
                                  <span className="sb-sub rg-sub is-always">
                                    <span className="rg-where">{f.where}</span>
                                  </span>
                                )}
                              </span>
                              {e.kind === "pickup" ? <Scoreline teams={e.p.m.teams} /> : <Result f={f} />}
                              <span className="pk-len">
                                <span className="pk-clock">{clockText(f.seconds)}</span>
                                <span className="pk-rounds">{countWords(f)}</span>
                              </span>
                              {can ? (
                                <span
                                  className="rg-fold"
                                  aria-hidden="true"
                                  data-tip={isOpen ? t("recent.fold.close") : t("recent.fold.open")}
                                  onClick={(ev) => {
                                    ev.stopPropagation();
                                    setOpen(e.key, !isOpen);
                                    wasOn.current = e.key;
                                    setFocus(e.key);
                                  }}
                                  onDoubleClick={(ev) => ev.stopPropagation()}
                                >
                                  <Icon name="chevron" />
                                </span>
                              ) : null}
                            </div>
                            {kids.length > 0 && (
                              <div className="rg-matches" role="group">
                                {kids.map((c, k) => {
                                  const on = c.id === nowRow;
                                  const start = () => (c.kind === "pickup" ? startWatch(c.e) : startWatch(e, c.m.first));
                                  return (
                                    <div
                                      key={c.id}
                                      data-id={c.id}
                                      className={"rg-row rg-game rg-match" + (on ? " is-on" : "")}
                                      role="treeitem"
                                      aria-level={2}
                                      aria-posinset={k + 1}
                                      aria-setsize={kids.length}
                                      aria-selected={on}
                                      tabIndex={on ? 0 : -1}
                                      onFocus={() => setFocus(c.id)}
                                      onClick={() => {
                                        wasOn.current = c.id;
                                        setFocus(c.id);
                                        setDetail(true);
                                      }}
                                      onDoubleClick={start}
                                    >
                                      <span className="pk-at">
                                        <span className="pk-time">{timeWords(c.kind === "pickup" ? c.e.p.m.startedAt * 1000 : c.m.at)}</span>
                                      </span>
                                      <span className="rg-name rg-match-n">{t("recent.d.match", { n: k + 1 })}</span>
                                      {c.kind === "pickup" ? <Scoreline teams={c.e.p.m.teams} /> : <MatchResult m={c.m} line={lines[c.m.first] ?? null} />}
                                      <span className="pk-len">
                                        <span className="pk-clock">{clockText(c.kind === "pickup" ? c.e.p.m.endedAt - c.e.p.m.startedAt : c.m.seconds)}</span>
                                        {(c.kind === "pickup" || c.m.rounds > 1) && <span className="pk-rounds">{t("pickup.rounds", { n: c.kind === "pickup" ? c.e.p.m.rounds : c.m.rounds })}</span>}
                                      </span>
                                    </div>
                                  );
                                })}
                              </div>
                            )}
                            </Fragment>
                          );
                        })}
                      </div>
                    );
                  })}
                </div>
              </>
            )}
          </section>
        )}

        <aside className="sb-detail rg-detail" aria-label={t("recent.detail")}>
          {linksTab ? (
            link && (
              <LinkDetails
                key={link.token}
                l={link}
                canWatch={canWatch}
                sure={sure === "link"}
                onWatch={() => setWatch({ kind: "link", token: link.token })}
                onDelete={() => (sure === "link" ? (setSure(null), server.unshare(link.token)) : (setSure("link"), Promise.resolve()))}
                onUnsure={() => setSure(null)}
              />
            )
          ) : nowMatch && at && (at.row.kind === "local" || at.row.kind === "server") ? (
            <SessionMatchDetails
              key={at.id}
              name={at.row.kind === "local" ? serverName(at.row.s) : at.row.s.server}
              mode={at.row.kind === "local" ? modeWord(at.row.s.mode) : modeWord(serverModeOf(at.row.s.mode))}
              m={nowMatch}
              lines={(at.row.kind === "local" ? localLines(at.row.s) : serverLines(roundsOf(details, at.row.s.id) ?? [])).slice(nowMatch.first, nowMatch.first + nowMatch.rounds)}
              canWatch={canWatch}
              onWatch={(round) => startWatch(at.row, round)}
            />
          ) : now?.kind === "visit" ? (
            <VisitDetails
              key={now.key}
              v={now}
              canWatch={canWatch}
              onWatch={(m) => canWatch && setWatch({ kind: "pickup", m, round: 0 })}
            />
          ) : now?.kind === "server" ? (
            <ServerDetails
              key={now.key}
              detail={details.get(now.s.id) ?? null}
              s={now.s}
              alsoHere={!!now.local}
              canWatch={canWatch}
              sharing={sharing && sharing.key === now.key ? sharing : null}
              onWatch={(round) => startWatch(now, round)}
              onShare={(what, round) => share(now, what, round)}
              onShareDone={() => setSharing(null)}
              onUnshare={(token) => server.unshare(token).then(() => setSharing(null))}
              keep={clipsOn && clipSignedIn ? (kept[now.s.id] ?? !!now.s.kept) : null}
              onKeep={(on, rounds) => keepSession(now.s, on, rounds)}
              onDownload={() => clipsApi.record({ session: now.s.id }).then((b) => saveFile(new Blob([b], { type: "application/octet-stream" }), fileStem(stripColors(now.s.server), "game") + "-" + new Date(now.s.startedAt * 1000).toISOString().slice(0, 10) + ".rcgp"))}
            />
          ) : now?.kind === "pickup" ? (
            <MatchDetails key={now.key} m={now.p.m} source={pickupSource} query="" canWatch={canWatch} onWatch={(round) => startWatch(now, round)} />
          ) : now?.kind === "local" ? (
            <LocalDetails
              s={now.s}
              canWatch={canWatch}
              sure={sure === "one"}
              onWatch={(round) => startWatch(now, round)}
              onKeep={() => void setKeep(now.s.id, !now.s.keep)}
              onDelete={() => (sure === "one" ? (setSure(null), void deleteSession(now.s.id)) : setSure("one"))}
              onUnsure={() => setSure(null)}
            />
          ) : null}
        </aside>
      </div>
      </>
      )}
    </div>
  );
});

// a room's round in a loaded pack: its round id and the player's own record id in it (the pack's rounds info)
function roomOrigin(pack: Promise<ReplayPack>) {
  return async (fileUrl: string): Promise<ClipOrigin | null> => {
    const p = await pack.catch(() => null);
    const file = fileUrl.slice(fileUrl.lastIndexOf("/") + 1);
    const r = p?.played?.find((x) => x.file === file);
    return r && r.id ? { kind: "room", roundId: r.id, recordId: r.you ?? null } : null;
  };
}

// ---- the details ------------------------------------------------------------------------------

function Facts({ items }: { items: [string, ReactNode][] }) {
  return (
    <dl className="rg-facts">
      {items.map(([k, v]) => (
        <div key={k}>
          <dt>{k}</dt>
          <dd>{v}</dd>
        </div>
      ))}
    </dl>
  );
}

const NO_DETAILS: SessionDetails = new Map();

function RoundsHead({ matches, rounds }: { matches: number; rounds: number }) {
  return (
    <h4 className="sb-roster-h">
      {matches > 1 ? t("recent.d.matchesHead") : t("recent.d.roundsHead")} <span className="sb-roster-n">{num(matches > 1 ? matches : rounds)}</span>
    </h4>
  );
}

interface SessionMatchDetailsProps {
  name: string;
  mode: string | null;
  m: SessionMatch;
  lines: RoundLine[]; // its rounds
  canWatch: boolean;
  onWatch(round: number): void; // the round's place in the session
}

// one match of a session: its result, its rounds, WATCH from its first one. KEEP, DELETE and SHARE are the session's
function SessionMatchDetails({ name, mode, m, lines, canWatch, onWatch }: SessionMatchDetailsProps) {
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">
        <Colored text={name} />
      </h3>
      <p className="rg-d-sub">{[t("recent.d.match", { n: m.n }), mode, whenWords(m.at)].filter(Boolean).map((x, i) => <span key={i}>{x}</span>)}</p>
      <div className="rg-d-result">
        <MatchResult m={m} line={lines[0] ?? null} big />
        <p className="rg-d-facts">
          <span>{clockText(m.seconds)}</span>
          {m.rounds > 1 && <span>{t("pickup.rounds", { n: m.rounds })}</span>}
          {m.players > 0 && <span>{t("recent.d.players", { n: m.players })}</span>}
        </p>
      </div>
      <div className="sb-d-body rg-d-body">
        {m.rounds > 1 && (
          <>
            <RoundsHead matches={1} rounds={m.rounds} />
            <RoundList lines={lines} matches={[m]} canWatch={canWatch} onWatch={onWatch} />
          </>
        )}
      </div>
      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        <button type="button" className="sb-join rg-watch-act pk-watch" disabled={!canWatch} onClick={() => onWatch(m.first)}>
          {t("recent.watchMatch", { n: m.n })}
        </button>
      </div>
    </div>
  );
}

// a pickup session: what the player's teams won, and its matches, pressed to watch
function VisitDetails({ v, canWatch, onWatch }: { v: PickupVisit; canWatch: boolean; onWatch(m: PickupMatch): void }) {
  const f = factsOf(v, false, NO_DETAILS);
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">
        <Colored text={f.name} />
      </h3>
      <p className="rg-d-sub">{[f.mode, whenWords(f.at), f.where].filter(Boolean).map((x, i) => <span key={i}>{x}</span>)}</p>
      <div className="rg-d-result">
        <Result f={f} big />
        <p className="rg-d-facts">
          <span>{clockText(f.seconds)}</span>
          <span>{countWords(f)}</span>
        </p>
      </div>
      <div className="sb-d-body rg-d-body">
        <RoundsHead matches={v.items.length} rounds={f.rounds} />
        <ol className="sb-roster rg-rounds">
          {v.items.map((e, i) => (
            <li key={e.key}>
              <button type="button" className="rg-round rg-visit-match" disabled={!canWatch} onClick={() => onWatch(e.p.m)}>
                <span className="rg-round-n">{t("recent.d.match", { n: i + 1 })}</span>
                <Scoreline teams={e.p.m.teams} />
                <span className="rg-round-len">{clockText(e.p.m.endedAt - e.p.m.startedAt)}</span>
              </button>
            </li>
          ))}
        </ol>
      </div>
      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        <button type="button" className="sb-join rg-watch-act pk-watch" disabled={!canWatch} onClick={() => onWatch(v.items[0].p.m)}>
          {t("recent.watchMatch", { n: 1 })}
        </button>
      </div>
    </div>
  );
}

interface LocalDetailsProps {
  s: LocalSession;
  canWatch: boolean;
  sure: boolean;
  onWatch(round: number): void;
  onKeep(): void;
  onDelete(): void;
  onUnsure(): void;
}

function LocalDetails({ s, canWatch, sure, onWatch, onKeep, onDelete, onUnsure }: LocalDetailsProps) {
  const sum = summaryOf(s);
  const mode = modeWord(s.mode);
  const watched = s.rounds.every((r) => r.spectating);
  const matches = localMatches(s);
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">
        <Colored text={serverName(s)} />
      </h3>
      <p className="rg-d-sub">{[mode, whenWords(s.startedAt)].filter(Boolean).map((x, i) => <span key={i}>{x}</span>)}</p>
      <div className="rg-d-result">
        <Result f={factsOf({ kind: "local", key: "", s }, false, NO_DETAILS)} big />
        <p className="rg-d-facts">
          <span>{clockText(sum.seconds)}</span>
          <span>{countWords({ matches: matches.length, rounds: sum.rounds })}</span>
          <span>{sizeWords(s.size)}</span>
        </p>
      </div>
      <p className="sb-d-quiet">{watched ? t("recent.d.watched") : s.self ? t("recent.d.as", { name: stripColors(s.self) }) : null}</p>

      <div className="sb-d-body rg-d-body">
        <RoundsHead matches={matches.length} rounds={s.rounds.length} />
        <RoundList lines={localLines(s)} matches={matches} canWatch={canWatch} onWatch={onWatch} />
      </div>

      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        <div className="rg-d-row">
          <button type="button" className="sb-join rg-watch-act" disabled={!canWatch || !s.rounds.length} onClick={() => onWatch(0)}>
            {t("recent.watch")}
          </button>
          <button type="button" className={"sb-spectate rg-keep" + (s.keep ? " is-on" : "")} aria-pressed={s.keep} onClick={onKeep} data-tip={t("recent.keepSay")}>
            {s.keep && <Icon name="check" className="rg-keep-icon" />}
            {s.keep ? t("recent.keptAct") : t("recent.keep")}
          </button>
          <button type="button" className={"sb-spectate rg-delete" + (sure ? " is-sure" : "")} onClick={onDelete} onBlur={() => sure && onUnsure()}>
            {sure ? t("recent.deleteSure") : t("recent.delete")}
          </button>
        </div>
      </div>
    </div>
  );
}

interface ServerDetailsProps {
  keep: boolean | null; // null: no KEEP (clips off, or signed out)
  onKeep(on: boolean, rounds: ServerRound[] | null): Promise<void>;
  onDownload(): Promise<void>;
  s: ServerSession;
  alsoHere: boolean; // the device holds the same game
  detail: ServerSessionDetail | "failed" | null; // its rounds; null: not read yet
  canWatch: boolean;
  sharing: Sharing | null;
  onWatch(round: number): void;
  onShare(what: Sharing["what"], round: number | null): void;
  onShareDone(): void;
  onUnshare(token: string): Promise<void>;
}

function ServerDetails({ s, alsoHere, detail, canWatch, sharing, onWatch, onShare, onShareDone, onUnshare, keep, onKeep, onDownload }: ServerDetailsProps) {
  const [keepSay, setKeepSay] = useState<string | null>(null);
  const [keeping, setKeeping] = useState(false);
  const [getting, setGetting] = useState<"busy" | "failed" | null>(null);
  const flipKeep = () => {
    if (keep === null || keeping) return;
    setKeeping(true);
    setKeepSay(null);
    onKeep(!keep, detail && detail !== "failed" ? detail.rounds : null).then(
      () => setKeeping(false),
      (e: unknown) => {
        setKeeping(false);
        const max = e instanceof PlatformError && typeof e.problem.max === "number" ? e.problem.max : 50;
        setKeepSay(isKeptFull(e) ? t("recent.keptFull", { max: num(max) }) : t("recent.keepFailed"));
      }
    );
  };
  const download = () => {
    setGetting("busy");
    onDownload().then(
      () => setGetting(null),
      () => setGetting("failed")
    );
  };
  const rounds: ServerRound[] | null = detail && detail !== "failed" ? detail.rounds : null;
  const matches = rounds ? serverMatches(rounds, s.mode) : [];
  const f = factsOf({ kind: "server", key: "", s, local: null }, false, detail ? new Map([[s.id, detail]]) : NO_DETAILS);
  const mode = modeWord(serverModeOf(s.mode));
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">
        <Colored text={s.server} />
      </h3>
      <p className="rg-d-sub">
        {[mode, whenWords(s.startedAt * 1000), s.source === "community" ? t("recent.community") : null].filter(Boolean).map((x, i) => (
          <span key={i}>{x}</span>
        ))}
      </p>
      <div className="rg-d-result">
        <Result f={f} big />
        <p className="rg-d-facts">
          <span>{clockText(serverSeconds(s))}</span>
          <span>{countWords(f)}</span>
          <span>{keep ? t("recent.d.keptUntil") : t("recent.d.until", { day: dayWords(s.startedAt * 1000 + RETENTION_MS) })}</span>
        </p>
      </div>
      <p className="sb-d-quiet">
        {s.source === "saved"
          ? (s.confidence ?? 1) > 1
            ? t("recent.d.fromSavedMany", { n: num(s.confidence ?? 1) })
            : t("recent.d.fromSaved")
          : s.source === "community"
            ? t("recent.d.fromCommunity")
            : t("recent.d.fromRoom")}{" "}
        {alsoHere ? (s.source === "saved" ? t("recent.d.alsoHereSaved") : t("recent.d.alsoHere")) : null}
      </p>

      <div className={"sb-d-body rg-d-body" + (sharing ? " is-folded" : "")}>
        <RoundsHead matches={f.matches} rounds={s.rounds} />
        {sharing ? null : detail === "failed" ? (
          <p className="sb-d-quiet">{t("recent.d.roundsFailed")}</p>
        ) : rounds ? (
          <RoundList lines={serverLines(rounds)} matches={matches} canWatch={canWatch} onWatch={onWatch} onShare={(id, n) => onShare({ roundId: id }, n)} />
        ) : (
          <ol className="sb-roster rg-rounds">
            {Array.from({ length: Math.min(s.rounds, 6) }, (_, i) => (
              <li key={"wait" + i}>
                <span className="rg-round is-wait">
                  <span className="rg-round-n">{f.each ? t("recent.d.match", { n: i + 1 }) : t("recent.d.round", { n: i + 1 })}</span>
                  <span className="rg-round-won sb-dash">–</span>
                </span>
              </li>
            ))}
          </ol>
        )}
      </div>

      <div className="sb-d-acts rg-d-acts">
        {sharing ? (
          <SharePanel sharing={sharing} onDone={onShareDone} onRetry={() => onShare(sharing.what, sharing.round)} onDelete={onUnshare} />
        ) : (
          <>
            {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
            <div className="rg-d-row is-two">
              <button type="button" className="sb-join rg-watch-act" disabled={!canWatch} onClick={() => onWatch(0)}>
                {t("recent.watch")}
              </button>
              <button type="button" className="sb-bookmark rg-share" onClick={() => onShare({ sessionId: s.id }, null)}>
                <Icon name="link" className="sb-bookmark-icon" />
                {t("recent.share")}
              </button>
            </div>
            {/* the game kept past 7 days, and its record as a file */}
            <div className={"rg-d-row rg-d-more" + (keep === null ? " is-one" : " is-two")}>
              {keep !== null && (
                <button type="button" className={"sb-spectate rg-keep" + (keep ? " is-on" : "")} aria-pressed={keep} disabled={keeping} onClick={flipKeep} data-tip={t("recent.keepServerSay")}>
                  {keep && <Icon name="check" className="rg-keep-icon" />}
                  {keep ? t("recent.keptServer") : t("recent.keepServer")}
                </button>
              )}
              <button type="button" className="sb-spectate rg-download" disabled={getting === "busy"} onClick={download} data-tip={t("recent.downloadSay")}>
                {getting === "busy" ? t("recent.downloading") : t("recent.download")}
              </button>
            </div>
            {keepSay && (
              <p className="rg-keep-say" role="status">
                {keepSay}
              </p>
            )}
            {getting === "failed" && (
              <p className="cell rg-fail" role="alert">
                {t("recent.downloadFailed")}
              </p>
            )}
          </>
        )}
      </div>
    </div>
  );
}

// the address of a link, COPY beside it
function LinkWell({ token }: { token: string }) {
  const url = shareLink(token);
  const field = useRef<HTMLInputElement>(null);
  const [copied, setCopied] = useState(false);
  useEffect(() => {
    if (!copied) return;
    const timer = window.setTimeout(() => setCopied(false), 2200);
    return () => window.clearTimeout(timer);
  }, [copied]);
  return (
    <div className="rg-link">
      <label className="dc-well rg-link-well">
        <input ref={field} readOnly value={url} aria-label={t("recent.sh.url")} onFocus={(e) => e.currentTarget.select()} spellCheck={false} />
      </label>
      <button type="button" className={"sb-bookmark rg-copy" + (copied ? " is-on" : "")} onClick={() => void copyText(url, field.current).then((ok) => (setCopied(ok), ok && linkCopied("replay")))} aria-live="polite">
        <Icon name={copied ? "check" : "copy"} className="sb-bookmark-icon" />
        {copied ? t("recent.sh.copied") : t("recent.sh.copy")}
      </button>
    </div>
  );
}

function ShareSay({ round = false }: { round?: boolean }) {
  return (
    <div className="rg-share-say">
      <p>{round ? t("recent.sh.say1Round") : t("recent.sh.say1")}</p>
      <p>{t("recent.sh.say2")}</p>
      <p>{t("recent.sh.say3")}</p>
    </div>
  );
}

interface SharePanelProps {
  sharing: Sharing;
  onDone(): void;
  onRetry(): void;
  onDelete(token: string): Promise<void>;
}

function SharePanel({ sharing, onDone, onRetry, onDelete }: SharePanelProps) {
  const [sure, setSure] = useState(false);
  const [failed, setFailed] = useState(false);
  const what = sharing.round ? t("recent.sh.whatRound", { n: sharing.round }) : t("recent.sh.whatSession");
  return (
    <div className="rg-sharing" role="group" aria-label={t("recent.sh.head")}>
      <h4 className="sb-roster-h rg-sharing-h">
        {t("recent.sh.head")} <span className="sb-roster-n">{what}</span>
      </h4>
      {sharing.state === "making" && <p className="sb-d-quiet rg-making">{t("recent.sh.making")}</p>}
      {sharing.state === "failed" && <p className="cell rg-fail" role="alert">{sharing.error}</p>}
      {sharing.state === "ready" && sharing.token && <LinkWell token={sharing.token} />}
      {sharing.state !== "failed" && <ShareSay round={!!sharing.round} />}
      {failed && <p className="cell rg-fail" role="alert">{t("recent.l.failed")}</p>}
      <div className="rg-d-row is-two rg-sharing-acts">
        {sharing.state === "failed" ? (
          <button type="button" className="sb-spectate" onClick={onRetry}>
            {t("recent.sh.retry")}
          </button>
        ) : (
          <button
            type="button"
            className={"sb-spectate rg-delete" + (sure ? " is-sure" : "")}
            disabled={sharing.state !== "ready"}
            onBlur={() => setSure(false)}
            onClick={() => {
              if (!sharing.token) return;
              if (!sure) return setSure(true);
              setSure(false);
              onDelete(sharing.token).catch(() => setFailed(true));
            }}
          >
            {sure ? t("recent.l.deleteSure") : t("recent.l.delete")}
          </button>
        )}
        <button type="button" className="sb-spectate" onClick={onDone}>
          {t("recent.sh.done")}
        </button>
      </div>
    </div>
  );
}

interface LinkDetailsProps {
  l: ReplayShare;
  canWatch: boolean;
  sure: boolean;
  onWatch(): void;
  onDelete(): Promise<void>;
  onUnsure(): void;
}

function LinkDetails({ l, canWatch, sure, onWatch, onDelete, onUnsure }: LinkDetailsProps) {
  const [failed, setFailed] = useState(false);
  const mode = modeWord(serverModeOf(l.mode));
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">
        <Colored text={l.server} />
      </h3>
      <p className="rg-d-sub">
        {[mode, whenWords(l.startedAt * 1000), l.source === "community" ? t("recent.community") : null].filter(Boolean).map((x, i) => (
          <span key={i}>{x}</span>
        ))}
      </p>
      <Facts
        items={[
          [t("recent.d.rounds"), l.kind === "round" ? t("recent.l.round") : num(l.rounds)],
          [t("recent.l.made"), dayWords(l.createdAt * 1000)],
          [t("recent.l.stops"), dayWords(l.expiresAt * 1000)]
        ]}
      />
      <div className="sb-d-body rg-d-body rg-link-body">
        <h4 className="sb-roster-h">{t("recent.sh.head")}</h4>
        <LinkWell token={l.token} />
        <ShareSay round={l.kind === "round"} />
      </div>
      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        {failed && <p className="cell rg-fail" role="alert">{t("recent.l.failed")}</p>}
        <div className="rg-d-row is-two">
          <button type="button" className="sb-join rg-watch-act" disabled={!canWatch} onClick={onWatch}>
            {t("recent.watch")}
          </button>
          <button
            type="button"
            className={"sb-spectate rg-delete" + (sure ? " is-sure" : "")}
            onClick={() => {
              setFailed(false);
              onDelete().catch(() => setFailed(true));
            }}
            onBlur={() => sure && onUnsure()}
          >
            {sure ? t("recent.l.deleteSure") : t("recent.l.delete")}
          </button>
        </div>
      </div>
    </div>
  );
}

// ---- a share link opened ----------------------------------------------------------------------

interface SharedViewProps {
  token: string;
  engine: ReplayEngine | null;
  graphics: GraphicsSettings | null;
  onLeave(): void;
  handle: { current: ReplayHandle | null };
}

function SharedView({ token, engine, graphics, onLeave, handle }: SharedViewProps) {
  const [got, setGot] = useState<{ pack: ReplayPack } | "dead" | "failed" | null>(null);
  const [tries, setTries] = useState(0);
  const actRef = useRef<HTMLButtonElement>(null);
  useEffect(() => {
    let gone = false;
    setGot(null);
    const read = loadShared(token);
    read.then(
      (pack) => !gone && setGot(pack.rounds.size ? { pack } : "dead"),
      (e) => !gone && setGot(isGone(e) || (e instanceof Error && e.message === "dead") ? "dead" : "failed")
    );
    return () => {
      gone = true;
    };
  }, [token, tries]);
  useEffect(() => {
    if (got === "dead" || got === "failed") window.setTimeout(() => actRef.current?.focus({ preventScroll: true }), 120);
  }, [got]);

  const viewer = useMemo(() => {
    if (!got || typeof got === "string") return null;
    const id = "shared-" + token;
    const { source, startedAt } = packViewer(got.pack, id, false);
    const first = got.pack.played?.[0] ?? null;
    const name = first ? stripColors(first.server) : t("recent.sv.title");
    return { id, source, views: roundViews(Promise.resolve(got.pack), token), ...viewerEvent(id, name, first?.mode ?? null, startedAt), title: [name, modeWord(serverModeOf(first?.mode ?? null))] };
  }, [got, token]);

  if (viewer)
    return (
      <div className="rg-watch" id="recent-games">
        <Replay
          key={viewer.id}
          e={viewer.e}
          matchId={viewer.id}
          rec={0}
          source={viewer.source}
          engine={engine}
          graphics={graphics}
          go={onLeave}
          handle={handle}
          local={{ title: viewer.title.filter(Boolean).join("   "), back: onLeave, app: "retrocycles://replay/" + token, views: viewer.views }}
        />
      </div>
    );

  return (
    <div className="sb rg rg-shared" id="recent-games">
      <button className="sb-home" type="button" aria-label={t("connect.browser.home")} tabIndex={-1} onClick={onLeave} />
      <button className="sb-back" type="button" aria-keyshortcuts="Escape" onClick={onLeave}>
        <Icon name="arrow-left" className="sb-back-icon" />
        {t("connect.browser.back")}
      </button>
      <header className="sb-plate">
        <h2 className="sb-h">{t("recent.sv.title")}</h2>
      </header>
      <div className="sb-main rg-main rg-shared-main">
        <section className="sb-board rg-board">
          {got === null ? (
            <div className="sb-none rg-none">
              <p className="sb-none-say" role="status">
                {t("recent.sv.loading")}
              </p>
            </div>
          ) : got === "dead" ? (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{t("recent.sv.deadH")}</h3>
              <p className="sb-none-say">{t("recent.sv.deadSay")}</p>
              <button ref={actRef} type="button" className="sb-act" onClick={onLeave}>
                {t("recent.sv.play")}
              </button>
            </div>
          ) : (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{t("recent.sv.failedH")}</h3>
              <p className="sb-none-say">{t("recent.sv.failedSay")}</p>
              <div className="rg-none-acts">
                <button ref={actRef} type="button" className="sb-act" onClick={() => setTries((n) => n + 1)}>
                  {t("recent.sv.retry")}
                </button>
                <button type="button" className="sb-act is-quiet" onClick={onLeave}>
                  {t("recent.sv.play")}
                </button>
              </div>
            </div>
          )}
        </section>
      </div>
    </div>
  );
}

// ---- a pickup match's link opened -------------------------------------------------------------

// the link's match before it plays: one line while it is read, else what went wrong and the way on
function MatchLink({ state, onRetry, onLeave }: { state: "dead" | "limited" | "failed" | null; onRetry(): void; onLeave(): void }) {
  const actRef = useRef<HTMLButtonElement>(null);
  useEffect(() => {
    if (state) window.setTimeout(() => actRef.current?.focus({ preventScroll: true }), 120);
  }, [state]);
  return (
    <div className="sb rg rg-shared" id="recent-games">
      <button className="sb-home" type="button" aria-label={t("connect.browser.home")} tabIndex={-1} onClick={onLeave} />
      <button className="sb-back" type="button" aria-keyshortcuts="Escape" onClick={onLeave}>
        <Icon name="arrow-left" className="sb-back-icon" />
        {t("connect.browser.back")}
      </button>
      <header className="sb-plate">
        <h2 className="sb-h">{t("recent.sv.title")}</h2>
      </header>
      <div className="sb-main rg-main rg-shared-main">
        <section className="sb-board rg-board">
          {state === null ? (
            <div className="sb-none rg-none">
              <p className="sb-none-say" role="status">
                {t("recent.sv.loading")}
              </p>
            </div>
          ) : (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{state === "dead" ? t("recent.sv.deadH") : state === "limited" ? t("pickup.limitedH") : t("recent.sv.failedH")}</h3>
              <p className="sb-none-say">{state === "dead" ? t("pickup.d.gone") : state === "limited" ? t("pickup.limitedSay") : t("recent.sv.failedSay")}</p>
              <div className="rg-none-acts">
                {state !== "dead" && (
                  <button ref={actRef} type="button" className="sb-act" onClick={onRetry}>
                    {t("recent.sv.retry")}
                  </button>
                )}
                <button ref={state === "dead" ? actRef : undefined} type="button" className={"sb-act" + (state === "dead" ? "" : " is-quiet")} onClick={onLeave}>
                  {t("recent.sv.play")}
                </button>
              </div>
            </div>
          )}
        </section>
      </div>
    </div>
  );
}

// ---- a clip's link opened ---------------------------------------------------------------------

interface ClipViewProps {
  token: string;
  api: ClipsApi;
  engine: ReplayEngine | null;
  graphics: GraphicsSettings | null;
  onLeave(): void;
  handle: { current: ReplayHandle | null };
  own?: boolean; // the player's own clip from CLIPS: BACK goes to the list
  clipId?: string; // the clip's number when the page has it (the player's own list): its link's campaign
}

// the clip's one round in the viewer, its window in a loop with its camera, its title and maker; WATCH
// THE REST OF THE ROUND for every clip (a clip's file is its whole round). No sign-in. A dead link says so calmly, with a way into the game
export function ClipView({ token, api, engine, graphics, onLeave, handle, own = false, clipId }: ClipViewProps) {
  const [got, setGot] = useState<{ info: ClipInfo; pack: ReplayPack } | "dead" | "limited" | "failed" | null>(null);
  const [tries, setTries] = useState(0);
  const actRef = useRef<HTMLButtonElement>(null);
  useEffect(() => {
    let gone = false;
    setGot(null);
    (async () => {
      const info = await api.info(token);
      const pack = await api.pack(token, info.pack);
      return { info, pack };
    })().then(
      (x) => !gone && setGot(x.pack.rounds.size ? x : "dead"),
      (e: unknown) => !gone && setGot(isGone(e) ? "dead" : e instanceof PlatformError && e.status === 429 ? "limited" : "failed")
    );
    return () => {
      gone = true;
    };
  }, [token, api, tries]);
  useEffect(() => {
    if (typeof got === "string") window.setTimeout(() => actRef.current?.focus({ preventScroll: true }), 120);
  }, [got]);

  const viewer = useMemo(() => {
    if (!got || typeof got === "string") return null;
    const { info, pack } = got;
    const id = "clip-" + token;
    const pickup = info.kind === "pickup";
    // a pickup clip: its public chat and the names the pack links; a tournament's: the names and the sides, as in the
    // event's replay; a room's or a device's: no chat
    const tour = info.kind === "tournament";
    // the whole round (WATCH THE REST) when the platform still has it; an older platform's pack is the whole round
    const { source, startedAt } = clipViewer(pack, id, pickup, pickup || tour, tour, info.rest ? () => api.round(token) : null);
    const place = stripColors(info.place) || t("clip.untitled");
    const mode = info.kind === "pickup" ? pickupModeWord(info.mode) : modeWord(serverModeOf(info.mode)) ?? modeWord(info.mode);
    const play: ClipPlay = { win: { from: info.from, to: info.to }, camera: info.camera, title: info.title, by: info.by ? stripColors(info.by) : null, token, id: info.id ?? clipId ?? null, noRest: info.rest === false };
    // the view file of the clip's player: one file for its round, the clip's own and its whole round alike
    let viewFile: Promise<ArrayBuffer | null> | null = null;
    const views = info.views.length && api.views ? () => (viewFile ??= api.views!(token)) : null;
    return { id, source, views, ...viewerEvent(id, place, info.mode, info.startedAt ? info.startedAt * 1000 : startedAt), title: [place, mode], play, shades: pickup, match: info.match };
  }, [got, token]);

  if (viewer)
    return (
      <div className="rg-watch" id="recent-games">
        <Replay
          key={viewer.id}
          e={viewer.e}
          matchId={viewer.id}
          rec={0}
          source={viewer.source}
          engine={engine}
          graphics={graphics}
          go={onLeave}
          handle={handle}
          local={{ title: viewer.title.filter(Boolean).join("   "), back: onLeave, shades: viewer.shades, play: viewer.play, match: viewer.match, views: viewer.views,
            app: own || CLIP_EMBED === token ? undefined : "retrocycles://clip/" + token,
            embed: CLIP_EMBED === token ? { out: clipOutLink(token) } : null }}
        />
      </div>
    );

  // the clip card's player (an X post's frame): one line while it loads, else what went wrong, and the way to the game
  if (CLIP_EMBED === token)
    return (
      <div className="ce-gone" id="recent-games" role="status">
        {got === null ? (
          <p className="ce-gone-say">{t("clip.sv.loading")}</p>
        ) : (
          <>
            <h2 className="ce-gone-h">{got === "dead" ? t("clip.sv.deadH") : got === "limited" ? t("pickup.limitedH") : t("clip.sv.failedH")}</h2>
            <p className="ce-gone-say">{got === "dead" ? t("clip.sv.deadSay") : got === "limited" ? t("clip.sv.limitedSay") : t("clip.sv.failedSay")}</p>
            <a className="ce-out" href={fullPageLink()} target="_blank" rel="noopener">
              <span>{t("recent.sv.play")}</span>
              <Icon name="external" className="ce-out-icon" />
            </a>
          </>
        )}
      </div>
    );

  return (
    <div className="sb rg rg-shared" id="recent-games">
      <button className="sb-home" type="button" aria-label={t("connect.browser.home")} tabIndex={-1} onClick={onLeave} />
      <button className="sb-back" type="button" aria-keyshortcuts="Escape" onClick={onLeave}>
        <Icon name="arrow-left" className="sb-back-icon" />
        {t("connect.browser.back")}
      </button>
      <header className="sb-plate">
        <h2 className="sb-h">{t("clip.head")}</h2>
      </header>
      <div className="sb-main rg-main rg-shared-main">
        <section className="sb-board rg-board">
          {got === null ? (
            <div className="sb-none rg-none">
              <p className="sb-none-say" role="status">
                {t("clip.sv.loading")}
              </p>
            </div>
          ) : got === "dead" ? (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{t("clip.sv.deadH")}</h3>
              <p className="sb-none-say">{t("clip.sv.deadSay")}</p>
              <button ref={actRef} type="button" className="sb-act" onClick={onLeave}>
                {own ? t("recent.back") : t("recent.sv.play")}
              </button>
            </div>
          ) : (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{got === "limited" ? t("pickup.limitedH") : t("clip.sv.failedH")}</h3>
              <p className="sb-none-say">{got === "limited" ? t("clip.sv.limitedSay") : t("clip.sv.failedSay")}</p>
              <div className="rg-none-acts">
                <button ref={actRef} type="button" className="sb-act" onClick={() => setTries((n) => n + 1)}>
                  {t("recent.sv.retry")}
                </button>
                <button type="button" className="sb-act is-quiet" onClick={onLeave}>
                  {own ? t("recent.back") : t("recent.sv.play")}
                </button>
              </div>
            </div>
          )}
        </section>
      </div>
    </div>
  );
}
