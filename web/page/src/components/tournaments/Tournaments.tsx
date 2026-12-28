// The Tournaments page: the home menu's TOURNAMENTS lane, a full opaque page like the
// Server Browser's. Three views
// in one frame, no router:
// - the hub: the featured event's hero (live, else the next, else the latest past), its bracket
//   at the left, LIVE NOW (or the latest final) and the upcoming events at the right, the last
//   past event in a band at the foot;
// - an event (/tournaments/<slug>): the hero, the stage cells (OVERVIEW, TEAMS, one per stage,
//   RULES; a finished stage has a check mark), the registration panel, the sheets (register,
//   edit, free agent, change request); its change stream is open while it is shown;
// - a team link (/tournaments/team/<token>): the roster, where a teammate presses their own name and CLAIM.
// The top band carries the menu's lanes as tabs (TOURNAMENTS marked) between the wordmark and the
// status bar, which App keeps over the page. Keys (App hands them here first): Esc closes a sheet,
// then goes back to the hub, then home; the arrows move the focus through the page (a pad's too).
import { forwardRef, useCallback, useContext, useEffect, useImperativeHandle, useMemo, useRef, useState, type ReactNode } from "react";
import { type Mode } from "../../modes";
import { rolesOf, type ClaimInfo, type FortRole, type Match, type Me, type MyTeam, type Team, type TournamentDetail, type TournamentList, type TournamentSummary } from "../../platform/tournamentTypes";
import { browserBarred, localDate, localTime, onDesktop, scoreText, tourErrorOf, useMinute, zonedSpan, zonedTime, type TourSource } from "../../platform/tournaments";
import { isTextField, moveFocus } from "../../keyboard";
import { useOffline } from "../../offline";
import { Icon } from "../Icons";
import { FinalStage, MiniBracket, PlayoffBox, Schedule, StandingsTable, TieLine, WatchLive, WatchButton, roundRobinOf } from "./Bracket";
import { finalMatchOf, isPlayoff, isPlayoffStage, managesTeam } from "../../platform/tournamentRules";
import { watchable } from "../../platform/tourBoard";
import { stageName } from "./history/MatchView";
import { Hero, artCss } from "./Hero";
import { AnnounceBand } from "./Announce";
import { DesktopOnly, DownloadDesktop } from "./DesktopOnly";
import { announcementOf } from "../../platform/announce";
import { EventName, Faces, LiveMark, PlayReplay, Rules, StateChip, TeamMark, eventLate, facesOf, modeWord } from "./parts";
import { AddPlayerSheet, AgentSheet, ChangeSheet, ClaimLink, RegisterSheet, errorWords, type Player, type SheetKind } from "./Sheets";
import type { TourView } from "../../platform/tournaments";
import { num, t, type PlainKey } from "../../i18n";
import type { GraphicsSettings, ReplayEngine } from "../../platform/replay";
import { Archive, RecentRecord } from "./history/Archive";
import { MatchView } from "./history/MatchView";
import { Replay, type ReplayHandle } from "./history/Replay";
import { useTourClips } from "./history/tourClips";
import { TeamPageView } from "./history/TeamPageView";
import { HistoryOverview, HistoryTeams, replaySet } from "./history/EventHistory";
import { Knockout, roundWord } from "./history/Knockout";
import { EMBED, pageRoot } from "../../links";
import { pageSiteUrl } from "../../platform/session";
import { ClaimSignups, PlacePanel, SignUpSheet, SignupList } from "./Signups";
import { DraftTab } from "./Draft";
import { SoloBracketTab, SoloOverview, SoloPanel, SoloPlayers, SoloSignUpSheet, SoloTop, soloOpen, soloStatus } from "./Solo";
import { SoloBracket } from "./SoloBracket";
import { DoubleBracket } from "./DoubleBracket";
import { doubleOf } from "../../platform/doubleElim";
import { bracketStage, bracketTree, isSolo, isSoloEvent, feederOf, nextPlace, roundOf, sideIn, treeOf } from "../../platform/solo";
import { isPlayersEvent, myPickNow, nextPick, picksMade, picksUntilMine } from "../../platform/draft";

export interface TournamentsHandle {
  key(e: KeyboardEvent): boolean; // a key while the page is up: true when the page took it
  region(): HTMLElement | null; // where Tab moves now: the open sheet, else the whole page
  show(v: TourView): void; // a view while the page is up (the address's, on back or forward)
}

interface TournamentsProps {
  open: boolean;
  source: TourSource;
  start: TourView; // the view to open on (a deep link's, else the hub)
  player: Player;
  onBack(): void; // home
  onGo(mode: Mode): void; // a lane's tab
  onSave(): void; // a guest's SAVE YOUR PROGRESS
  onSignIn?(): void; // the desktop client's SIGN IN (it has no guests), and CLIP's in a replay
  onView?(v: TourView): void; // the view shown (App keeps the address in step: platform/tournaments.ts)
  onWatch?(slug: string, matchId: string, sub: string): void; // WATCH LIVE: App connects as a spectator
  top?: ReactNode; // "Your match" (App), in the page's flow at the top of its content
  engine?: ReplayEngine | null; // the client's replay player
  graphics?: GraphicsSettings | null; // the game's graphics settings, for the replay viewer's Settings
}

// the event page's cells: overview, teams, a stage by its id, rules
type Tab = string;

// where the focus goes when a view shows: its main act, its cell, a team link's name, a past view's way back
// the page's own first focus shows the focus ring only to a keyboard: after a pointer's press it
// takes the focus without the ring (a white ring on the hero's act for a mouse)
let byPointer = false;
if (typeof window !== "undefined") {
  window.addEventListener("pointerdown", () => (byPointer = true), true);
  window.addEventListener("keydown", () => (byPointer = false), true);
}
function focusFirst(el: HTMLElement | null | undefined) {
  el?.focus({ preventScroll: true, focusVisible: !byPointer } as FocusOptions);
}

const FIRST_FOCUS = ".tn-acts .tn-btn:not(:disabled), .tn-cell.is-on, .tn-claim-name:not(:disabled), .mv-crumbs .tn-text-btn, .hs-tools .hs-toggle";

