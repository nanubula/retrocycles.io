// Replays: the home menu's REPLAYS line, a full opaque page in the Server Browser's frame (its
// BACK, plate, a context line, the board and the docked details; servers.css, recent.css, replays.css), as
// the Leaderboards page is. Two sections in the plate beside the title: MY GAMES (below) and PICKUP
// MATCHES (PickupMatches.tsx: public replays of our pickup rooms, with no sign-in; FIND a player in the
// plate). The section chosen last stays for the browser session; at first My games when the player has
// games, else Pickup matches. While the platform has pickup replays off (404) there are no sections.
// MY GAMES: the player's own games in one list, newest first, one row a session (the
// rounds played in a row on one server), and the focused session's details at the right:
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
//   Enter watches; Esc is App's (on a phone it closes the details first). In the viewer, its own keys.
// - A phone: the board alone; a row opens its details full width, BACK goes to the list.
import { forwardRef, useCallback, useEffect, useImperativeHandle, useMemo, useRef, useState, useSyncExternalStore, type ReactNode } from "react";
import type { ReplayEngine, GraphicsSettings } from "../platform/replay";
import type { ReplayPack } from "../platform/replayPack";
import type { TourSource } from "../platform/tournaments";
import { deleteAll, deleteSession, roundBytes, setKeep, setRecordOn, useLocalSessions, useRecordPrefs, type LocalRound, type LocalSession } from "../platform/localGames";
import { platformState, subscribePlatform } from "../platform/session";
import { Switch } from "./settings/controls";
import { summaryOf, youWon } from "../platform/localGamesModel";
import { mergeSessions, pickupKey, roundResult, serverModeOf, serverSeconds, type RecentEntry, type ReplayShare, type ServerRound, type ServerSession } from "../platform/recentModel";
import { PlatformError } from "../platform/client";
import { isGone, loadShared, shareLink, useServerGames, useSessionDetail, type ServerGames } from "../platform/playerReplays";
import { laterViewer, oneRecording, packViewer, viewerEvent, viewerSource } from "../platform/recentViewer";
import { clockText } from "../platform/history";
import { Replay, type ReplayHandle } from "./tournaments/history/Replay";
import { Colored, stripColors } from "./Colored";
import { Icon } from "./Icons";
import { num, t, type PlainKey } from "../i18n";
import { MatchDetails, PickupMatches, pickupModeWord, type PickupHandle } from "./PickupMatches";
import { LIVE_PICKUP, usePickupList } from "../platform/pickupReplays";
import { dayGroups, firstSection, shownSection, type PickupFilter, type PickupMatch, type PickupMode, type Section } from "../platform/pickupModel";
import { recordTeamColour } from "./tournaments/history/replay/pure";
import { ClipsSection, type ClipsHandle } from "./ClipsSection";
import { clipLink, clipOfSave, isKeptFull, LIVE_CLIPS, saveFile, useClips, type ClipsApi } from "../platform/clips";
import { CLIP_EMBED, clipOutLink, fullPageLink } from "../links";
import { fileStem, type ClipInfo, type ClipOrigin, type MyClip, type TronstatsClip } from "../platform/clipsModel";
import type { ClipHost, ClipPlay } from "./tournaments/history/Replay";
import { removeDraft, useDrafts, type ClipDraft } from "../platform/liveClips";
import { roundAtPress } from "../platform/clipsModel";

export interface RecentGamesHandle {
  key(e: KeyboardEvent): boolean;
}


interface RecentGamesProps {
  open: boolean;
  engine: ReplayEngine | null; // null: the client cannot play recordings (or is not ready)
  graphics?: GraphicsSettings | null;
  onBack(): void;
  onSettings(): void; // the Settings sheet on REPLAYS, where the switch and the space are
  onSignIn(): void; // the sign-in, for the room's games
  shared?: string | null; // a share link's token: the page plays that link's game (the share view)
  clip?: string | null; // a clip link's token: the page plays that clip (ClipView)
}

type Tab = "games" | "links";