export const Tournaments = forwardRef<TournamentsHandle, TournamentsProps>(function Tournaments({ open, source, start, player, onBack, onSave, onSignIn, onView, onWatch, top, engine = null, graphics = null }, ref) {
  const [view, setView] = useState<TourView>(start);
  const [list, setList] = useState<TournamentList | null>(null);
  const [listFailed, setListFailed] = useState(false);
  const [events, setEvents] = useState<Record<string, TournamentDetail>>({});
  const [failed, setFailed] = useState<Record<string, boolean>>({});
  // the dev server's reason for UNAVAILABLE (console.error reaches the vite log too); none in a build
  const [why, setWhy] = useState<string | null>(null);
  const failedWith = useCallback((what: string, err: unknown) => {
    if (!import.meta.env.DEV) return;
    const text = what + ': ' + (err instanceof Error ? err.message : String(err));
    console.error('[tournaments] ' + text);
    setWhy(text);
  }, []);
  // the captain's own team, for the event it was read for (a late answer for another event never shows on this one)
  const [myTeamFor, setMyTeamFor] = useState<{ slug: string; team: MyTeam } | null>(null);
  // each event's newest read: an older answer that comes back later does not overwrite a newer one
  const readSeq = useRef<Record<string, number>>({});
  const [sheet, setSheet] = useState<SheetKind | null>(null);
  const sheetFrom = useRef<HTMLElement | null>(null);
  const rootRef = useRef<HTMLDivElement>(null);
  const scrollRef = useRef<HTMLDivElement>(null);
  const replayRef = useRef<ReplayHandle | null>(null);
  const clipHost = useTourClips(open && view.kind === "replay", onSignIn ?? onSave);
  const now = useMinute();

  // each opening starts on the view it was given
  useEffect(() => {
    if (!open) return;
    setView(start);
    setSheet(null);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [open]);

  const readList = useCallback(() => {
    source.list().then(
      (l) => {
        setList(l);
        setListFailed(false);
      },
      (err) => {
        setListFailed(true);
        failedWith("list", err);
      }
    );
  }, [source, failedWith]);

  const readEvent = useCallback(
    (slug: string) => {
      const seq = (readSeq.current[slug] ?? 0) + 1;
      readSeq.current[slug] = seq;
      const newest = () => readSeq.current[slug] === seq;
      source.event(slug).then(
        (d) => {
          if (!newest()) return;
          setEvents((x) => ({ ...x, [slug]: d }));
          setFailed((x) => ({ ...x, [slug]: false }));
          // a failed read of the team keeps the one read before (an open EDIT TEAM sheet keeps its team: with none it
          // would sign up a second team)
          if (managesTeam(d.me))
            source.myTeam(slug).then(
              (team) => newest() && setMyTeamFor({ slug, team }),
              () => undefined
            );
          else setMyTeamFor((x) => (x?.slug === slug ? null : x));
        },
        (err) => {
          if (!newest()) return;
          setFailed((x) => ({ ...x, [slug]: true }));
          failedWith(slug, err);
        }
      );
    },
    [source, failedWith]
  );

  useEffect(() => {
    if (open) readList();
  }, [open, readList]);

  // the event shown: the view's, or the hub's featured one
  const slug = view.kind === "event" || view.kind === "match" || view.kind === "replay" ? view.slug : view.kind === "hub" ? list?.featured ?? null : null;
  useEffect(() => {
    if (open && slug) readEvent(slug);
  }, [open, slug, readEvent]);

  // signed in (or out) while the page is up: the event says who I am in it, so it is read again
  const wasGuest = useRef(player.guest);
  useEffect(() => {
    if (wasGuest.current === player.guest) return;
    wasGuest.current = player.guest;
    if (open && slug) readEvent(slug);
  }, [player.guest, open, slug, readEvent]);

  // an event page follows its changes while it is open (a score: that match; anything else: read again);
  // the hub and a match page too while their event is not over. A past event from the archive (its
  // history) never changes: no stream, which also keeps the browser's connections to the platform free
  // (6 per server over HTTP/1.1: a few open tabs of streams made every other request wait until it
  // timed out on the local dev server)
  const shown = slug ? events[slug] : undefined;
  const known = !!shown;
  const archived = !!shown?.history;
  const over = !!shown && (shown.state === "finished" || shown.state === "cancelled");
  const streams = view.kind === "event" || ((view.kind === "hub" || view.kind === "match") && !over);
  useEffect(() => {
    if (!open || !slug || !streams || !known || archived) return;
    const s = slug;
    return source.watch(
      s,
      () => readEvent(s),
      (m: Match) =>
        setEvents((x) => {
          const d = x[s];
          if (!d) return x;
          return { ...x, [s]: { ...d, stages: d.stages.map((st) => (st.id === m.stageId ? { ...st, matches: st.matches.map((y) => (y.id === m.id ? m : y)) } : st)) } };
        })
    );
  }, [open, slug, streams, source, readEvent, known, archived]);

  // a sheet: the focus goes back where it came from when it closes
  const openSheet = (s: SheetKind) => {
    sheetFrom.current = document.activeElement as HTMLElement | null;
    setSheet(s);
  };
  const closeSheet = useCallback(() => {
    setSheet(null);
    const back = sheetFrom.current;
    window.setTimeout(() => back?.focus({ preventScroll: true }), 0);
  }, []);

  const go = useCallback((v: TourView) => {
    setView(v);
    setSheet(null);
    scrollRef.current?.scrollTo({ top: 0 });
    window.setTimeout(() => {
      focusFirst(rootRef.current?.querySelector<HTMLElement>(FIRST_FOCUS));
    }, 0);
  }, []);

  // a match's play button in a bracket or a schedule: its replay, and Back comes back to that place
  const playedFrom = useRef<{ view: TourView; top: number } | null>(null);
  const play = useCallback(
    (m: Match) => {
      if (view.kind !== "event") return;
      const from = { view, top: scrollRef.current?.scrollTop ?? 0 };
      go({ kind: "replay", slug: view.slug, matchId: m.id, rec: -1, round: 0 });
      playedFrom.current = from;
    },
    [view, go]
  );

  // the address follows the view shown
  useEffect(() => {
    if (open) onView?.(view);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [open, view]);

  const back = useCallback(() => {
    if (sheet) closeSheet();
    else if (view.kind === "replay") {
      const from = playedFrom.current;
      if (from?.view.kind === "event" && from.view.slug === view.slug) {
        go(from.view);
        // where the match was pressed, not the page's top
        window.setTimeout(() => scrollRef.current?.scrollTo({ top: from.top }), 0);
      } else go({ kind: "match", slug: view.slug, matchId: view.matchId });
    }
    else if (view.kind === "match") go({ kind: "event", slug: view.slug, tab: events[view.slug]?.stages.find((s) => s.matches.some((m) => m.id === view.matchId))?.id ?? "overview" });
    else if (view.kind === "team") go({ kind: "archive" });
    else if (view.kind !== "hub") go({ kind: "hub" });
    else onBack();
  }, [sheet, view, go, closeSheet, onBack, events]);

  // the first focus once the page shows: its main act
  useEffect(() => {
    if (!open) return;
    const timer = window.setTimeout(() => {
      if (rootRef.current?.contains(document.activeElement)) return;
      const root = rootRef.current;
      if (view.kind === "replay") return; // the viewer takes its own (PLAY)
      focusFirst(root?.querySelector<HTMLElement>(FIRST_FOCUS) ?? root?.querySelector<HTMLElement>(".tn-tab.is-on"));
    }, 120);
    return () => window.clearTimeout(timer);
  }, [open, list, view]);

  useImperativeHandle(
    ref,
    () => ({
      key(e: KeyboardEvent) {
        // the replay viewer's keys (Esc goes back to the match from there too)
        if (view.kind === "replay" && !sheet && replayRef.current?.key(e)) return true;
        if (view.kind === "replay" && e.key !== "Escape") return false;
        if (e.key === "Escape") {
          e.preventDefault();
          back();
          return true;
        }
        if (isTextField(e.target)) return false;
        const along = e.key === "ArrowDown" || e.key === "ArrowRight";
        if (along || e.key === "ArrowUp" || e.key === "ArrowLeft") {
          e.preventDefault();
          moveFocus(!along, sheet ? document.getElementById("tn-sheet") : rootRef.current);
          return true;
        }
        return false;
      },
      region: () => (sheet ? document.getElementById("tn-sheet") : null),
      show: go
    }),
    [back, sheet, go, view]
  );

  const event = slug ? events[slug] ?? null : null;
  const myTeam = event && myTeamFor?.slug === event.slug ? myTeamFor.team : null;
  const act = useActs(source, event, slug ? () => readEvent(slug) : () => {});
  // WATCH LIVE on this event's live matches, my own too (GO TO MATCH stays its main act: `mine`)
  const watch = useCallback(
    (m: Match) => {
      if (!event || !onWatch) return;
      onWatch(event.slug, m.id, t("tour.watch.sub", { event: event.name, a: m.a?.name ?? "?", b: m.b?.name ?? "?" }));
    },
    [event, onWatch]
  );
  const canWatch = (m: Match) => !!onWatch && watchable(m);
  const myMatch = (m: Match) => event?.me?.matchId === m.id && event.me.canJoin === true;

  // a 1v1 event's sides are players: their pictures stand where a team's mark is
  const faces = useMemo(() => facesOf(event), [event]);

  let body: ReactNode;
  if (view.kind === "claim") body = <ClaimView token={view.token} source={source} now={now} guest={player.guest} onSave={onSave} onSignIn={onSignIn ?? onSave} onEvent={(s) => go({ kind: "event", slug: s, tab: "overview" })} />;
  else if (listFailed && !list && view.kind === "hub") body = <Unavailable onRetry={readList} why={why} />;
  else if (view.kind === "archive") body = <Archive source={source} open={open} go={go} />;
  else if (view.kind === "team") body = <TeamPageView slug={view.slug} source={source} guest={player.guest} go={go} onAccount={onSave} />;
  else if (view.kind === "hub" && list && !list.featured) body = <Empty onBack={onBack} />;
  else if (!event) body = slug && failed[slug] ? <Unavailable onRetry={() => readEvent(slug)} why={why} /> : <Loading />;
  else if (view.kind === "hub") body = <Hub e={event} list={list} now={now} act={act} openSheet={openSheet} go={go} source={source} open={open} />;
  else if (view.kind === "match") body = <MatchView e={event} matchId={view.matchId} source={source} go={go} />;
  else if (view.kind === "replay") body = null;
  else
    body = (
      <EventView
        e={event}
        tab={view.tab}
        now={now}
        act={act}
        myTeam={myTeam}
        source={source}
        openSheet={openSheet}
        setTab={(tab) => setView({ kind: "event", slug: event.slug, tab })}
        go={go}
      />
    );

  return (
    <div className={"tn" + (sheet ? " has-sheet" : "") + (view.kind === "replay" ? " is-replay" : "")} id="tournaments" data-view={view.kind} data-solo={isSolo(event) ? "" : undefined} ref={rootRef}>
      <WatchLive.Provider value={onWatch && event ? { watch, can: canWatch, mine: myMatch } : null}>
      <PlayReplay.Provider value={view.kind === "event" ? play : null}>
      <Faces.Provider value={faces}>
        {/* the page scrolls under its band; a sheet stands still over it */}
        <div className="tn-scroll" ref={scrollRef}>
          <TopBar onHome={onBack} onBack={back} />
          <div className="tn-page" aria-hidden={sheet ? true : undefined}>
            {top && <div className="tn-ym">{top}</div>}
            {body}
            {/* the organizers' way in, for an account that organizes events only: /tournaments/admin on the site goes to their
                own site (the platform's Caddyfile). The desktop client opens it in the player's browser: inside the client the
                path was the page's own, read as an event called "admin" ("The tournaments can't be read right now.") */}
            {!EMBED && player.organizer && (
              <p className="tn-foot">
                <a href={onDesktop() ? pageSiteUrl() + "/tournaments/admin" : pageRoot() + "tournaments/admin"} target={onDesktop() ? "_blank" : undefined} rel={onDesktop() ? "noopener" : undefined}>
                  {t("tour.foot.organisers")}
                </a>
              </p>
            )}
          </div>
        </div>
      </Faces.Provider>
      </PlayReplay.Provider>
      </WatchLive.Provider>
      {view.kind === "replay" && event && <Replay key={view.matchId} e={event} matchId={view.matchId} rec={view.rec} at={view.at} source={source} engine={engine} graphics={graphics} go={go} onBack={back} handle={replayRef} clip={clipHost} />}
      {view.kind === "replay" && !event && (
        <div className="rv-wait is-page" role="status">
          {slug && failed[slug] ? t("tour.unavailable") : t("tour.loading")}
        </div>
      )}
      {/* EDIT TEAM waits for the captain's team: without it the sheet would be an empty sign-up */}
      {sheet && event && (sheet.kind === "register" || (sheet.kind === "edit" && myTeam)) && (
        <RegisterSheet
          e={event}
          player={player}
          source={source}
          edit={sheet.kind === "edit" ? myTeam : null}

          onClose={closeSheet}
          onDone={() => readEvent(event.slug)}
          onSave={onSave}
        />
      )}
      {sheet && event && sheet.kind === "signup" && isSoloEvent(event) && <SoloSignUpSheet e={event} player={player} source={source} onClose={closeSheet} onDone={() => readEvent(event.slug)} />}
      {sheet && event && sheet.kind === "signup" && !isSoloEvent(event) && <SignUpSheet e={event} player={player} source={source} onClose={closeSheet} onDone={() => readEvent(event.slug)} />}
      {sheet && event && sheet.kind === "agent" && <AgentSheet e={event} player={player} source={source} onClose={closeSheet} onDone={() => readEvent(event.slug)} />}
      {sheet && event && sheet.kind === "change" && event.me?.teamId && <ChangeSheet e={event} teamId={event.me.teamId} source={source} onClose={closeSheet} />}
      {sheet && event && sheet.kind === "add" && event.me?.teamId && <AddPlayerSheet e={event} teamId={event.me.teamId} source={source} onClose={closeSheet} onDone={() => readEvent(event.slug)} />}
    </div>
  );
});

// ---- the top band ------------------------------------------------------------------------------

// the band at the top: BACK where the Server Browser keeps it, the wordmark beside it (its press goes home). No
// lane tabs: the other screens have none, so this one has none either
function TopBar({ onHome, onBack }: { onHome(): void; onBack(): void }) {
  return (
    <header className="tn-top">
      <button className="tn-home" type="button" aria-label={t("connect.browser.home")} tabIndex={-1} onClick={onHome} />
      <button className="tn-back" type="button" aria-keyshortcuts="Escape" onClick={onBack}>
        <Icon name="arrow-left" className="tn-back-icon" />
        {t("connect.browser.back")}
      </button>
    </header>
  );
}

function Loading() {
  return (
    <div className="tn-wait" role="status">
      <span className="tn-say">{t("tour.loading")}</span>
    </div>
  );
}

function Unavailable({ onRetry, why }: { onRetry(): void; why?: string | null }) {
  const offline = useOffline();
  return (
    <div className="tn-wait">
      <p className="tn-fail" role="alert">
        {offline ? t("home.offline.line") : t("tour.unavailable")}
      </p>
      {why && <p className="tn-hint">{why}</p>}
      <button type="button" className="tn-btn is-line" onClick={onRetry}>
        {t("connect.boards.retry")}
      </button>
    </div>
  );
}

function Empty({ onBack }: { onBack(): void }) {
  return (
    <section className="tn-empty">
      <p className="tn-kicker">
        <span className="tn-rule" aria-hidden="true" />
        <span className="tn-kicker-text">{t("home.mode.tournaments")}</span>
      </p>
      <h2 className="tn-empty-h">{t("tour.empty.title")}</h2>
      <p className="tn-say">{t("tour.empty.say")}</p>
      <div className="tn-acts">
        <button type="button" className="tn-btn is-line" onClick={onBack}>
          <Icon name="arrow-left" className="tn-btn-icon" />
          {t("connect.browser.home")}
        </button>
      </div>
    </section>
  );
}

// ---- the acts (one place for every press that changes something) ---------------------------------

interface Acts {
  busy: string | null; // the act under way
  error: { act: string; code: string } | null;
  run(name: string, job: () => Promise<void>): void;
  checkIn(teamId: string): void;
  agentCheckIn(): void;
  answer(inviteId: string, accept: boolean): void;
  invite(teamId: string, freeAgentId: string): void;
  invited: ReadonlySet<string>;
  release(teamId: string, entryId: string): void; // the captain's RELEASE of a teammate's claimed name
  manager(teamId: string, entryId: string, on: boolean): void; // MAKE MANAGER, or REMOVE MANAGER
  confirmAdded(teamId: string): void; // a player the captain added: OK
  leave(teamId: string): void; // ... or LEAVE TEAM
  // a players event
  withdraw(): void;
  signupCheckIn(): void;
  claimSignup(id: string): void;
  cancelClaim(id: string): void;
  pick(n: number, signupId: string): void;
}

function useActs(source: TourSource, e: TournamentDetail | null, reread: () => void): Acts {
  const [busy, setBusy] = useState<string | null>(null);
  const [error, setError] = useState<Acts["error"]>(null);
  const [invited, setInvited] = useState<Set<string>>(new Set());
  const run = (name: string, job: () => Promise<void>) => {
    if (busy) return;
    setBusy(name);
    setError(null);
    job().then(
      () => {
        setBusy(null);
        reread();
      },
      (err) => {
        setBusy(null);
        setError({ act: name, code: tourErrorOf(err) });
      }
    );
  };
  const slug = e?.slug ?? "";
  return {
    busy,
    error,
    run,
    checkIn: (teamId) => run("checkin", () => source.checkIn(slug, teamId)),
    agentCheckIn: () => run("checkin", () => source.agentCheckIn(slug)),
    answer: (id, accept) => run("invite-" + id, () => source.answer(slug, id, accept)),
    invite: (teamId, id) =>
      run("invite-" + id, async () => {
        await source.invite(slug, teamId, id);
        setInvited((s) => new Set(s).add(id));
      }),
    invited,
    release: (teamId, id) => run("release-" + id, () => source.releaseClaim(slug, teamId, id)),
    manager: (teamId, id, on) => run("manager-" + id, () => source.setManager(slug, teamId, id, on)),
    confirmAdded: (teamId) => run("added", () => source.confirmAdded(slug, teamId)),
    leave: (teamId) => run("added", () => source.leaveTeam(slug, teamId)),
    withdraw: () => run("withdraw", () => source.withdraw(slug)),
    signupCheckIn: () => run("checkin", () => source.signupCheckIn(slug, true)),
    claimSignup: (id) => run("claim-signup", () => source.claimSignup(slug, id)),
    cancelClaim: (id) => run("claim-signup", () => source.cancelClaim(slug, id)),
    pick: (n, id) => run("pick", () => source.pick(slug, n, id))
  };
}

function ActError({ act, acts }: { act: string; acts: Acts }) {
  if (acts.error?.act !== act) return null;
  return (
    <p className="tn-err" role="alert">
      {errorWords(acts.error.code)}
    </p>
  );
}

// ---- the hero's acts by state ------------------------------------------------------------------

// a free agent's Fortress roles joined, or "Any" for none
const rolesText = (roles: FortRole[]) => (roles.length ? roles.map((r) => t(`tour.role.${r}`)).join(", ") : t("tour.role.any"));

const stageTab = (e: TournamentDetail, kind: "round_robin" | "bracket") => e.stages.find((s) => s.kind === kind)?.id ?? "teams";

// A hero act that opens a tab (VIEW FULL BRACKET, VIEW SCHEDULE, VIEW MATCHES, RESULTS, VIEW TEAM) brings the tabs up under the
// band: the tab's content starts under the hero, below the screen's foot at 1280x720, and the press seemed to do nothing.
// The event page reads the request once, after the tab shows
let revealTab = false;
function revealing(open: (tab: Tab) => void): (tab: Tab) => void {
  return (tab) => {
    revealTab = true;
    open(tab);
  };
}

// the tab VIEW FULL BRACKET opens: the live stage, else the first not done, else the final
function bracketTab(e: TournamentDetail): Tab {
  const live = e.stages.find((s) => s.state === "live");
  if (live) return live.id;
  if (e.state === "finished") return stageTab(e, "bracket");
  const rr = roundRobinOf(e);
  return rr && rr.matches.length ? rr.id : e.stages.length ? stageTab(e, "bracket") : "teams";
}

function myTeamOf(e: TournamentDetail): Team | null {
  return e.me?.teamId ? e.teams.find((x) => x.id === e.me!.teamId) ?? null : null;
}

interface HeroActsProps {
  e: TournamentDetail;
  acts: Acts;
  openSheet(s: SheetKind): void;
  onTab(tab: Tab): void;
  canEdit: boolean;
}

// The match a live event's hero shows: the visitor's own team's, else a final or playoff, else the first one live.
function liveFeature(e: TournamentDetail): { match: Match; label: string; more: number } | null {
  if (e.state !== "live") return null;
  const all = e.stages.flatMap((s) => s.matches);
  // live, else ready (the room open before its first game: WATCH LIVE takes it too)
  const on = all.filter((m) => m.state === "live" && m.a && m.b);
  const live = on.length ? on : all.filter((m) => m.state === "ready" && m.a && m.b);
  if (!live.length) return null;
  const mine = e.me?.teamId;
  // a 1v1 player's own match leads from the moment its room is ready
  const own = mine && isSolo(e) ? all.find((x) => (x.state === "ready" || x.state === "live") && x.a && x.b && sideIn(x, mine)) : undefined;
  // a 1v1 bracket, my next opponent not known yet: the match that decides it
  const next = mine && isSolo(e) ? all.find((x) => x.state === "scheduled" && sideIn(x, mine)) : undefined;
  const decides = next && !(next.a && next.b) ? feederOf(e, next, next.a ? "b" : "a") : null;
  const m = own ?? live.find((x) => !!mine && (x.a?.id === mine || x.b?.id === mine)) ?? live.find((x) => x.id === decides?.id) ?? live.find((x) => e.stages.find((s) => s.id === x.stageId)?.kind === "bracket") ?? live[0];
  const stage = e.stages.find((s) => s.id === m.stageId);
  const label = matchWord(m, stage);
  return { match: m, label, more: live.filter((x) => x !== m).length };
}

// a live event's acts: WATCH LIVE on the hero's match where the page can (then the screen's solid act), and the matches
function LiveActs({ m, more, onMatches }: { m: Match; more: number; onMatches(): void }) {
  const w = useContext(WatchLive);
  const can = !!w && w.can(m);
  // my own match: GO TO MATCH ("Your match", above) is the screen's solid act
  const mine = !!w && w.mine(m);
  return (
    <>
      <WatchButton m={m} solid={!mine} full />
      <button type="button" className={"tn-btn " + (can ? "is-line" : "is-solid")} onClick={onMatches}>
        <Icon name="list" className="tn-btn-icon" />
        {t("tour.act.viewMatches")}
        {more > 0 && <span className="tn-btn-more">{t("tour.hub.moreLive", { n: more })}</span>}
      </button>
    </>
  );
}

function heroActs({ e, acts, openSheet, onTab, canEdit }: HeroActsProps): { acts: ReactNode; status: ReactNode; due: boolean; live: ReturnType<typeof liveFeature> } {
  if (isSoloEvent(e)) return soloHeroActs({ e, acts, openSheet, onTab, canEdit });
  // a players event until its draft is done: sign up, check in, the draft; then the Ladle's acts
  if (isPlayersEvent(e) && (e.draft?.state !== "done" || !e.stages.length) && e.state !== "live" && e.state !== "finished" && e.state !== "cancelled") return playersHeroActs({ e, acts, openSheet, onTab, canEdit });
  const me: Me | null = e.me;
  const team = myTeamOf(e);
  const live = liveFeature(e);
  let due = false;
  const captain = managesTeam(me) && team;
  const agent = !team && !!me?.freeAgentId;
  const full = e.teamCount >= e.maxTeams;
  const solid = (label: string, icon: "users" | "user" | "check" | "list" | "trophy", onClick: () => void, busy?: string) => (
    <button type="button" className="tn-btn is-solid" disabled={!!busy && acts.busy === busy} onClick={onClick}>
      <Icon name={icon} className="tn-btn-icon" />
      {busy && acts.busy === busy ? t("tour.act.wait") : label}
    </button>
  );
  const line = (label: string, icon: "user" | "users" | "list", onClick: () => void) => (
    <button type="button" className="tn-btn is-line" onClick={onClick}>
      <Icon name={icon} className="tn-btn-icon" />
      {label}
    </button>
  );
  const bracket = (
    <>
      <span className="tn-acts-sep" aria-hidden="true" />
      <button type="button" className="tn-text-btn" onClick={() => onTab(bracketTab(e))}>
        {t("tour.act.bracket")}
        <Icon name="external" className="tn-text-icon" />
      </button>
    </>
  );
  let main: ReactNode = null;
  let status: ReactNode = null;
  switch (e.state) {
    case "registration":
    case "registration_closed":
      if (captain) {
        main = canEdit ? solid(t("tour.act.editTeam"), "users", () => openSheet({ kind: "edit" })) : line(t("tour.act.viewTeam"), "users", () => onTab("teams"));
        status = me?.role === "manager" ? t("tour.me.manager", { team: team.name }) : t("tour.me.captain", { team: team.name });
      } else if (team) status = t("tour.me.player", { team: team.name });
      else if (agent) status = t("tour.me.agent");
      else if (e.state === "registration")
        main = (
          <>
            {solid(full ? t("tour.act.signUpWaiting") : t("tour.act.signUp"), "users", () => openSheet({ kind: "register" }))}
            {line(t("tour.act.joinAgent"), "user", () => openSheet({ kind: "agent" }))}
          </>
        );
      break;
    case "check_in":
      if (captain && !team.checkedIn) {
        main = solid(t("tour.act.checkIn"), "check", () => acts.checkIn(team.id), "checkin");
        status = t("tour.me.checkInSay");
        due = true;
      } else if (team) status = team.checkedIn ? t("tour.me.checkedIn") : t("tour.me.notCheckedIn");
      else if (agent) {
        if (!me!.freeAgentCheckedIn) main = solid(t("tour.act.checkIn"), "check", acts.agentCheckIn, "checkin");
        due = !me!.freeAgentCheckedIn;
        status = me!.freeAgentCheckedIn ? t("tour.me.agentCheckedIn") : t("tour.me.agentCheckInSay");
      } else {
        // sign-up stays open in check-in: a team that signs up now is checked in at once;
        // a free agent signs up, then checks in
        main = (
          <>
            {solid(full ? t("tour.act.signUpWaiting") : t("tour.act.signUp"), "users", () => openSheet({ kind: "register" }))}
            {line(t("tour.act.joinAgent"), "user", () => openSheet({ kind: "agent" }))}
          </>
        );
        status = t("tour.me.lateSignUp");
      }
      break;
    case "ready":
      if (team) status = team.checkedIn ? t("tour.me.checkedIn") : t("tour.me.lateCheckIn");
      else if (!agent) status = t("tour.me.teamLink");
      main = line(t("tour.act.viewSchedule"), "list", () => onTab(bracketTab(e)));
      break;
    case "live":
      main = live ? <LiveActs m={live.match} more={live.more} onMatches={() => onTab(live.match.stageId)} /> : solid(t("tour.act.viewMatches"), "list", () => onTab(bracketTab(e)));
      if (team) status = t("tour.me.player", { team: team.name });
      else if (!agent) status = t("tour.me.teamLink");
      break;
    case "finished":
      main = solid(t("tour.act.results"), "trophy", () => onTab(stageTab(e, "bracket")));
      break;
    case "cancelled":
      status = t("tour.me.cancelled");
      break;
  }
  // a desktop-only event in a browser: where it is played, and the client's download after the acts
  const barred = browserBarred(e) && e.state !== "finished" && e.state !== "cancelled";
  if (barred) status = status ? (
    <>
      {status} {t("tour.desktop.say")}
    </>
  ) : (
    t("tour.desktop.say")
  );
  return {
    acts: (
      <>
        {main}
        {barred && <DownloadDesktop />}
        {e.state !== "finished" && e.state !== "cancelled" && !live && bracket}
        <ActError act="checkin" acts={acts} />
      </>
    ),
    status,
    due,
    live
  };
}

// A 1v1 event's hero acts: SIGN UP (as sub n, when the places are taken), CHECK IN, WATCH LIVE, RESULTS, and
// the bracket beside each. My own match is "Your match", over the hero: GO TO MATCH is there
function soloHeroActs({ e, acts, openSheet, onTab }: HeroActsProps): ReturnType<typeof heroActs> {
  const mine = e.me?.signupId ? e.signups?.find((s) => s.id === e.me!.signupId) ?? null : null;
  const live = liveFeature(e);
  const drawn = !!bracketStage(e);
  const due = e.state === "check_in" && !!mine && !mine.checkedIn;
  let main: ReactNode = null;
  if (e.state === "finished")
    main = (
      <button type="button" className="tn-btn is-solid" onClick={() => onTab("bracket")}>
        <Icon name="trophy" className="tn-btn-icon" />
        {t("tour.act.results")}
      </button>
    );
  else if (live) main = <LiveActs m={live.match} more={live.more} onMatches={() => onTab("bracket")} />;
  else if (due)
    main = (
      <button type="button" className="tn-btn is-solid" disabled={acts.busy === "checkin"} onClick={acts.signupCheckIn}>
        <Icon name="check" className="tn-btn-icon" />
        {acts.busy === "checkin" ? t("tour.act.wait") : t("tour.act.checkIn")}
      </button>
    );
  else if (!mine && !drawn && soloOpen(e)) {
    const sub = nextPlace(e).sub;
    main = (
      <button type="button" className="tn-btn is-solid" onClick={() => openSheet({ kind: "signup" })}>
        <Icon name="user" className="tn-btn-icon" />
        {sub ? t("s1.act.signUpSub", { n: sub }) : t("f4a.act.signUp")}
      </button>
    );
  }
  const barred = browserBarred(e) && e.state !== "finished" && e.state !== "cancelled";
  const status = soloStatus(e);
  return {
    acts: (
      <>
        {main}
        {barred && <DownloadDesktop />}
        {e.state !== "finished" && e.state !== "cancelled" && !live && (
          <>
            {main && <span className="tn-acts-sep" aria-hidden="true" />}
            <button type="button" className="tn-text-btn" onClick={() => onTab(drawn ? "bracket" : "players")}>
              {drawn ? t("s1.act.bracket") : t("f4a.act.viewPlayers")}
              <Icon name="arrow-right" className="tn-text-icon" />
            </button>
          </>
        )}
        <ActError act="checkin" acts={acts} />
      </>
    ),
    status: barred ? (
      <>
        {status} {t("tour.desktop.say")}
      </>
    ) : (
      status
    ),
    due,
    live
  };
}

// A players event's hero acts, from sign-up to the end of the draft. Sign-up: SIGN UP, else where I stand
// (number n, in or on the reserve). Check-in: CHECK IN. After check-in: who plays. The draft: MAKE YOUR PICK for the
// captain on the clock, else WATCH THE DRAFT.
function playersHeroActs({ e, acts, openSheet, onTab }: HeroActsProps): ReturnType<typeof heroActs> {
  const me = e.me;
  const mine = me?.signupId ? e.signups?.find((s) => s.id === me.signupId) ?? null : null;
  const d = e.draft ?? null;
  let due = false;
  let main: ReactNode = null;
  let status: ReactNode = null;
  const solid = (label: string, icon: "users" | "user" | "check" | "list", onClick: () => void, busy?: string) => (
    <button type="button" className="tn-btn is-solid" disabled={!!busy && acts.busy === busy} onClick={onClick}>
      <Icon name={icon} className="tn-btn-icon" />
      {busy && acts.busy === busy ? t("tour.act.wait") : label}
    </button>
  );
  const players = (
    <>
      <span className="tn-acts-sep" aria-hidden="true" />
      <button type="button" className="tn-text-btn" onClick={() => onTab("players")}>
        {t("f4a.act.viewPlayers")}
        <Icon name="arrow-right" className="tn-text-icon" />
      </button>
    </>
  );
  // SIGN UP; with a pasted name that may be mine (THAT'S ME under the hero), only a text act: one primary act a screen
  const signUp = me?.claimable?.length ? (
    <button type="button" className="tn-text-btn" onClick={() => openSheet({ kind: "signup" })}>
      {t("f4a.act.signUpNew")}
      <Icon name="arrow-right" className="tn-text-icon" />
    </button>
  ) : (
    solid(t("f4a.act.signUp"), "user", () => openSheet({ kind: "signup" }))
  );
  const where = mine ? (mine.status === "in" ? t("f4a.me.in", { n: mine.position }) : t("f4a.me.reserve", { n: mine.position })) : null;
  if (d && d.state === "done") {
    // the teams are made; the schedule is not (the Ladle's acts take over once it is)
    const team = me?.draftTeamId ? e.teams.find((x) => x.id === me.draftTeamId) ?? null : null;
    main = (
      <button type="button" className="tn-btn is-line" onClick={() => onTab("teams")}>
        <Icon name="users" className="tn-btn-icon" />
        {t("tour.act.viewTeams")}
      </button>
    );
    status = team ? t("f4a.me.playFor", { team: team.name }) : mine && mine.status !== "in" ? t("f4a.me.reserveDraft") : t("f4a.me.draftDone");
  } else if (d) {
    const until = picksUntilMine(e);
    const team = me?.draftTeamId ? e.teams.find((x) => x.id === me.draftTeamId) ?? null : null;
    if (myPickNow(e)) {
      main = solid(t("f4a.act.makePick"), "check", () => onTab("draft"));
      status = t("f4a.me.pickNow");
      due = true;
    } else {
      main = solid(t("f4a.act.watchDraft"), "list", () => onTab("draft"));
      if (me?.draftCaptain) status = until !== null && until > 0 ? t("f4a.me.captainUntil", { n: until }) : t("f4a.me.captain");
      else if (team) status = t("f4a.me.picked", { team: team.name });
      else if (mine && mine.status === "in") status = t("f4a.me.inPool");
      else if (mine) status = t("f4a.me.reserveDraft");
    }
    if (d.state === "paused") status = t("f4a.bar.pausedSay");
  } else
    switch (e.state) {
      case "registration":
        if (mine) status = where;
        else main = signUp;
        break;
      case "registration_closed":
        status = where ?? t("f4a.me.closed");
        break;
      case "check_in":
        if (mine && !mine.checkedIn) {
          main = solid(t("tour.act.checkIn"), "check", acts.signupCheckIn, "checkin");
          status = t("f4a.me.checkInSay", { n: mine.position });
          due = true;
        } else if (mine) status = t("f4a.me.checkedInAt", { n: mine.position });
        else {
          main = signUp;
          status = t("f4a.me.lateSignUp");
        }
        break;
      case "ready":
        if (mine) status = !mine.checkedIn ? t("f4a.me.missed") : mine.status === "in" ? (mine.captain ? t("f4a.me.readyCaptain") : t("f4a.me.ready")) : t("f4a.me.readyReserve");
        else status = t("f4a.me.draftSoon");
        break;
    }
  // my THAT'S ME on a pasted name waits for the organizer: no second sign-up meanwhile
  const ask = !mine && !me?.draftTeamId ? me?.claimRequest ?? null : null;
  if (ask) {
    status = t("f4a.ask.heroSay", { n: ask.position, name: ask.name });
    if (!d) {
      main = null;
      due = false;
    }
  }
  const barred = browserBarred(e);
  if (barred) status = status ? (
    <>
      {status} {t("tour.desktop.say")}
    </>
  ) : (
    t("tour.desktop.say")
  );
  return {
    acts: (
      <>
        {main}
        {barred && <DownloadDesktop />}
        {players}
        <ActError act="checkin" acts={acts} />
      </>
    ),
    status,
    due,
    live: null
  };
}

// a players event's draft under way: the hero says so in place of check-in, with the pick on the clock
function draftHero(e: TournamentDetail): { live: boolean; line: string } | null {
  const d = e.draft;
  if (!isPlayersEvent(e) || !d || d.state === "done" || e.state === "live" || e.state === "finished" || e.state === "cancelled") return null;
  return { live: d.state === "live", line: t("f4a.hero.pick", { n: nextPick(d)?.n ?? picksMade(d), total: d.picks.length }) };
}

// a free agent's invites, under the hero: JOIN or NO THANKS
// the organiser's announcement (round 6), under the hero on the event page and the hub's event
function Announced({ e }: { e: TournamentDetail }) {
  const a = announcementOf(e);
  return a ? <AnnounceBand a={a} /> : null;
}

function Invites({ e, acts }: { e: TournamentDetail; acts: Acts }) {
  const list = e.me?.invites ?? [];
  if (!list.length) return null;
  return (
    <section className="tn-invites" aria-label={t("tour.invite.title")}>
      {list.map((inv) => {
        const team = e.teams.find((x) => x.id === inv.teamId) ?? null;
        const busy = acts.busy === "invite-" + inv.id;
        return (
          <div key={inv.id} className="tn-invite">
            <TeamMark team={team} size="m" />
            <p className="tn-invite-say">
              <span className="tn-invite-h">{t("tour.invite.from", { team: inv.teamName })}</span>
              <span className="tn-invite-sub">{t("tour.invite.until", { time: localDate(inv.expiresAt, false) + " " + zonedTime(inv.expiresAt) })}</span>
            </p>
            <button type="button" className="tn-btn is-solid is-small" disabled={busy} onClick={() => acts.answer(inv.id, true)}>
              {t("tour.invite.join")}
            </button>
            <button type="button" className="tn-btn is-line is-small" disabled={busy} onClick={() => acts.answer(inv.id, false)}>
              {t("tour.invite.no")}
            </button>
            <ActError act={"invite-" + inv.id} acts={acts} />
          </div>
        );
      })}
    </section>
  );
}

// a player the captain added (returning players): who added me and to which team, OK or LEAVE
// TEAM. LEAVE TEAM asks once more: the claim and my account go from the entry (the name stays for the captain)
function AddedNotice({ e, acts }: { e: TournamentDetail; acts: Acts }) {
  const [leaving, setLeaving] = useState(false);
  const me = e.me;
  if (!me?.addedByCaptain || !me.teamId) return null;
  const teamId = me.teamId;
  const team = e.teams.find((x) => x.id === teamId) ?? null;
  const teamName = team?.name ?? "";
  const mine = team?.roster.find((r) => r.id === me.rosterEntryId)?.name ?? null;
  const busy = acts.busy === "added";
  return (
    <section className="tn-invites" aria-label={t("tour.added.label")}>
      <div className={"tn-invite tn-added" + (leaving ? " is-leaving" : "")} role={leaving ? "alertdialog" : undefined} aria-labelledby="tn-added-h" aria-describedby="tn-added-sub">
        <TeamMark team={team} size="m" />
        <p className="tn-invite-say">
          <span className="tn-invite-h" id="tn-added-h">
            {leaving ? t("tour.added.leaveAsk", { team: teamName }) : team?.captainName ? t("tour.added.title", { captain: team.captainName, team: teamName }) : t("tour.added.titleNoCaptain", { team: teamName })}
          </span>
          <span className="tn-invite-sub" id="tn-added-sub">
            {leaving ? t("tour.added.leaveSay") : mine ? t("tour.added.say", { name: mine }) : t("tour.added.sayNoName")}
          </span>
        </p>
        {leaving ? (
          <>
            <button type="button" className="tn-btn is-solid is-small is-danger" disabled={busy} autoFocus onClick={() => acts.leave(teamId)}>
              {busy ? t("tour.act.wait") : t("tour.added.leaveYes")}
            </button>
            <button type="button" className="tn-btn is-line is-small" disabled={busy} onClick={() => setLeaving(false)}>
              {t("tour.added.stay")}
            </button>
          </>
        ) : (
          <>
            <button type="button" className="tn-btn is-solid is-small" disabled={busy} onClick={() => acts.confirmAdded(teamId)}>
              {busy ? t("tour.act.wait") : t("tour.added.ok")}
            </button>
            <button type="button" className="tn-btn is-line is-small" disabled={busy} onClick={() => setLeaving(true)}>
              {t("tour.added.leave")}
            </button>
          </>
        )}
        <ActError act="added" acts={acts} />
      </div>
    </section>
  );
}

// ---- the hub -----------------------------------------------------------------------------------

interface HubProps {
  e: TournamentDetail;
  list: TournamentList | null;
  now: number;
  act: Acts;
  openSheet(s: SheetKind): void;
  go(v: TourView): void;
  source: TourSource;
  open: boolean;
}

function Hub({ e, list, now, act, openSheet, go, source, open }: HubProps) {
  const toEvent = (slug: string, tab: Tab = "overview") => go({ kind: "event", slug, tab });
  const hero = heroActs({ e, acts: act, openSheet: (s) => (go({ kind: "event", slug: e.slug, tab: "overview" }), window.setTimeout(() => openSheet(s), 0)), onTab: revealing((tab) => toEvent(e.slug, tab)), canEdit: true });
  // the next event of the other kind (a Ladle beside a 1v1 event, and the other way round) has a card of its own
  const other = [...(list?.live ?? []), ...(list?.upcoming ?? [])].find((x) => x.slug !== e.slug && isSoloEvent(x) !== isSolo(e) && (isSoloEvent(x) || isSoloEvent(e))) ?? null;
  const upcoming = (list?.upcoming ?? []).filter((x) => x.slug !== e.slug && x.slug !== other?.slug);
  const past = (list?.past ?? []).find((x) => x.slug !== e.slug) ?? null;
  const teams = e.teams.filter((x) => !x.waiting).length;
  // a match on now: the LIVE NOW card carries the tag, the hero the word
  const matchLive = e.state === "live" && e.stages.some((s) => s.matches.some((m) => m.state === "live"));
  return (
    <>
      <Hero e={e} now={now} acts={hero.acts} status={hero.status} quietLive={matchLive} due={hero.due} draft={draftHero(e)} />
      <Announced e={e} />
      <Invites e={e} acts={act} />
      <AddedNotice e={e} acts={act} />
      <ClaimSignups e={e} busy={act.busy === "claim-signup"} onClaim={act.claimSignup} error={<ActError act="claim-signup" acts={act} />} />
      {other && <EventCard e={other} onOpen={() => toEvent(other.slug)} />}
      <div className="tn-below">
        {isSoloEvent(e) ? (
          <SoloHub e={e} onTab={(tab) => toEvent(e.slug, tab)} />
        ) : /* a players event before its schedule: the sign-ups as whole teams in place of the bracket */
        isPlayersEvent(e) && !e.stages.length ? (
          <section className="tn-sec tn-sec-bracket" aria-labelledby="tn-bracket-h">
            <h3 className="tn-h" id="tn-bracket-h">
              {t("f4a.cell.players")}
            </h3>
            <p className="tn-spaced">
              <span>{e.formatLine}</span>
              <span>{t("f4a.hub.signedUp", { n: e.signupCount ?? e.signups?.length ?? 0 })}</span>
            </p>
          </section>
        ) : (
        <section className="tn-sec tn-sec-bracket" aria-labelledby="tn-bracket-h">
          <h3 className="tn-h" id="tn-bracket-h">
            {t("tour.hub.bracket")}
          </h3>
          <p className="tn-spaced">
            <span>{e.formatLine}</span>
            <span>{t("tour.hub.teams", { n: teams })}</span>
          </p>
          <MiniBracket e={e} />
        </section>
        )}
        <aside className="tn-side">
          <LiveCard e={e} past={list?.past ?? []} go={go} />
          <section className="tn-upcoming" aria-labelledby="tn-upcoming-h">
            <h3 className="tn-h2" id="tn-upcoming-h">
              {t("tour.hub.upcoming")}
            </h3>
            {upcoming.length ? (
              <ul className="tn-rows">
                {upcoming.map((u) => (
                  <li key={u.slug}>
                    <button type="button" className="tn-row" onClick={() => toEvent(u.slug)}>
                      <span className="tn-thumb" style={{ backgroundImage: artCss(u, true) }} aria-hidden="true" />
                      <span className="tn-row-main">
                        <span className="tn-row-name">{u.name}</span>
                        <span className="tn-row-sub">{modeWord(u.mode)}</span>
                      </span>
                      <span className="tn-row-when">
                        <span>{localDate(u.startsAt, false)}</span>
                        <span className="tn-row-sub">{eventLate(u, now) ? t("tour.chip.late") : localTime(u.startsAt)}</span>
                      </span>
                    </button>
                  </li>
                ))}
              </ul>
            ) : (
              <p className="tn-say">{t("tour.hub.noUpcoming")}</p>
            )}
          </section>
          {/* the record of past events, where the eye looks for the other events: its way in at the foot of the hub
              was under the fold, and gone with no earlier event to list */}
          <p className="tn-side-more">
            <button type="button" className="tn-text-btn is-accent" onClick={() => go({ kind: "archive" })}>
              {t("hist.allPlain")}
              <Icon name="arrow-right" className="tn-text-icon" />
            </button>
          </p>
        </aside>
      </div>
      {past && (
        <Faces.Provider value={facesOf(past)}>
          <PastBand p={past} onOpen={() => toEvent(past.slug, isSolo(past) ? "bracket" : past.slug + "-final")} />
        </Faces.Provider>
      )}
      {/* the next lines of the record of past events, and the way to all of it */}
      <RecentRecord source={source} open={open} skip={[e.slug, past?.slug ?? null]} go={go} />
    </>
  );
}

// A 1v1 event on the hub: its last rounds once the bracket is drawn, else how many signed up and the way to the list
function SoloHub({ e, onTab }: { e: TournamentDetail; onTab(tab: Tab): void }) {
  const tree = bracketStage(e) ? bracketTree(e) : null;
  return (
    <section className="tn-sec tn-sec-bracket" aria-labelledby="tn-bracket-h">
      <h3 className="tn-h" id="tn-bracket-h">
        {tree ? t("s1.br.title") : t("f4a.cell.players")}
      </h3>
      <p className="tn-spaced">
        <span>{e.formatLine}</span>
        <span>{t("s1.hub.signedUp", { n: e.signupCount ?? e.signups?.length ?? 0, max: e.maxTeams })}</span>
      </p>
      {tree ? <SoloBracket tree={tree} mine={e.me?.teamId ?? null} champion={e.champion?.id ?? null} only="finals" /> : <SoloTop e={e} />}
      <button type="button" className="tn-text-btn" onClick={() => onTab(tree ? "bracket" : "players")}>
        {tree ? t("s1.act.bracket") : t("f4a.act.viewPlayers")}
        <Icon name="arrow-right" className="tn-text-icon" />
      </button>
    </section>
  );
}

// the hub's card for the other event under the hero: its art, name, day, how full it is, and its one act
function EventCard({ e, onOpen }: { e: TournamentSummary; onOpen(): void }) {
  const solo = isSoloEvent(e);
  return (
    <section className="s1-card" aria-labelledby="s1-card-h">
      <span className="s1-card-art" style={{ backgroundImage: artCss(e, true) }} aria-hidden="true" />
      <div className="s1-card-main">
        <h3 className="s1-card-name" id="s1-card-h">
          <EventName e={e} />
        </h3>
        <p className="tn-spaced s1-card-facts">
          <span>
            {localDate(e.startsAt, false)} {localTime(e.startsAt)}
          </span>
          <span>{e.formatLine}</span>
          <span>{solo ? t("s1.hub.signedUp", { n: e.signupCount ?? 0, max: e.maxTeams }) : t("tour.hub.teams", { n: e.teamCount })}</span>
        </p>
      </div>
      <StateChip state={e.state} startsAt={e.startsAt} quiet />
      <button type="button" className={"tn-btn is-line is-small"} onClick={onOpen}>
        {t("s1.hub.view")}
        <Icon name="arrow-right" className="tn-btn-icon" />
      </button>
    </section>
  );
}

// LIVE NOW: the featured event's live match; else the latest final (the replay viewer comes later)
function LiveCard({ e, past, go }: { e: TournamentDetail; past: TournamentSummary[]; go(v: TourView): void }) {
  const all = e.state === "live" ? e.stages.flatMap((s) => s.matches) : [];
  const playing = all.filter((m) => m.state === "live");
  // live, else a ready match with its room open (WATCH LIVE takes it)
  const live = playing.length ? playing : all.filter((m) => m.state === "ready" && m.a && m.b);
  if (live.length) {
    const m = live[0];
    const g = m.games[m.games.length - 1];
    const stage = e.stages.find((s) => s.id === m.stageId);
    return (
      <>
        <button type="button" className="tn-live-card is-live" onClick={() => go({ kind: "event", slug: e.slug, tab: m.stageId })}>
          <span className="tn-live-card-key">
            <LiveMark tag text={t("tour.hub.liveNow")} />
          </span>
          <span className="tn-live-card-slash" aria-hidden="true" />
          <span className="tn-live-card-main">
            <span className="tn-live-card-teams">
              {(["a", "b"] as const).map((s) => (
                <span key={s} className="tn-live-card-team">
                  <TeamMark team={s === "a" ? m.a : m.b} size="s" />
                  <span className="tn-live-card-name">{(s === "a" ? m.a : m.b)?.name}</span>
                  <span className="tn-live-card-score">{g ? num(s === "a" ? g.scoreA : g.scoreB) : ""}</span>
                </span>
              ))}
            </span>
            <span className="tn-live-card-sub">
              <span>{e.name}</span>
              <span>{matchWord(m, stage)}</span>
              {live.length > 1 && <span>{t("tour.hub.moreLive", { n: live.length - 1 })}</span>}
            </span>
          </span>
          <span className="tn-thumb is-card" style={{ backgroundImage: artCss(e, true) }} aria-hidden="true" />
        </button>
        <WatchButton m={m} wide />
      </>
    );
  }
  // a finished event's hero is its final already (the champion four times)
  if (e.state === "finished") return null;
  const last = past.find((p) => p.champion) ?? null;
  if (!last || !last.champion) return null;
  return (
    <button type="button" className="tn-live-card" onClick={() => go({ kind: "event", slug: last.slug, tab: last.slug + "-final" })}>
      <span className="tn-live-card-key">{t("tour.hub.latestFinal")}</span>
      <span className="tn-live-card-slash" aria-hidden="true" />
      <span className="tn-live-card-main">
        <span className="tn-live-card-h">{t("tour.hub.finalOf", { name: last.name })}</span>
        <span className="tn-live-card-sub">{t("tour.hub.won", { team: last.champion.name, score: last.finalScore ?? "" })}</span>
      </span>
      <span className="tn-thumb is-card" style={{ backgroundImage: artCss(last, true) }} aria-hidden="true" />
    </button>
  );
}

// the platform's final score ("2-1") as the page writes a score
function finalScoreText(score: string): string {
  const m = /^(\d+)-(\d+)$/.exec(score.trim());
  return m ? scoreText(Number(m[1]), Number(m[2])) : score;
}

function PastBand({ p, onOpen }: { p: TournamentSummary; onOpen(): void }) {
  return (
    <section className="tn-past" aria-labelledby="tn-past-h">
      <h3 className="tn-past-h" id="tn-past-h">
        {t("tour.hub.past")}
      </h3>
      <div className="tn-past-event">
        <span className="tn-thumb is-past" style={{ backgroundImage: artCss(p, true) }} aria-hidden="true" />
        <span className="tn-row-main">
          <span className="tn-past-name">{p.name}</span>
          <span className="tn-row-sub tn-past-sub">
            <span>{modeWord(p.mode)}</span>
            <span>{localDate(p.startsAt)}</span>
          </span>
        </span>
      </div>
      <span className="tn-past-sep" aria-hidden="true" />
      {p.champion && (
        <div className="tn-past-winner">
          <span className="tn-past-key">
            <Icon name="crown" className="tn-crown" />
            {t("tour.hub.winner")}
          </span>
          <span className="tn-past-team">
            <TeamMark team={p.champion} size="m" />
            <span>{p.champion.name}</span>
            {p.finalScore && <span className="tn-past-score">{finalScoreText(p.finalScore)}</span>}
          </span>
        </div>
      )}
      <span className="tn-past-sep" aria-hidden="true" />
      <button type="button" className="tn-text-btn is-accent" onClick={onOpen}>
        {t("tour.act.viewResults")}
        <Icon name="external" className="tn-text-icon" />
      </button>
    </section>
  );
}

// ---- the event page ----------------------------------------------------------------------------

interface EventProps {
  e: TournamentDetail;
  tab: Tab;
  now: number;
  act: Acts;
  myTeam: MyTeam | null;
  source: TourSource;
  openSheet(s: SheetKind): void;
  setTab(tab: Tab): void;
  go(v: TourView): void;
}

function EventView({ e, tab, now, act, myTeam, source, openSheet, setTab, go }: EventProps) {
  // a captain's EDIT TEAM waits until their team is read (else the sheet opens empty, as a sign-up)
  const canEdit = myTeam ? myTeam.canEdit : !managesTeam(e.me) && (e.state === "registration" || e.state === "registration_closed" || e.state === "check_in");
  // the tab shown already: the request is read at once
  const [again, setAgain] = useState(0);
  const hero = heroActs({ e, acts: act, openSheet, onTab: revealing((x) => (x === current || (x === "bracket" && stage && stage.id === bracketStage(e)?.id) ? setAgain((n) => n + 1) : setTab(x))), canEdit });
  const past = !!e.history; // an archive event: its own overview and teams, no rules
  // a live or paused draft takes over the page: a one-line header in place of the hero, and the
  // DRAFT cell opens once when the draft starts while the page is open (or on arrival); the other cells stay a press away
  const takeover = !past && !!draftHero(e);
  const tookOver = useRef<string | null>(null);
  useEffect(() => {
    if (!takeover || tookOver.current === e.slug) return;
    tookOver.current = e.slug;
    if (tab === "overview") setTab("draft");
  }, [takeover, e.slug, tab, setTab]);
  // a players event: PLAYERS and DRAFT after the overview; TEAMS once the draft made teams
  const solo = isSolo(e);
  const players = isPlayersEvent(e) && !past;
  const double = useMemo(() => doubleOf(e), [e]);
  const cells: { id: Tab; label: string; done?: boolean; live?: boolean }[] = [
    { id: "overview", label: t("tour.cell.overview") },
    // a 1v1 event: PLAYERS and BRACKET (a forecast until the draw); no teams, no draft
    ...(solo
      ? [{ id: players ? "players" : "teams", label: t("f4a.cell.players") }, ...(players && !bracketStage(e) ? [{ id: "bracket", label: t("s1.br.title") }] : [])]
      : players
      ? [
          { id: "players", label: t("f4a.cell.players") },
          { id: "draft", label: t("f4a.cell.draft"), done: e.draft?.state === "done", live: e.draft?.state === "live" },
          ...(e.teams.length ? [{ id: "teams", label: t("tour.cell.teams") }] : [])
        ]
      : [{ id: "teams", label: t("tour.cell.teams") }]),
    // a double elimination is one drawing under one tab, whatever stages it came in
    ...(double ? [{ id: "bracket", label: t("hist.stage.bracket"), live: e.stages.some((s) => double.stages.includes(s.id) && s.state === "live") }] : []),
    ...e.stages
      .filter((s) => !double?.stages.includes(s.id))
      .map((s) => ({ id: s.id, label: stageWord(s.name), done: s.state === "done" && !past, live: s.state === "live" })),
    ...(past && !e.rules ? [] : [{ id: "rules", label: t("tour.cell.rules") }])
  ];
  // "bracket" is a 1v1 event's bracket under any stage id
  const wanted = double ? (double.stages.includes(tab) ? "bracket" : tab) : tab === "bracket" && solo ? bracketStage(e)?.id ?? tab : tab;
  const current = cells.some((c) => c.id === wanted) ? wanted : "overview";
  const stage = e.stages.find((s) => s.id === current);
  // a 1v1 event's single elimination, as one tree (a losers bracket, or a final played twice, is not one: Knockout)
  const soloTree = solo && stage?.kind === "bracket" && !/loser/i.test(stage.name) ? treeOf(stage, e.bracket?.drawn ? e.bracket.size : null) : null;
  // a finished event's matches open their page (its replays); on match day too (the running score, WATCH LIVE)
  const finished = e.state === "finished";
  const openMatch = finished || e.state === "live" || e.state === "ready" ? (m: Match) => go({ kind: "match", slug: e.slug, matchId: m.id }) : undefined;
  const replays = replaySet(e);
  useEffect(() => {
    if (!revealTab) return;
    revealTab = false;
    const frame = requestAnimationFrame(() => {
      const still = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
      document.querySelector(".tn-cells")?.scrollIntoView({ block: "start", behavior: still ? "auto" : "smooth" });
    });
    // the focus on the tab, after the page's own first focus (go(), and the view's at 120 ms)
    const timer = window.setTimeout(() => document.getElementById("tn-tab-" + current)?.focus({ preventScroll: true }), 160);
    return () => {
      cancelAnimationFrame(frame);
      window.clearTimeout(timer);
    };
  }, [current, again]);
  const knockout = (s: typeof stage) => !!s && s.kind === "bracket" && !isPlayoffStage(s) && (new Set(s.matches.map((m) => m.round)).size > 1 || past);
  return (
    <>
      {takeover ? (
        <header className="f4-takeover" aria-labelledby="tn-hero-title">
          <h1 className="f4-takeover-title" id="tn-hero-title">
            <EventName e={e} />
          </h1>
          {e.draft?.state === "live" ? <LiveMark tag text={t("f4a.chip.draftLive")} /> : <span className="tn-chip">{t("f4a.chip.draftPaused")}</span>}
          {hero.status && (
            <p className="f4-takeover-status" role="status">
              {hero.status}
            </p>
          )}
          <div className="f4-takeover-acts">{hero.acts}</div>
        </header>
      ) : (
      <Hero e={e} now={now} acts={past ? <PastActs e={e} replays={replays} go={go} /> : hero.acts} status={hero.status} live={past ? null : hero.live} due={hero.due} draft={past ? null : draftHero(e)} />
      )}
      <Announced e={e} />
      <Invites e={e} acts={act} />
      <AddedNotice e={e} acts={act} />
      <ClaimSignups e={e} busy={act.busy === "claim-signup"} onClaim={act.claimSignup} error={<ActError act="claim-signup" acts={act} />} />
      {!past && <LiveMatches e={e} skip={hero.live?.match.id ?? null} go={go} />}
      {/* one Tab stop; the arrows, Home and End move along the tabs and show each */}
      <div
        className="tn-cells"
        role="tablist"
        aria-label={e.name}
        onKeyDown={(ev) => {
          const i = cells.findIndex((c) => c.id === current);
          const to = ev.key === "ArrowRight" ? i + 1 : ev.key === "ArrowLeft" ? i - 1 : ev.key === "Home" ? 0 : ev.key === "End" ? cells.length - 1 : null;
          if (to === null) return;
          ev.preventDefault();
          ev.stopPropagation();
          const next = cells[(to + cells.length) % cells.length];
          setTab(next.id);
          window.setTimeout(() => document.getElementById("tn-tab-" + next.id)?.focus(), 0);
        }}
      >
        {cells.map((c) => (
          <button
            key={c.id}
            type="button"
            role="tab"
            id={"tn-tab-" + c.id}
            aria-selected={c.id === current}
            aria-controls="tn-tabpanel"
            tabIndex={c.id === current ? 0 : -1}
            className={"tn-cell" + (c.id === current ? " is-on" : "") + (c.done ? " is-done" : "")}
            onClick={() => setTab(c.id)}
          >
            {c.done && <Icon name="check" className="tn-cell-check" />}
            {c.label}
            {c.live && <span className="vh">{t("tour.chip.live")}</span>}
          </button>
        ))}
      </div>
      <div className="tn-tabpanel" role="tabpanel" id="tn-tabpanel" aria-labelledby={"tn-tab-" + current}>
        {current === "overview" && solo && !past && (
          <SoloOverview
            e={e}
            onPlayers={() => setTab("players")}
            panel={
              <SoloPanel
                e={e}
                busy={act.busy}
                error={
                  <>
                    <ActError act="withdraw" acts={act} />
                  </>
                }
                onWithdraw={act.withdraw}
                source={source}
              />
            }
          />
        )}
        {current === "overview" && (!solo || past) && (past ? <HistoryOverview e={e} go={go} setTab={setTab} /> : <Overview e={e} act={act} myTeam={myTeam} canEdit={canEdit} now={now} openSheet={openSheet} setTab={setTab} />)}
        {current === "teams" && (past ? <HistoryTeams e={e} go={go} /> : <Teams e={e} act={act} />)}
        {current === "players" && solo && <SoloPlayers e={e} />}
        {current === "bracket" && !double && <SoloBracketTab e={e} />}
        {current === "bracket" && double && (
          <section className="tn-sec">
            <h3 className="tn-h">{t("hist.stage.bracket")}</h3>
            <DoubleBracket d={double} mine={e.me?.teamId ?? null} champion={e.champion?.id ?? null} replays={replays} onMatch={openMatch} />
          </section>
        )}
        {current === "players" && !solo && <SignupList e={e} claim={{ busy: act.busy === "claim-signup", error: <ActError act="claim-signup" acts={act} />, onClaim: act.claimSignup }} />}
        {current === "draft" && <DraftTab e={e} busy={act.busy === "pick"} error={<ActError act="pick" acts={act} />} onPick={act.pick} onTeams={() => setTab("teams")} />}
        {stage && stage.kind === "round_robin" && (
          <div className="tn-rr">
            <section className="tn-sec">
              <h3 className="tn-h">{t("tour.rr.standings")}</h3>
              <StandingsTable stage={stage} teams={e.teams} matches={e.stages.flatMap((s) => s.matches)} past={past} mine={past ? null : e.me?.teamId ?? null} />
              {!past && !!stage.standings?.length && <p className="tn-hint">{t("tour.rr.legend")}</p>}
              {!past && <TieLine stage={stage} teams={e.teams} matches={e.stages.flatMap((s) => s.matches)} />}
            </section>
            <section className="tn-sec">
              <h3 className="tn-h">{t("tour.rr.schedule")}</h3>
              <Schedule stage={stage} onMatch={openMatch} replays={replays} e={e} />
            </section>
          </div>
        )}
        {stage && soloTree && <SoloBracketTab e={e} tree={soloTree} replays={replays} onMatch={openMatch} />}
        {stage && stage.kind === "bracket" && !soloTree && (
          <section className="tn-sec">
            <h3 className="tn-h">{stageWord(stage.name)}</h3>
            {isPlayoffStage(stage) ? (
              stage.matches.map((m) => <PlayoffBox key={m.id} m={m} />)
            ) : knockout(stage) ? (
              <Knockout stage={stage} replays={replays} onMatch={openMatch} />
            ) : (
              <FinalStage stage={stage} e={e} onMatch={openMatch} />
            )}
          </section>
        )}
        {current === "rules" && (
          <section className="tn-sec tn-sec-rules">
            <h3 className="tn-h">{t("tour.cell.rules")}</h3>
            {e.rules ? <Rules text={e.rules} /> : <p className="tn-say">{t("tour.rules.none")}</p>}
            <p className="tn-note">{solo && e.clients !== "desktop" ? t("s1.rules.clients") : t("tour.rules.clients")}</p>
          </section>
        )}
      </div>
    </>
  );
}

// The event's other matches that can be watched now, under the hero and above the tabs (the live matches
// need a WATCH near the top, not in a tab): a row each, the stage or round, the teams and the game's score, the match's page,
// WATCH LIVE. The hero's own match is not listed again
function LiveMatches({ e, skip, go }: { e: TournamentDetail; skip: string | null; go(v: TourView): void }) {
  const w = useContext(WatchLive);
  if (e.state !== "live" || !w) return null;
  const all = e.stages.flatMap((s) => s.matches).filter((m) => m.id !== skip && w.can(m));
  if (!all.length) return null;
  // a 1v1 round has up to 32 matches at once: the ones in play come first, and the bracket under the tabs has them all
  const list = isSolo(e) ? [...all].sort((a, b) => Number(b.state === "live") - Number(a.state === "live")).slice(0, 4) : all;
  return (
    <section className="tn-livelist" aria-labelledby="tn-livelist-h">
      <h3 className="tn-livelist-h" id="tn-livelist-h">
        {t("tour.hub.liveMatches")}
      </h3>
      <ul className="tn-livelist-rows">
        {list.map((m) => {
          const g = m.games.find((x) => x.state === "live" || x.state === "interrupted") ?? m.games[m.games.length - 1];
          const stage = e.stages.find((s) => s.id === m.stageId);
          const label = matchWord(m, stage);
          return (
            <li key={m.id} className="tn-livelist-row">
              <button type="button" className="tn-livelist-match" onClick={() => go({ kind: "match", slug: e.slug, matchId: m.id })}>
                <span className="tn-livelist-label">{label}</span>
                {(["a", "b"] as const).map((s) => (
                  <span key={s} className={"tn-livelist-team is-" + s}>
                    <TeamMark team={s === "a" ? m.a : m.b} size="s" />
                    <span className="tn-livelist-name">{(s === "a" ? m.a : m.b)?.name}</span>
                    <span className="tn-livelist-score">{g ? num(s === "a" ? g.scoreA : g.scoreB) : "–"}</span>
                  </span>
                ))}
              </button>
              <WatchButton m={m} />
            </li>
          );
        })}
      </ul>
    </section>
  );
}

// a match's label in the page's words: its stage's name, a bracket's round ("Round of 16"), else "Round n"
function matchWord(m: Match, stage: { name: string } | undefined): string {
  if (m.label === stage?.name || isPlayoff(m)) return stageWord(m.label);
  if (roundOf(m.label) !== null) return roundWord(m.label);
  return m.label.startsWith("Round ") ? t("tour.rr.round", { n: m.round }) : m.label;
}

// a stage's name in the page's words where it is one of ours (the archive's too: MatchView.tsx)
function stageWord(name: string): string {
  return stageName(name);
}

// a past event's hero act: its final's replay where the archive has one
function PastActs({ e, replays, go }: { e: TournamentDetail; replays: ReadonlySet<string>; go(v: TourView): void }) {
  const fin = finalMatchOf(e);
  if (!fin || !replays.has(fin.id)) return null;
  return (
    <>
      <button type="button" className="tn-btn is-solid" onClick={() => go({ kind: "replay", slug: e.slug, matchId: fin.id, rec: -1, round: 0 })}>
        <Icon name="play" className="tn-btn-icon" />
        {t("hist.ev.watchFinal")}
      </button>
      <button type="button" className="tn-text-btn" onClick={() => go({ kind: "match", slug: e.slug, matchId: fin.id })}>
        {t(isSolo(e) ? "s1.hist.finalPage" : "hist.ev.finalPage")}
        <Icon name="arrow-right" className="tn-text-icon" />
      </button>
    </>
  );
}

// the format in a sentence per stage, read from its matches (none yet: the event's format line); with
// a round robin before a final, the tie rule in plain words
function formatLines(e: TournamentDetail): string[] {
  const out: string[] = [];
  for (const s of e.stages) {
    const m = s.matches.find((x) => !isPlayoff(x));
    if (!m || isPlayoffStage(s)) continue;
    if (s.kind === "round_robin") {
      const pairs = new Map<string, number>();
      for (const x of s.matches) {
        if (isPlayoff(x)) continue;
        const k = [x.a?.id, x.b?.id].sort().join("|");
        pairs.set(k, (pairs.get(k) ?? 0) + 1);
      }
      const twice = [...pairs.values()].some((v) => v > 1);
      out.push(twice ? t("tour.format.rrTwice", { limit: m.scoreLimit }) : t("tour.format.rrOnce", { limit: m.scoreLimit }));
    } else out.push(t("tour.format.final", { n: m.bestOf, limit: m.scoreLimit }));
  }
  if (e.stages.some((s) => s.kind === "round_robin") && e.stages.some((s) => s.kind === "bracket")) out.push(t("tour.format.tie"));
  return out;
}

function Overview({ e, act, myTeam, canEdit, now, openSheet, setTab }: { e: TournamentDetail; act: Acts; myTeam: MyTeam | null; canEdit: boolean; now: number; openSheet(s: SheetKind): void; setTab(t: Tab): void }) {
  const lines = isPlayersEvent(e) ? [t("f4a.format.draft"), ...formatLines(e)] : formatLines(e);
  const listed = e.teams.filter((x) => !x.waiting);
  const waiting = e.teams.filter((x) => x.waiting);
  const checking = e.state === "check_in" || e.state === "ready";
  return (
    <div className="tn-overview">
      <div className="tn-ov-main">
        <section className="tn-sec">
          <h3 className="tn-h">{t("tour.ov.format")}</h3>
          <p className="tn-lead">{e.formatLine}</p>
          {lines.length > 0 && (
            <ul className="tn-format">
              {lines.map((l) => (
                <li key={l}>{l}</li>
              ))}
            </ul>
          )}
          <dl className="tn-facts">
            <div>
              <dt>{t("tour.ov.mode")}</dt>
              <dd>{modeWord(e.mode)}</dd>
            </div>
            <div>
              <dt>{t("tour.ov.teamSize")}</dt>
              <dd>{isPlayersEvent(e) ? t("f4a.ov.teamSize", { size: e.teamSize.target, min: e.teamSize.min }) : t("tour.ov.teamSizeValue", { target: e.teamSize.target, min: e.teamSize.min, max: e.teamSize.max })}</dd>
            </div>
            <div>
              <dt>{t("tour.ov.start")}</dt>
              <dd>
                {localDate(e.startsAt)} {localTime(e.startsAt)}
              </dd>
            </div>
            <div>
              <dt>{t("tour.ov.checkIn")}</dt>
              <dd>
                {t("tour.ov.checkInValue", zonedSpan(e.checkInOpensAt, e.checkInClosesAt))}
                {e.startsAt > e.checkInClosesAt && <span className="tn-ov-note">{t("tour.ov.checkInGap", { n: Math.round((e.startsAt - e.checkInClosesAt) / 60) })}</span>}
              </dd>
            </div>
          </dl>
        </section>
        {isPlayersEvent(e) ? (
          <section className="tn-sec">
            <h3 className="tn-h">
              {t("f4a.cell.players")}
              <span className="tn-h-count">{t("f4a.list.count", { n: e.signupCount ?? e.signups?.length ?? 0 })}</span>
            </h3>
            <p className="tn-hint">
              {t("f4a.ov.how", { size: e.cut?.teamSize ?? e.teamSize.target })}
              <button type="button" className="tn-text-btn is-small" onClick={() => setTab(e.draft ? "draft" : "players")}>
                {e.draft ? t("f4a.act.watchDraft") : t("f4a.act.viewPlayers")}
                <Icon name="arrow-right" className="tn-text-icon" />
              </button>
            </p>
          </section>
        ) : (
        <section className="tn-sec">
          <h3 className="tn-h">
            {t("tour.ov.teams")}
            <span className="tn-h-count">{t("tour.ov.teamsOf", { n: listed.length, max: e.maxTeams })}</span>
          </h3>
          {listed.length ? (
            <ul className="tn-team-list">
              {listed.map((x) => (
                <li key={x.id}>
                  <TeamMark team={x} size="s" />
                  <span className="tn-team-name">{x.name}</span>
                  {checking && (x.checkedIn ? <span className="tn-flag is-ok"><Icon name="check" className="tn-flag-icon" />{t("tour.team.checkedIn")}</span> : <span className="tn-flag">{t("tour.team.notCheckedIn")}</span>)}
                </li>
              ))}
            </ul>
          ) : (
            <p className="tn-say">{t("tour.ov.noTeams")}</p>
          )}
          {waiting.length > 0 && <p className="tn-hint">{t("tour.ov.waitingList", { n: waiting.length })}</p>}
          <p className="tn-hint">
            {t("tour.ov.agents", { n: e.freeAgents.length })}
            <button type="button" className="tn-text-btn is-small" onClick={() => setTab("teams")}>
              {t("tour.act.viewTeams")}
              <Icon name="arrow-right" className="tn-text-icon" />
            </button>
          </p>
        </section>
        )}
      </div>
      {isPlayersEvent(e) ? (
        <PlacePanel e={e} busy={act.busy} error={<ActError act="withdraw" acts={act} />} onWithdraw={act.withdraw} onDraft={() => setTab("draft")} onEdit={managesTeam(e.me) && myTeam?.canEdit && e.state !== "live" ? () => openSheet({ kind: "edit" }) : undefined} onCancelClaim={act.cancelClaim} />
      ) : (
        <MyPanel e={e} act={act} myTeam={myTeam} canEdit={canEdit} now={now} openSheet={openSheet} />
      )}
    </div>
  );
}

// the registration panel: what this visitor can do in this event now
function MyPanel({ e, act, myTeam, canEdit, now, openSheet }: { e: TournamentDetail; act: Acts; myTeam: MyTeam | null; canEdit: boolean; now: number; openSheet(s: SheetKind): void }) {
  const team = myTeamOf(e);
  const me = e.me;
  const captain = managesTeam(me) && !!team;
  let body: ReactNode;
  if (team) {
    body = (
      <>
        <div className="tn-panel-team">
          <TeamMark team={team} size="l" />
          <div>
            <p className="tn-panel-name">{team.name}</p>
            <p className="tn-row-sub">{me?.role === "manager" ? t("tour.panel.youManage") : captain ? t("tour.panel.youCaptain") : t("tour.panel.youPlay")}</p>
          </div>
        </div>
        <TeamFlags team={team} e={e} />
        {captain && myTeam && <ClaimLink url={myTeam.claimUrl} />}
        {/* CHECK IN and the event's state are the hero's (both stood twice on one screen) */}
        {team.checkedIn && (
          <p className="tn-note is-ok" role="status">
            <Icon name="check" className="tn-flag-icon" />
            {t("tour.me.checkedIn")}
          </p>
        )}
        {captain && (e.state === "registration" || e.state === "registration_closed" || e.state === "check_in" || e.state === "ready") && (
          <div className="tn-panel-acts">
            {canEdit ? (
              <button type="button" className="tn-btn is-line" onClick={() => openSheet({ kind: "edit" })}>
                {t("tour.act.edit")}
              </button>
            ) : (
              <button type="button" className="tn-btn is-line" onClick={() => openSheet({ kind: "change" })}>
                {t("tour.act.requestChange")}
              </button>
            )}
            {canEdit && myTeam && <span className="tn-hint">{t("tour.panel.editUntil", { time: localDate(myTeam.editClosesAt, false) + " " + zonedTime(myTeam.editClosesAt) })}</span>}
          </div>
        )}
        {/* match day too: a player who comes late goes on the roster, the link goes to them */}
        {captain && me?.canAddPlayers === true && (
          <div className="tn-panel-acts">
            <button type="button" className="tn-btn is-line" onClick={() => openSheet({ kind: "add" })}>
              <Icon name="plus" className="tn-btn-icon" />
              {t("tour.add.act")}
            </button>
          </div>
        )}
        {e.state === "registration" && <p className="tn-hint">{t("tour.panel.checkInOpens", { time: localDate(e.checkInOpensAt, false) + " " + zonedTime(e.checkInOpensAt) })}</p>}
      </>
    );
  } else if (me?.freeAgentId) {
    body = (
      <>
        <p className="tn-panel-name">{t("tour.panel.agentListed")}</p>
        <p className="tn-say">{t("tour.panel.agentSay")}</p>
        {e.state === "check_in" && me.freeAgentCheckedIn && (
          <p className="tn-note is-ok" role="status">
            <Icon name="check" className="tn-flag-icon" />
            {t("tour.me.agentCheckedIn")}
          </p>
        )}
        {e.state === "registration" && <p className="tn-hint">{t("tour.panel.checkInOpens", { time: localDate(e.checkInOpensAt, false) + " " + zonedTime(e.checkInOpensAt) })}</p>}
      </>
    );
  } else if (e.state === "registration") {
    const full = e.teamCount >= e.maxTeams;
    body = (
      <>
        <p className="tn-panel-name">{full ? t("tour.panel.full") : t("tour.panel.places", { n: Math.max(0, e.maxTeams - e.teamCount) })}</p>
        {/* the acts are the hero's (twice on one screen); the panel says what they mean */}
        <p className="tn-say">{full ? t("tour.panel.fullSay") : t("tour.panel.openSay")}</p>
      </>
    );
  } else if (e.state === "check_in") {
    const full = e.teamCount >= e.maxTeams;
    body = (
      <>
        <p className="tn-panel-name">{full ? t("tour.panel.full") : t("tour.panel.places", { n: Math.max(0, e.maxTeams - e.teamCount) })}</p>
        <p className="tn-say">{t("tour.panel.checkInSay")}</p>
        <p className="tn-say">{full ? t("tour.panel.fullSay") : t("tour.panel.lateSignUpSay")}</p>
      </>
    );
  } else {
    const key: PlainKey =
      e.state === "registration_closed" ? "tour.panel.closedSay" : e.state === "ready" ? "tour.panel.checkInSay" : e.state === "live" ? "tour.panel.liveSay" : e.state === "finished" ? "tour.panel.finishedSay" : "tour.me.cancelled";
    body = <p className="tn-say">{t(key)}</p>;
  }
  void now;
  return (
    <aside className="tn-panel" aria-labelledby="tn-panel-h">
      <h3 className="tn-h2" id="tn-panel-h">
        {t("tour.panel.title")}
      </h3>
      {browserBarred(e) && e.state !== "finished" && e.state !== "cancelled" && <DesktopOnly />}
      {body}
      <ActError act="checkin" acts={act} />
    </aside>
  );
}

function TeamFlags({ team, e }: { team: Team; e: TournamentDetail }) {
  const checking = e.state === "check_in" || e.state === "ready" || e.state === "live";
  return (
    <span className="tn-flags">
      {team.waiting && <span className="tn-flag is-wait">{t("tour.team.waiting")}</span>}
      {team.notFull && <span className="tn-flag is-wait">{t("tour.team.notFull")}</span>}
      {checking &&
        (team.checkedIn ? (
          <span className="tn-flag is-ok">
            <Icon name="check" className="tn-flag-icon" />
            {t("tour.team.checkedIn")}
          </span>
        ) : (
          <span className="tn-flag">{t("tour.team.notCheckedIn")}</span>
        ))}
    </span>
  );
}

function Teams({ e, act }: { e: TournamentDetail; act: Acts }) {
  const me = e.me;
  const captainOf = managesTeam(me) ? me?.teamId ?? null : null;
  const canInvite = !!captainOf && (e.state === "registration" || e.state === "registration_closed" || e.state === "check_in");
  // the captain (or a manager) frees a teammate's claimed name (a claim made on the wrong device), and makes a
  // claimed teammate a manager or not, until the event is over
  const canRelease = !!captainOf && e.state !== "finished" && e.state !== "cancelled";
  const canManage = canRelease && !isPlayersEvent(e);
  return (
    <div className="tn-teams-tab">
      {e.teams.length ? (
        <div className="tn-team-cards">
          {e.teams.map((x) => (
            <article key={x.id} className={"tn-team-card" + (x.id === me?.teamId ? " is-mine" : "")} aria-labelledby={"tn-team-" + x.id}>
              <header className="tn-team-card-head">
                <TeamMark team={x} size="m" />
                <div className="tn-team-card-title">
                  <h4 className="tn-team-card-name" id={"tn-team-" + x.id}>
                    {x.name}
                  </h4>
                  <span className="tn-row-sub">{t("tour.teams.captain", { name: x.captainName })}</span>
                </div>
                <TeamFlags team={x} e={e} />
              </header>
              <ol className="tn-roster" aria-label={t("tour.teams.roster")}>
                {x.roster.map((r) => (
                  <li key={r.id} className={"tn-roster-row" + (r.role === "sub" ? " is-sub" : "")}>
                    <span className="tn-roster-name">{r.name}</span>
                    {r.isCaptain && <span className="tn-roster-mark">{t("tour.roster.captain")}</span>}
                    {r.isManager && !r.isCaptain && <span className="tn-roster-mark" data-tip={t("tour.roster.managerSay")}>{t("tour.roster.manager")}</span>}
                    {r.role === "sub" && <span className="tn-roster-mark">{t("tour.roster.sub")}</span>}
                    {r.claimed ? (
                      <span className="tn-roster-claimed" data-tip={t("tour.roster.claimedSay")}>
                        <Icon name="check" className="tn-flag-icon" />
                        {t("tour.roster.claimed")}
                      </span>
                    ) : (
                      <span className="tn-roster-claimed is-not">{t("tour.roster.unclaimed")}</span>
                    )}
                    {canRelease && x.id === captainOf && r.claimed && !r.isCaptain && (
                      <span className="tn-roster-acts">
                        <button type="button" className="tn-text-btn is-small tn-roster-release" data-tip={t("tour.roster.releaseSay", { name: r.name })} disabled={act.busy === "release-" + r.id} onClick={() => act.release(x.id, r.id)}>
                          {t("tour.roster.release")}
                        </button>
                        {canManage && (
                          <button type="button" className="tn-text-btn is-small tn-roster-release" data-tip={r.isManager ? t("tour.roster.managerOffSay", { name: r.name }) : t("tour.roster.managerOnSay", { name: r.name })} disabled={act.busy === "manager-" + r.id} onClick={() => act.manager(x.id, r.id, !r.isManager)}>
                            {r.isManager ? t("tour.roster.managerOff") : t("tour.roster.managerOn")}
                          </button>
                        )}
                      </span>
                    )}
                    <ActError act={"release-" + r.id} acts={act} />
                    <ActError act={"manager-" + r.id} acts={act} />
                  </li>
                ))}
              </ol>
            </article>
          ))}
        </div>
      ) : (
        <p className="tn-say">{t("tour.ov.noTeams")}</p>
      )}

      <section className="tn-sec tn-agents" aria-labelledby="tn-agents-h">
        <h3 className="tn-h" id="tn-agents-h">
          {t("tour.teams.agents")}
          <span className="tn-h-count">{num(e.freeAgents.length)}</span>
        </h3>
        {e.freeAgents.length ? (
          <ul className="tn-agent-list">
            {e.freeAgents.map((f) => {
              const sent = act.invited.has(f.id);
              return (
                <li key={f.id} className="tn-agent">
                  <Icon name="user" className="tn-agent-icon" />
                  <span className="tn-agent-name">{f.name}</span>
                  <span className="tn-agent-role">{rolesText(rolesOf(f))}</span>
                  {(e.state === "check_in" || e.state === "ready") && f.checkedIn && (
                    <span className="tn-flag is-ok">
                      <Icon name="check" className="tn-flag-icon" />
                      {t("tour.team.checkedIn")}
                    </span>
                  )}
                  {canInvite && (
                    <button type="button" className="tn-btn is-line is-small" disabled={sent || act.busy === "invite-" + f.id} onClick={() => act.invite(captainOf!, f.id)}>
                      {sent ? t("tour.teams.invited") : t("tour.teams.invite")}
                    </button>
                  )}
                  <ActError act={"invite-" + f.id} acts={act} />
                </li>
              );
            })}
          </ul>
        ) : (
          <p className="tn-say">{t("tour.teams.noAgents")}</p>
        )}
      </section>
    </div>
  );
}

// ---- the team link -----------------------------------------------------------------------------

function ClaimView({ token, source, now, guest, onSave, onSignIn, onEvent }: { token: string; source: TourSource; now: number; guest: boolean; onSave(): void; onSignIn(): void; onEvent(slug: string): void }) {
  const [info, setInfo] = useState<ClaimInfo | null>(null);
  const [failed, setFailed] = useState(false);
  const [pick, setPick] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [done, setDone] = useState<string | null>(null);
  const read = useCallback(() => {
    source.claimInfo(token).then(
      (x) => {
        setInfo(x);
        setFailed(false);
      },
      () => setFailed(true)
    );
  }, [source, token]);
  useEffect(read, [read]);
  // the roster as it is now: a name the captain adds (or releases) shows without opening the link again
  const followSlug = info?.event.slug ?? null;
  useEffect(() => {
    if (!followSlug) return;
    return source.watch(followSlug, read, () => {});
  }, [followSlug, source, read]);
  if (failed && !info)
    return (
      <div className="tn-wait">
        <p className="tn-fail" role="alert">
          {t("tour.claim.bad")}
        </p>
      </div>
    );
  if (!info) return <Loading />;
  const { event, team, me } = info;
  const chosen = team.roster.find((r) => r.id === pick) ?? null;
  // the caller holds a name in this event already: on this team (as claimed now or before), or on another team
  const mine = done ?? (me.teamId === team.id ? me.name : null);
  const elsewhere = !mine && me.teamId && me.teamId !== team.id ? me : null;
  const claim = async () => {
    if (!chosen || busy) return;
    setBusy(true);
    setError(null);
    try {
      await source.claim(token, chosen.id);
      setDone(chosen.name);
      read();
    } catch (err) {
      setError(tourErrorOf(err));
    } finally {
      setBusy(false);
    }
  };
  void now;
  // a claim is the session's: a guest's stays in this browser, an account's goes where it signs in
  // (the save act once the name is claimed: before it, CLAIM is the one act). The desktop client has no
  // guests: there a visitor with no account signs in first. A desktop-only event in a browser: the claim
  // goes with the account into the desktop client
  const desktop = onDesktop();
  const barred = browserBarred(event);
  const device = (save: boolean) =>
    desktop && guest ? (
      <div className="tn-claim-device is-boxed">
        <p className="tn-claim-device-h">{t("tour.claim.signInFirst")}</p>
        <p className="tn-say">{t("tour.claim.deviceDesktop")}</p>
        <button type="button" className="tn-btn is-solid" onClick={onSignIn}>
          {t("tour.claim.signIn")}
        </button>
      </div>
    ) : (
      <div className={"tn-claim-device" + (save ? " is-boxed" : "")}>
        <p className="tn-claim-device-h">{save ? t("tour.claim.deviceHere") : barred ? t("tour.claim.accountTravels") : t("tour.claim.device")}</p>
        <p className="tn-say">{guest ? (barred ? t("tour.claim.deviceGuestDesktop") : t("tour.claim.deviceGuest")) : barred ? t("tour.claim.deviceAccountDesktop") : t("tour.claim.deviceAccount")}</p>
        {guest && (save || barred) && (
          <button type="button" className="tn-btn is-line" onClick={onSave}>
            {t("game.summary.save")}
          </button>
        )}
      </div>
    );
  return (
    <section className="tn-claim" aria-labelledby="tn-claim-h">
      <p className="tn-kicker">
        <span className="tn-rule" aria-hidden="true" />
        <span className="tn-kicker-text">{t("tour.claim.kicker")}</span>
        <StateChip state={event.state} startsAt={event.startsAt} />
      </p>
      <div className="tn-claim-team">
        <TeamMark team={team} size="xl" />
        <div>
          <h2 className="tn-claim-h" id="tn-claim-h">
            {team.name}
          </h2>
          <p className="tn-claim-event">
            <EventName e={event} />
            <span className="tn-when-sep" aria-hidden="true" />
            {localDate(event.startsAt)} {localTime(event.startsAt)}
          </p>
        </div>
      </div>
      {barred && <DesktopOnly />}
      {desktop && guest && !mine && !elsewhere && device(false)}
      {mine || elsewhere ? (
        <div className="tn-claim-done">
          {mine ? (
            <p className="tn-note is-ok" role="status">
              <Icon name="check" className="tn-flag-icon" />
              {t("tour.claim.done", { name: mine, team: team.name })}
            </p>
          ) : (
            <p className="tn-note" role="status">
              {t("tour.claim.otherTeam", { name: elsewhere!.name ?? "", team: elsewhere!.teamName ?? "" })}
            </p>
          )}
          <button type="button" className="tn-btn is-solid" onClick={() => onEvent(event.slug)}>
            {t("tour.claim.viewEvent", { name: event.name })}
          </button>
          {mine && guest && !desktop && device(true)}
        </div>
      ) : (
        <>
          <p className="tn-say">{t("tour.claim.say")}</p>
          <ul className="tn-claim-list">
            {/* the captain's name: the player who claims it is the team's captain (the one who signs
                up can choose another row as the captain; that player takes it here) */}
            {team.roster.map((r) => (
              <li key={r.id}>
                <button
                  type="button"
                  className={"tn-claim-name" + (pick === r.id ? " is-on" : "")}
                  disabled={r.claimed}
                  aria-pressed={pick === r.id}
                  onClick={() => setPick(r.id)}
                >
                  <span className="tn-claim-n">{r.name}</span>
                  <span className="tn-roster-mark">{r.isCaptain ? t("tour.roster.captain") : r.role === "sub" ? t("tour.roster.sub") : ""}</span>
                  {r.claimed && (
                    <span className="tn-roster-claimed">
                      <Icon name="check" className="tn-flag-icon" />
                      {t("tour.roster.claimed")}
                    </span>
                  )}
                </button>
              </li>
            ))}
          </ul>
          <div className="tn-acts">
            <button type="button" className="tn-btn is-solid" disabled={!chosen || busy} onClick={claim}>
              <Icon name="check" className="tn-btn-icon" />
              {busy ? t("tour.act.wait") : chosen ? t("tour.claim.claimAs", { name: chosen.name }) : t("tour.claim.claim")}
            </button>
            {error && (
              <p className="tn-err" role="alert">
                {errorWords(error)}
              </p>
            )}
          </div>
          {!(desktop && guest) && device(false)}
        </>
      )}
      <p className="tn-hint">{t("tour.rules.clients")}</p>
    </section>
  );
}