type Watch =
  | { kind: "local"; id: string; round: number }
  | { kind: "server"; id: number; round: number }
  | { kind: "link"; token: string }
  | { kind: "pickup"; m: PickupMatch; round: number }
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
  score: number | null;
  won: number | null; // the rounds the player's team won; null: no round says who won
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
              {t("recent.result.of", { won: num(f.won), n: num(f.rounds) })} <span className="rg-of-word">{t("recent.result.rounds", { n: f.rounds })}</span>
            </span>
          </>
        ) : f.won === 0 ? (
          <span className="rg-result-quiet">{t("recent.result.none")}</span>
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

function factsOf(e: RecentEntry, mixed: boolean): RowFacts {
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
      score: null,
      won: null,
      watched: false,
      kept: false
    };
  }
  if (e.kind === "server") {
    const s = e.s;
    return {
      name: s.server,
      mode: modeWord(serverModeOf(s.mode)),
      where: s.source === "community" ? t("recent.community") : null,
      at: s.startedAt * 1000,
      seconds: serverSeconds(s),
      rounds: s.rounds,
      score: s.score,
      won: typeof s.roundsWon === "number" ? s.roundsWon : null,
      watched: false,
      kept: !!s.kept
    };
  }
  const sum = summaryOf(e.s);
  const watched = e.s.rounds.length > 0 && e.s.rounds.every((r) => r.spectating);
  const told = e.s.rounds.some((r) => !r.spectating && r.winner && r.team);
  return {
    name: serverName(e.s),
    mode: modeWord(e.s.mode),
    where: mixed ? t("recent.here") : null,
    at: e.s.startedAt,
    seconds: sum.seconds,
    rounds: sum.rounds,
    score: sum.score,
    won: told ? e.s.rounds.filter(youWon).length : null,
    watched,
    kept: e.s.keep
  };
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

async function copyText(text: string, field: HTMLInputElement | null): Promise<boolean> {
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

// ---- the page ---------------------------------------------------------------------------------

export const RecentGames = forwardRef<RecentGamesHandle, RecentGamesProps>(function RecentGames({ open, engine, graphics = null, onBack, onSettings, onSignIn, shared = null, clip = null }, ref) {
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
  const [linkFocus, setLinkFocus] = useState<string | null>(null);
  const [detail, setDetail] = useState(false); // a phone: the details instead of the list
  const [watch, setWatch] = useState<Watch | null>(null);
  const [sure, setSure] = useState<"one" | "all" | "link" | null>(null);
  // the clip key's drafts from games (Clips v2): the one opened in the viewer, and why one did not open
  const drafts = useDrafts();
  const [draftOpen, setDraftOpen] = useState<ClipDraft | null>(null);
  const [draftNote, setDraftNote] = useState<{ id: string; text: string } | null>(null);
  const [sharing, setSharing] = useState<Sharing | null>(null);
  const rootRef = useRef<HTMLDivElement>(null);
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
  const clipsShown = clips.status === "ready" || clips.status === "signedOut" || clips.status === "failed";
  const clipSignedIn = clips.status !== "signedOut" && platform.mode === "platform" && !!platform.user;
  // the section shows once the platform answered with matches or an error other than off (404)
  const [pickupSeen, setPickupSeen] = useState(false);
  useEffect(() => {
    if (pickup.list.status === "ready" || pickup.list.status === "limited" || pickup.list.status === "failed") setPickupSeen(true);
  }, [pickup.list.status]);
  const pickupShown = pickupSeen && pickup.list.status !== "off";

  const mineWaiting = list === null || (server.status === "loading" && !local.length);
  // the section: the one chosen in this session, else My games when the player has games
  const [chosen, setChosen] = useState<Section | null>(() => rememberedSection() as Section | null);
  const sectionsShown = pickupShown || clipsShown;
  const section: Section = sectionsShown ? shownSection(chosen ?? firstSection(null, mineWaiting || entries.length > 0, pickupShown), { pickup: pickupShown, clips: clipsShown }) : "mine";
  // decided once the player's games are known: deleting the last game does not change the section
  useEffect(() => {
    if (!chosen && sectionsShown && !mineWaiting) setChosen(firstSection(rememberedSection(), entries.length > 0, pickupShown));
  }, [chosen, sectionsShown, pickupShown, mineWaiting, entries.length]);
  const pickSection = useCallback((x: Section) => {
    setChosen(x);
    rememberSection(x);
    setDetail(false);
    setSure(null);
  }, []);

  const linksTab = serverOn && tab === "links";
  const now = entries.find((e) => e.key === focus) ?? entries[0] ?? null;
  const link = shares.find((s) => s.token === linkFocus) ?? shares[0] ?? null;
  const used = local.reduce((a, s) => a + s.size, 0);
  const canWatch = !!engine;
  const rows = linksTab ? shares.map((s) => s.token) : entries.map((e) => e.key);
  const nowRow = linksTab ? link?.token ?? null : now?.key ?? null;

  // the links tab goes when the platform has no replays for this player
  useEffect(() => {
    if (!serverOn && tab === "links") setTab("games");
  }, [serverOn, tab]);
  // a deleted row's focus goes to the first
  useEffect(() => {
    if (focus && !entries.some((e) => e.key === focus)) setFocus(entries[0]?.key ?? null);
  }, [entries, focus]);
  useEffect(() => setSure(null), [nowRow, tab]);
  useEffect(() => {
    if (sharing && sharing.key !== now?.key) setSharing(null);
  }, [now?.key, sharing]);

  // the first focus once the page shows: the focused row, else the empty state's act
  useEffect(() => {
    if (!open || watch || shared || clip) return;
    const timer = window.setTimeout(() => {
      if (rootRef.current?.contains(document.activeElement)) return;
      const root = rootRef.current;
      const first = [".rg-row.is-on", ".rg-row", ".rg-none .sb-act", ".rg-save .st-switch"].map((q) => root?.querySelector<HTMLElement>(q)).find(Boolean);
      first?.focus({ preventScroll: true });
    }, 120);
    return () => window.clearTimeout(timer);
  }, [open, watch, list, server.status, tab, shared, section, pickup.list.status]);

  const focusRow = useCallback(
    (id: string) => {
      if (linksTab) setLinkFocus(id);
      else setFocus(id);
      requestAnimationFrame(() => listRef.current?.querySelector<HTMLElement>('[data-id="' + CSS.escape(id) + '"]')?.focus({ preventScroll: false }));
    },
    [linksTab]
  );

  const startWatch = useCallback(
    (e: RecentEntry, round = 0) => {
      if (!canWatch) return;
      if (e.kind === "local") {
        if (e.s.rounds.length) setWatch({ kind: "local", id: e.s.id, round });
      } else if (e.kind === "pickup") setWatch({ kind: "pickup", m: e.p.m, round });
      else setWatch({ kind: "server", id: e.s.id, round });
    },
    [canWatch]
  );

  const backFromWatch = useCallback(() => {
    const was = watch;
    setWatch(null);
    setDraftOpen(null);
    if (!was) return;
    if (was.kind === "pickup" && section === "mine") window.setTimeout(() => focusRow(pickupKey(was.m.id)), 60);
    else if (was.kind === "pickup") window.setTimeout(() => pickupRef.current?.focusList(), 60);
    else if (was.kind === "clip" || was.kind === "tronstats") window.setTimeout(() => clipsRef.current?.focusList(), 60);
    else if (was.kind === "link") window.setTimeout(() => focusRow(was.token), 60);
    else window.setTimeout(() => focusRow(was.kind === "local" ? "local-" + was.id : "server-" + was.id), 60);
  }, [watch, focusRow, section]);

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
        if (watch || shared || clip) {
          if (replayRef.current) return replayRef.current.key(e);
          // a share link's message: Esc goes into the game, as BACK does
          if ((shared || clip) && e.key === "Escape") {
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
        const at = Math.max(0, rows.indexOf(nowRow ?? ""));
        let to = -1;
        if (e.key === "ArrowDown") to = Math.min(rows.length - 1, at + 1);
        else if (e.key === "ArrowUp") to = Math.max(0, at - 1);
        else if (e.key === "Home") to = 0;
        else if (e.key === "End") to = rows.length - 1;
        else if (e.key === "Enter") {
          e.preventDefault();
          if (linksTab && link && canWatch) setWatch({ kind: "link", token: link.token });
          else if (!linksTab && now) startWatch(now);
          return true;
        }
        if (to < 0) return false;
        e.preventDefault();
        focusRow(rows[to]);
        return true;
      }
    }),
    [watch, shared, clip, section, detail, nowRow, rows, focusRow, linksTab, link, now, canWatch, startWatch, onBack]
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
    for (const s of local) {
      if (d.address && s.address && s.address !== d.address) continue;
      const i = roundAtPress(s.rounds.map((r) => ({ startedAt: r.unixTime * 1000, endedAt: r.unixTime * 1000 + r.length * 1000 })), d.at);
      if (i >= 0) {
        setDraftOpen(d);
        setWatch({ kind: "local", id: s.id, round: i });
        return;
      }
    }
    setDraftNote({ id: d.id, text: t("clips.draft.notYet") });
  };

  // CLIP in the viewer: the host saves through the platform and puts the new clip in the list
  const clipsOn = clipsShown;
  const hostOf = (origin: ClipHost["origin"], place: string, mode: string | null, startedAt: number | null, players: string[]): ClipHost | null =>
    clipsOn
      ? {
          signedIn: clipSignedIn,
          signIn: onSignIn,
          origin,
          save: async (o, w, camera, title) => {
            const made = await clipsApi.save(o, w, camera, title);
            clips.changed({ saved: clipOfSave(made, { kind: o.kind, title, from: w.from, to: w.to, camera, mode, startedAt, place, players, pickupMatchId: o.kind === "pickup" ? o.matchId : null }) });
            return { link: clipLink(made.token) };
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
        return r ? { kind: "device", mode: s.mode, server: stripColors(serverName(s)), startedAt: r.unixTime, bytes: () => bytes(s.id, serial) } : null;
      };
      return { key: "local-" + s.id, ...viewerEvent("local-" + s.id, stripColors(serverName(s)), s.mode, s.startedAt), source: localSource(s, bytes), title: [stripColors(serverName(s)), modeWord(s.mode)], round: watch.round, clip: hostOf(origin, stripColors(serverName(s)), s.mode, Math.floor(s.startedAt / 1000), []) };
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
        return { key: id, ...viewerEvent(id, room, m.mode ?? null, (m.startedAt ?? 0) * 1000), source: laterViewer(pack, id, true, true), title: [room, pickupModeWord(m.mode ?? null)], round: watch.round, shades: true, clip: host };
      const c = watch.c;
      const pk = c.pickup!;
      // the camera on the clip's player, as tronstats shows it (else the auto camera)
      const play: ClipPlay = { win: { from: pk.from, to: pk.to }, camera: c.focus ? { cam: "follow", name: c.focus } : { cam: "auto" }, title: c.title, by: null, whole: true };
      return { key: id + "-ts-" + c.id, ...viewerEvent(id, room, c.mode, (c.createdAt ?? 0) * 1000), source: laterViewer(pack, id, true, true), title: [pickupModeWord(c.mode)], round: Math.max(0, pk.round - 1), shades: true, clip: host, play };
    }
    if (watch.kind === "clip") return null;
    if (watch.kind === "server") {
      const s = server.sessions.find((x) => x.id === watch.id);
      if (!s) return null;
      const id = "server-" + s.id;
      const pack = server.load({ session: s.id });
      return { key: id, ...viewerEvent(id, stripColors(s.server), s.mode, s.startedAt * 1000), source: laterViewer(pack, id, true), title: [stripColors(s.server), modeWord(serverModeOf(s.mode))], round: watch.round, clip: hostOf(roomOrigin(pack), stripColors(s.server), s.mode, s.startedAt, []) };
    }
    const l = shares.find((x) => x.token === watch.token);
    if (!l) return null;
    const id = "link-" + l.token;
    const pack = server.load({ token: l.token });
    return { key: id, ...viewerEvent(id, stripColors(l.server), l.mode, l.startedAt * 1000), source: laterViewer(pack, id, false), title: [stripColors(l.server), modeWord(serverModeOf(l.mode))], round: 0, clip: hostOf(roomOrigin(pack), stripColors(l.server), l.mode, l.startedAt, []) };
    // the sources stay for one watch: a new list read does not start the viewer again
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [watch, clipsOn, clipSignedIn]);

  if (shared) return <SharedView token={shared} engine={engine} graphics={graphics} onLeave={onBack} handle={replayRef} />;
  if (clip) return <ClipView token={clip} api={clipsApi} engine={engine} graphics={graphics} onLeave={onBack} handle={replayRef} />;
  if (watch?.kind === "clip") return <ClipView token={watch.c.token} api={clipsApi} engine={engine} graphics={graphics} onLeave={backFromWatch} handle={replayRef} own />;

  if (watch && viewer)
    return (
      <div className="rg-watch" id="recent-games">
        <Replay
          key={viewer.key}
          e={viewer.e}
          matchId={viewer.key}
          rec={0}
          at={viewer.round > 0 ? { round: viewer.round, t: 0 } : undefined}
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
            draft: draftOpen && (watch.kind === "server" || watch.kind === "local") ? { gameTime: draftOpen.gameTime, seconds: draftOpen.seconds, self: draftOpen.self, onSaved: () => removeDraft(draftOpen.id) } : null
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
          onSignIn={onSignIn}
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
                  <span className="sb-tab-n">{num(x === "games" ? entries.length : shares.length)}</span>
                </button>
              ))}
            </div>
            {!linksTab && <span className="sb-sep" aria-hidden="true" />}
          </>
        )}
        {!linksTab && (
          <>
            <span className={"rg-save" + (on ? " is-on" : "")}>
              <span className="rg-state" id="st-rg-save-key">
                {t("recent.save")}
              </span>
              <Switch id="rg-save" on={on} onChange={setOn} />
            </span>
            <button type="button" className="rg-line-act" onClick={onSettings}>
              {t("recent.settings")}
              <Icon name="arrow-right" className="rg-line-icon" />
            </button>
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
                  {on ? t("recent.deviceOnSay") : signedIn === false ? t("recent.deviceOffSignedOutSay") : t("recent.deviceOffSay")}
                </p>
                {(!on || signedIn === false) && (
                  <div className="rg-none-acts">
                    {!on && (
                      <button type="button" className="sb-act" onClick={() => setOn(true)}>
                        {t("recent.saveAct")}
                      </button>
                    )}
                    {signedIn === false && (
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
                <div className="rg-list" ref={setList} role="listbox" aria-label={t("recent.list")}>
                  {dayGroups(entries, (e) => factsOf(e, mixed).at).map((g) => {
                    const head = dayHead(g);
                    return (
                      <div key={g.day} className="rg-day" role="group" aria-label={head}>
                        <div className="rg-day-h" aria-hidden="true">
                          {head}
                        </div>
                        {g.items.map((e) => {
                          const f = factsOf(e, mixed);
                          const isOn = e.key === now?.key;
                          return (
                            <div
                              key={e.key}
                              data-id={e.key}
                              className={"rg-row rg-game" + (isOn ? " is-on" : "")}
                              role="option"
                              aria-selected={isOn}
                              tabIndex={isOn ? 0 : -1}
                              onFocus={() => setFocus(e.key)}
                              onClick={() => {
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
                              <Result f={f} />
                              <span className="pk-len">
                                <span className="pk-clock">{clockText(f.seconds)}</span>
                                <span className="pk-rounds">{t("pickup.rounds", { n: f.rounds })}</span>
                              </span>
                            </div>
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
          ) : now?.kind === "server" ? (
            <ServerDetails
              key={now.key}
              s={now.s}
              alsoHere={!!now.local}
              games={server}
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

// a room's round in a loaded pack: its round id (the pack's rounds info)
function roomOrigin(pack: Promise<ReplayPack>) {
  return async (fileUrl: string): Promise<ClipOrigin | null> => {
    const p = await pack.catch(() => null);
    const file = fileUrl.slice(fileUrl.lastIndexOf("/") + 1);
    const r = p?.played?.find((x) => x.file === file);
    return r && r.id ? { kind: "room", roundId: r.id } : null;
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
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">
        <Colored text={serverName(s)} />
      </h3>
      <p className="rg-d-sub">{[mode, whenWords(s.startedAt)].filter(Boolean).map((x, i) => <span key={i}>{x}</span>)}</p>
      <div className="rg-d-result">
        <Result f={factsOf({ kind: "local", key: "", s }, false)} big />
        <p className="rg-d-facts">
          <span>{clockText(sum.seconds)}</span>
          <span>{t("pickup.rounds", { n: sum.rounds })}</span>
          <span>{sizeWords(s.size)}</span>
        </p>
      </div>
      <p className="sb-d-quiet">{watched ? t("recent.d.watched") : s.self ? t("recent.d.as", { name: stripColors(s.self) }) : null}</p>

      <div className="sb-d-body rg-d-body">
        <h4 className="sb-roster-h">
          {t("recent.d.roundsHead")} <span className="sb-roster-n">{num(s.rounds.length)}</span>
        </h4>
        <ol className="sb-roster rg-rounds">
          {s.rounds.map((r: LocalRound, i) => (
            <li key={r.serial + ":" + r.unixTime}>
              <button type="button" className="rg-round" disabled={!canWatch} onClick={() => onWatch(i)}>
                <span className="rg-round-n">{t("recent.d.round", { n: i + 1 })}</span>
                <span className={"rg-round-won" + (youWon(r) ? " is-you" : "")}>
                  {!r.spectating && r.winner && teamSwatch(r.winner)}
                  {r.spectating ? t("recent.d.watchedRound") : youWon(r) ? t("recent.d.youWon") : r.winner ? t("recent.d.wonBy", { team: stripColors(r.winner) }) : ""}
                </span>
                <span className="rg-round-len">{clockText(r.length)}</span>
                <span className="rg-round-score">{r.score === null || r.spectating ? "" : num(r.score)}</span>
              </button>
            </li>
          ))}
        </ol>
      </div>

      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        <div className="rg-d-row">
          <button type="button" className="sb-join rg-watch-act" disabled={!canWatch || !s.rounds.length} onClick={() => onWatch(0)}>
            {t("recent.watch")}
          </button>
          <button type="button" className={"sb-spectate rg-keep" + (s.keep ? " is-on" : "")} aria-pressed={s.keep} onClick={onKeep} title={t("recent.keepSay")}>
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
  games: ServerGames;
  canWatch: boolean;
  sharing: Sharing | null;
  onWatch(round: number): void;
  onShare(what: Sharing["what"], round: number | null): void;
  onShareDone(): void;
  onUnshare(token: string): Promise<void>;
}

function ServerDetails({ s, alsoHere, games, canWatch, sharing, onWatch, onShare, onShareDone, onUnshare, keep, onKeep, onDownload }: ServerDetailsProps) {
  const detail = useSessionDetail(games, s.id);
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
        <Result f={factsOf({ kind: "server", key: "", s, local: null }, false)} big />
        <p className="rg-d-facts">
          <span>{clockText(serverSeconds(s))}</span>
          <span>{t("pickup.rounds", { n: s.rounds })}</span>
          <span>{keep ? t("recent.d.keptUntil") : t("recent.d.until", { day: dayWords(s.startedAt * 1000 + RETENTION_MS) })}</span>
        </p>
      </div>
      <p className="sb-d-quiet">
        {s.source === "community" ? t("recent.d.fromCommunity") : t("recent.d.fromRoom")} {alsoHere ? t("recent.d.alsoHere") : null}
      </p>

      <div className={"sb-d-body rg-d-body" + (sharing ? " is-folded" : "")}>
        <h4 className="sb-roster-h">
          {t("recent.d.roundsHead")} <span className="sb-roster-n">{num(s.rounds)}</span>
        </h4>
        {sharing ? null : detail === "failed" ? (
          <p className="sb-d-quiet">{t("recent.d.roundsFailed")}</p>
        ) : (
          <ol className="sb-roster rg-rounds">
            {(rounds ?? Array.from({ length: Math.min(s.rounds, 6) }, () => null)).map((r, i) => {
              if (!r)
                return (
                  <li key={"wait" + i}>
                    <span className="rg-round is-wait">
                      <span className="rg-round-n">{t("recent.d.round", { n: i + 1 })}</span>
                      <span className="rg-round-won sb-dash">–</span>
                    </span>
                  </li>
                );
              const result = roundResult(r);
              return (
                <li key={r.id} className="rg-round-line">
                  <button type="button" className="rg-round" disabled={!canWatch} onClick={() => onWatch(i)}>
                    <span className="rg-round-n">{t("recent.d.round", { n: i + 1 })}</span>
                    <span className={"rg-round-won" + (result?.kind === "you" ? " is-you" : "")}>
                      {result?.kind === "team" && teamSwatch(result.team)}
                      {!result
                        ? ""
                        : result.kind === "you"
                          ? t("recent.d.youWon")
                          : result.kind === "team"
                            ? t("recent.d.wonBy", { team: stripColors(result.team) })
                            : t("recent.d.place", { place: num(result.place), of: num(result.of) })}
                    </span>
                    <span className="rg-round-len">{clockText(Math.max(0, r.endedAt - r.startedAt))}</span>
                    <span className="rg-round-score">{r.score === null ? "" : num(r.score)}</span>
                  </button>
                  <button
                    type="button"
                    className="rg-round-share"
                    aria-label={t("recent.shareRound", { n: i + 1 })}
                    title={t("recent.shareRound", { n: i + 1 })}
                    onClick={() => onShare({ roundId: r.id }, i + 1)}
                  >
                    <Icon name="link" />
                  </button>
                </li>
              );
            })}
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
                <button type="button" className={"sb-spectate rg-keep" + (keep ? " is-on" : "")} aria-pressed={keep} disabled={keeping} onClick={flipKeep} title={t("recent.keepServerSay")}>
                  {keep && <Icon name="check" className="rg-keep-icon" />}
                  {keep ? t("recent.keptServer") : t("recent.keepServer")}
                </button>
              )}
              <button type="button" className="sb-spectate rg-download" disabled={getting === "busy"} onClick={download} title={t("recent.downloadSay")}>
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
      <button type="button" className={"sb-bookmark rg-copy" + (copied ? " is-on" : "")} onClick={() => void copyText(url, field.current).then(setCopied)} aria-live="polite">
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
    return { id, source, ...viewerEvent(id, name, first?.mode ?? null, startedAt), title: [name, modeWord(serverModeOf(first?.mode ?? null))] };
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
          local={{ title: viewer.title.filter(Boolean).join("   "), back: onLeave, app: "retrocycles://replay/" + token }}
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

// ---- a clip's link opened ---------------------------------------------------------------------

interface ClipViewProps {
  token: string;
  api: ClipsApi;
  engine: ReplayEngine | null;
  graphics: GraphicsSettings | null;
  onLeave(): void;
  handle: { current: ReplayHandle | null };
  own?: boolean; // the player's own clip from CLIPS: BACK goes to the list
}

// the clip's one round in the viewer, its window in a loop with its camera, its title and maker; WATCH
// THE WHOLE ROUND for a pickup match's clip, and for a room's when the platform says the viewer played
// it. No sign-in. A dead link says so calmly, with a way into the game
export function ClipView({ token, api, engine, graphics, onLeave, handle, own = false }: ClipViewProps) {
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
    // a pickup clip: its public chat and the names the pack links; a room's or a device's: no chat
    const { source, startedAt } = packViewer(pack, id, pickup, pickup);
    const place = stripColors(info.place) || t("clip.untitled");
    const mode = info.kind === "pickup" ? pickupModeWord(info.mode) : modeWord(serverModeOf(info.mode)) ?? modeWord(info.mode);
    const play: ClipPlay = { win: { from: info.from, to: info.to }, camera: info.camera, title: info.title, by: info.by ? stripColors(info.by) : null, whole: pickup || info.participant, token };
    return { id, source, ...viewerEvent(id, place, info.mode, info.startedAt ? info.startedAt * 1000 : startedAt), title: [place, mode], play, shades: pickup };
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
          local={{ title: viewer.title.filter(Boolean).join("   "), back: onLeave, shades: viewer.shades, play: viewer.play,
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
