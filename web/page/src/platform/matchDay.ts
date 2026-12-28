// Match day: which "Your match" panel a rostered player sees, and
// how the page follows the events it plays in. Pure but for the tab's list of played matches (sessionStorage), no
// imports but types, tournamentRules and announce (tests/matchDay.test.ts):
// useMatchDay.ts wires it to the platform and App.tsx shows the panel.
//
// Following: GET /v1/tournaments/mine on start and every few minutes; for each event listed, its
// detail once (its `me` says the match) and its public change stream (`changed`: read the event
// again; `match`: that match in place). An event that leaves the list loses its stream; with no
// event listed there is no stream at all.
import type { Announcement, Match, MatchRoom, Me, MyEvents, TeamRef, TournamentDetail } from "./tournamentTypes";

// who of my team is in the match's room: names there, names not there yet (roster order), of how many
export interface TeamPresence {
  inRoom: string[];
  away: string[];
  total: number;
}

// me.presence in names (null: the platform sent none, or my team is not in the event's list)
export function presenceOf(e: TournamentDetail): TeamPresence | null {
  const p = e.me?.presence;
  const team = e.me?.teamId ? e.teams.find((x) => x.id === e.me!.teamId) : null;
  if (!p || !team) return null;
  const here = new Set(p.inRoom);
  return {
    inRoom: team.roster.filter((r) => here.has(r.id)).map((r) => r.name),
    away: team.roster.filter((r) => !here.has(r.id)).map((r) => r.name),
    total: team.roster.length || p.total
  };
}
import { finalMatchOf, managesTeam } from "./tournamentRules.ts";
import { announcementOf } from "./announce.ts";
import { feederOf, isSolo, playerFaces, soloEnd, winnerOf } from "./solo.ts";

// ---- the panel ---------------------------------------------------------------------------------

// where the page is now, as the panel needs it
export interface Where {
  inGame: boolean; // a game runs (a network game shown, or Training)
  serverId: string | null; // the network game's room (its server id)
  viaMatch: string | null; // the match the running game was joined for (GO TO MATCH), if any
  wasIn(matchId: string): boolean; // this page played in that match's room before, this load
}

// The matches this tab played in, kept in sessionStorage (with no storage, as in the tests, nothing is kept): a
// reload in the middle of a match still gets REJOIN while the room's heartbeat names the player
const PLAYED_KEY = "rc.matchPlayed";
const PLAYED_MAX = 40;

function storage(): Storage | null {
  try {
    return typeof sessionStorage === "undefined" ? null : sessionStorage;
  } catch {
    return null;
  }
}

function playedList(): string[] {
  try {
    const raw: unknown = JSON.parse(storage()?.getItem(PLAYED_KEY) ?? "[]");
    return Array.isArray(raw) ? raw.filter((x): x is string => typeof x === "string") : [];
  } catch {
    return [];
  }
}

export function playedHere(matchId: string): boolean {
  return playedList().includes(matchId);
}

export function notePlayed(matchId: string) {
  const s = storage();
  const list = playedList();
  if (!s || list.includes(matchId)) return;
  try {
    s.setItem(PLAYED_KEY, JSON.stringify([...list, matchId].slice(-PLAYED_MAX)));
  } catch {
    // a full or blocked storage: this load only (App's own list)
  }
}

interface Base {
  slug: string;
  event: string; // "Ladle 184"
  match: Match | null;
  label: string; // the match's "Round 2", "Final"
  opponent: TeamRef | null;
  opponentName: string; // the team's name, else the placeholder ("1st in round robin")
  helpId: string | null; // my open CALL ORGANISER request
  canHelp: boolean; // on a roster, a captain or a free agent of the event
  teamId: string | null; // my team
  canAddPlayers: boolean; // the captain: ADD A PLAYER (me.canAddPlayers; absent: no)
  waitingOn: Match | null; // the match mine waits for (scheduled or between), for the estimate
  desktopOnly: boolean; // the event is played in the desktop client only (clients "desktop")
  announcement: Announcement | null; // the organiser's newest (round 6): a line under the head
  solo: SoloPart | null; // a 1v1 event: the panel's words are about players, not teams
}

export interface SoloPart {
  faces: ReadonlyMap<string, string>; // the players' pictures (solo.ts playerFaces)
  winnerOf: { a: string; b: string } | null; // my next opponent is the winner of this match
  lost: { by: string; label: string; final: boolean } | null; // the match that put me out
}

// the room a GO TO MATCH goes to, and the other one (BACKUP ROOM, or MAIN ROOM once the backup is active)
export interface Rooms {
  active: MatchRoom | null;
  activeIs: "main" | "backup";
  other: MatchRoom | null;
  otherIs: "main" | "backup";
}

export interface ReadyParts extends Base, Rooms {
  canJoin: boolean;
  captain: boolean;
  side: "a" | "b";
  myVote: boolean; // I pressed USE BACKUP (a captain)
  theirVote: boolean; // the other side's captain did
  interrupted: { mine: number; theirs: number } | null;
  presence: TeamPresence | null; // who of my team is in the room now
}

export type MatchPanel =
  | (Base & { kind: "scheduled"; at: number | null })
  | (ReadyParts & { kind: "ready" })
  | (ReadyParts & { kind: "elsewhere" })
  | (ReadyParts & { kind: "disconnected" })
  | (Base & { kind: "between"; at: number | null; place: number | null })
  | (Base & { kind: "done"; place: number | null; won: boolean; final: Match | null; finalOn: boolean });

const allMatches = (e: TournamentDetail): Match[] => e.stages.flatMap((s) => s.matches);

const finalMatch = (e: TournamentDetail): Match | null => finalMatchOf(e);

function sideOf(m: Match, teamId: string): "a" | "b" | null {
  if (m.a?.id === teamId) return "a";
  if (m.b?.id === teamId) return "b";
  return null;
}

// my team's place: 1st or 2nd once the final is decided and it played there, else its round robin rank
export function placeOf(e: TournamentDetail, teamId: string): number | null {
  const f = finalMatch(e);
  if (f && f.state === "done" && f.winner) {
    const s = sideOf(f, teamId);
    if (s) return s === f.winner ? 1 : 2;
  }
  const rr = e.stages.find((s) => s.kind === "round_robin");
  const row = rr?.standings?.find((r) => r.teamId === teamId);
  return row && row.played > 0 ? row.rank : null;
}

// the room GO TO MATCH takes (the active one; the main one while none is set), and the other
export function roomsOf(m: Match): Rooms {
  const backupOn = m.activeRoom === "backup" && !!m.backupRoom;
  return backupOn
    ? { active: m.backupRoom ?? null, activeIs: "backup", other: m.mainRoom ?? null, otherIs: "main" }
    : { active: m.mainRoom ?? null, activeIs: "main", other: m.backupRoom ?? null, otherIs: "backup" };
}

// is the page in one of this match's rooms now?
export function inMatchRoom(m: Match, where: Where): boolean {
  if (!where.inGame) return false;
  const rooms = [m.mainRoom, m.backupRoom].flatMap((r) => (r?.serverId ? [r.serverId] : []));
  if (where.serverId && rooms.includes(where.serverId)) return true;
  if (where.viaMatch !== m.id) return false;
  // joined for this match, and the organizer moved it to another room since: not there any more
  return !(where.serverId && rooms.length && (m.activeRoom === "main" || m.activeRoom === "backup"));
}

const LIVE_STATES = new Set(["ready", "live"]);
const CLOSED = new Set(["done", "forfeit", "walkover", "cancelled"]);

// the match is over (a player who stays in its room is not asked to be ready for the next one there)
export function matchOver(events: readonly TournamentDetail[], matchId: string | null): boolean {
  return !!matchId && events.some((e) => allMatches(e).some((m) => m.id === matchId && CLOSED.has(m.state)));
}

// the panel for one event, or null (no part in it, in the match itself, nothing to say)
export function panelOf(e: TournamentDetail, where: Where): MatchPanel | null {
  const me: Me | null = e.me;
  if (!me || e.state === "cancelled") return null;
  const teamId = me.teamId;
  const canHelp = !!teamId || !!me.freeAgentId;
  if (!teamId) return null; // a free agent without a team has no match
  const matches = allMatches(e);
  const one = isSolo(e);
  let m = me.matchId ? matches.find((x) => x.id === me.matchId) ?? null : null;
  // a bracket knows my next match as soon as I won (the other side comes later)
  if (!m && one) m = matches.find((x) => sideOf(x, teamId) && !CLOSED.has(x.state)) ?? null;
  const side = m ? sideOf(m, teamId) : null;
  // my opponent is not known yet: the match that decides it, and what the estimate waits for
  const feeder = one && m && side && !(side === "a" ? m.b : m.a) ? feederOf(e, m, side === "a" ? "b" : "a") : null;
  if (m && feeder && !m.waitingOn && !CLOSED.has(feeder.state)) m = { ...m, waitingOn: feeder.id };
  const end = one ? soloEnd(e, teamId) : null;
  const opp = m && side ? (side === "a" ? m.b : m.a) : null;
  const base: Base = {
    slug: e.slug,
    event: e.name,
    match: m,
    label: m?.label ?? "",
    opponent: opp,
    opponentName: opp?.name ?? (m && side ? ((side === "a" ? m.placeholderB : m.placeholderA) ?? "") : ""),
    helpId: me.helpId ?? null,
    canHelp,
    teamId,
    canAddPlayers: managesTeam(me) && me.canAddPlayers === true,
    waitingOn: m?.waitingOn ? matches.find((x) => x.id === m.waitingOn) ?? null : null,
    desktopOnly: e.clients === "desktop",
    announcement: announcementOf(e),
    solo: one
      ? {
          faces: playerFaces(e.signups, e.teams),
          winnerOf: feeder?.a && feeder.b ? { a: feeder.a.name, b: feeder.b.name } : null,
          lost: end?.out ? { by: winnerOf(end.out)?.name ?? "?", label: end.out.label, final: end.out.id === finalMatch(e)?.id } : null
        }
      : null
  };
  const played = matches.some((x) => sideOf(x, teamId) && CLOSED.has(x.state) && x.state !== "cancelled");

  if (m && side && LIVE_STATES.has(m.state)) {
    if (inMatchRoom(m, where)) {
      notePlayed(m.id);
      return null; // the scoreboard has it
    }
    const wasIn = where.wasIn(m.id) || playedHere(m.id);
    // I play there in another client (the room's heartbeat names my entry): nothing to ask here. A page that
    // left the room itself (also before a reload) still gets REJOIN at once (the heartbeat may still name me)
    if (me.rosterEntryId && me.presence?.inRoom.includes(me.rosterEntryId) && !wasIn) return null;
    const votes = m.backupVotes ?? { a: false, b: false };
    const gap = m.interrupted ?? null;
    const parts: ReadyParts = {
      ...base,
      ...roomsOf(m),
      canJoin: me.canJoin === true,
      captain: managesTeam(me),
      side,
      myVote: side === "a" ? votes.a : votes.b,
      theirVote: side === "a" ? votes.b : votes.a,
      interrupted: gap ? { mine: side === "a" ? gap.scoreA : gap.scoreB, theirs: side === "a" ? gap.scoreB : gap.scoreA } : null,
      presence: presenceOf(e)
    };
    if (where.inGame) return { ...parts, kind: "elsewhere" };
    if (wasIn) return { ...parts, kind: "disconnected" };
    return { ...parts, kind: "ready" };
  }
  if (m && side && m.state === "scheduled") {
    if (played) return { ...base, kind: "between", at: m.startsAt, place: placeOf(e, teamId) };
    return { ...base, kind: "scheduled", at: m.startsAt };
  }
  // no match ahead: done when my team cannot play again, else between with no next match
  const f = finalMatch(e);
  const rr = e.stages.find((s) => s.kind === "round_robin");
  const inFinal = !!f && !!sideOf(f, teamId);
  const finalOn = !!f && (f.state === "live" || f.state === "ready" || f.state === "done");
  const out = !!rr && rr.state === "done" && !!f && !!f.a && !!f.b && !inFinal;
  if (e.state === "finished" || (inFinal && f?.state === "done") || out || end?.out) {
    const place = placeOf(e, teamId);
    return { ...base, match: null, label: "", opponent: null, opponentName: "", kind: "done", place, won: place === 1 && inFinal, final: f, finalOn };
  }
  if (!played) return null; // nothing scheduled yet (the schedule is not made)
  return { ...base, match: null, label: "", opponent: null, opponentName: "", kind: "between", at: null, place: placeOf(e, teamId) };
}

// the panel urgent first: a room waiting for me, then what is next, then how it ended
const RANK: Record<MatchPanel["kind"], number> = { ready: 0, elsewhere: 0, disconnected: 0, scheduled: 1, between: 1, done: 2 };

export function pickPanel(panels: (MatchPanel | null)[]): MatchPanel | null {
  let best: MatchPanel | null = null;
  for (const p of panels) if (p && (!best || RANK[p.kind] < RANK[best.kind])) best = p;
  return best;
}

// what a ready match is known by: the match, its room, the active room (a change asks again)
export function readyKey(p: MatchPanel): string | null {
  if (p.kind !== "ready" && p.kind !== "elsewhere" && p.kind !== "disconnected") return null;
  return p.slug + "/" + (p.match?.id ?? "") + "/" + p.activeIs;
}

// the match this page's room plays next: my team's match (me.matchId) when it is not the one the game
// was joined for, is ready or live, and has the room the game runs in as its main or backup room; else null
export function nextMatchHere(e: TournamentDetail, current: string, serverId: string | null): string | null {
  const id = e.me?.matchId;
  if (!id || id === current || !serverId) return null;
  const all = allMatches(e);
  if (!all.some((x) => x.id === current)) return null;
  const m = all.find((x) => x.id === id);
  if (!m || !LIVE_STATES.has(m.state)) return null;
  return [m.mainRoom, m.backupRoom].some((r) => r?.serverId === serverId) ? m.id : null;
}

// ---- the estimate (Match.expectedAt and waitingOn) --------------------

// the lines the panel and the match cards say about when a match starts: what it waits for, and the
// platform's estimate. Keys of i18n/en/tournaments.ts with their values (the page formats `at`)
export type EtaKey =
  | "tour.eta.waitLive"
  | "tour.eta.waitLiveSeries"
  | "tour.eta.waitReady"
  | "tour.eta.waitScheduled"
  | "tour.eta.soon"
  | "tour.eta.min"
  | "tour.eta.at"
  | "tour.eta.none";

export interface EtaLine {
  key: EtaKey;
  vars: Record<string, string | number>;
}

// whole minutes from now to `at` (none below 0)
export function minutesTo(at: number, nowMs: number): number {
  return Math.max(0, Math.round((at * 1000 - nowMs) / 60000));
}

// a side's name in a waited-on match: the team, else its placeholder
const sideName = (m: Match, s: "a" | "b") => (s === "a" ? m.a?.name ?? m.placeholderA : m.b?.name ?? m.placeholderB) ?? "?";

// what to say about a scheduled or ready match's start; [] for any other state. With no estimate and no
// match to wait for, the start time where the schedule has one (said elsewhere), else "none"
export function etaLines(e: TournamentDetail, m: Match, nowMs: number): EtaLine[] {
  if (m.state !== "scheduled" && m.state !== "ready") return [];
  const out: EtaLine[] = [];
  const w = m.waitingOn ? allMatches(e).find((x) => x.id === m.waitingOn) ?? null : null;
  if (w && !CLOSED.has(w.state)) {
    const names = { a: sideName(w, "a"), b: sideName(w, "b") };
    const g = w.games[w.games.length - 1];
    if (w.state === "live" && g) {
      if (w.bestOf > 1) out.push({ key: "tour.eta.waitLiveSeries", vars: { ...names, n: g.n, sa: g.scoreA, sb: g.scoreB, limit: w.scoreLimit, wa: w.seriesA, wb: w.seriesB } });
      else out.push({ key: "tour.eta.waitLive", vars: { ...names, sa: g.scoreA, sb: g.scoreB, limit: w.scoreLimit } });
    } else if (w.state === "live" || w.state === "ready") out.push({ key: "tour.eta.waitReady", vars: names });
    else out.push({ key: "tour.eta.waitScheduled", vars: names });
  }
  if (m.state === "scheduled") {
    if (typeof m.expectedAt === "number") {
      const n = minutesTo(m.expectedAt, nowMs);
      if (n <= 1) out.push({ key: "tour.eta.soon", vars: {} });
      else if (n < 90) out.push({ key: "tour.eta.min", vars: { n } });
      else out.push({ key: "tour.eta.at", vars: { at: m.expectedAt } });
    } else if (!out.length && m.startsAt == null) out.push({ key: "tour.eta.none", vars: {} });
  }
  return out;
}

// ---- folding (the floating panel folded to its chip) -------------------------------------------

// The folds are kept for the tab's session (App: sessionStorage), one per match: the panel's state
// when it was folded. A panel is folded while its state is still that one; a new state (scheduled to
// ready, ready to disconnected, a next match) opens it again. "elsewhere" (over a game) never folds.
export type Folds = Record<string, string>;

export function foldKey(p: MatchPanel): string {
  return p.slug + "/" + (p.match?.id ?? "");
}

export function isFolded(folds: Folds, p: MatchPanel | null): boolean {
  return !!p && p.kind !== "elsewhere" && folds[foldKey(p)] === p.kind;
}

export function fold(folds: Folds, p: MatchPanel, on: boolean): Folds {
  const next = { ...folds };
  if (on) next[foldKey(p)] = p.kind;
  else delete next[foldKey(p)];
  return next;
}

// ---- following -----------------------------------------------------------------------------------

export const MINE_EVERY_MS = 4 * 60 * 1000;
// while my match is ready or live the event is read again this often too: a stream that is down
// (or a platform that does not send a change) then leaves the panel stale for 25 s at most
export const LIVE_EVERY_MS = 25 * 1000;

// is my team's match ready or live (the event then is read every LIVE_EVERY_MS)?
export function needsPoll(e: TournamentDetail): boolean {
  const id = e.me?.matchId;
  if (!id || !e.me?.teamId) return false;
  const m = allMatches(e).find((x) => x.id === id);
  return !!m && LIVE_STATES.has(m.state);
}

export interface FollowDeps {
  mine(): Promise<MyEvents>;
  event(slug: string): Promise<TournamentDetail>;
  watch(slug: string, onChanged: () => void, onMatch: (m: Match) => void): () => void;
  setTimer(fn: () => void, ms: number): number;
  clearTimer(id: number): void;
  onUpdate(events: TournamentDetail[]): void; // the events followed now, as last read
}

export interface Follow {
  start(): void;
  stop(): void;
  refresh(): void; // read the list again now (a sign-in, a team joined)
  following(): string[]; // the slugs with a stream open
}

// a match from the stream, put in its place in the event
export function applyMatch(e: TournamentDetail, m: Match): TournamentDetail {
  let hit = false;
  const stages = e.stages.map((s) => {
    if (s.id !== m.stageId) return s;
    return {
      ...s,
      matches: s.matches.map((x) => {
        if (x.id !== m.id) return x;
        hit = true;
        return m;
      })
    };
  });
  return hit ? { ...e, stages } : e;
}

export function createFollow(deps: FollowDeps, everyMs = MINE_EVERY_MS, liveMs = LIVE_EVERY_MS): Follow {
  const streams = new Map<string, () => void>();
  const polls = new Map<string, number>(); // the next read of an event whose match is ready or live
  const details = new Map<string, TournamentDetail>();
  // one read of an event at a time; a change meanwhile reads it once more after
  const reading = new Set<string>();
  const again = new Set<string>();
  // a stream just opened: its first `changed` (the live source says one on open) meets the first
  // read still out, and needs no second one
  const fresh = new Set<string>();
  let timer: number | null = null;
  let running = false;

  const unpoll = (slug: string) => {
    const id = polls.get(slug);
    if (id !== undefined) deps.clearTimer(id);
    polls.delete(slug);
  };
  // after each read: the next one in liveMs while my match is ready or live, else none
  const poll = (slug: string) => {
    unpoll(slug);
    const d = details.get(slug);
    if (!running || !d || !needsPoll(d)) return;
    polls.set(
      slug,
      deps.setTimer(() => {
        polls.delete(slug);
        read(slug);
      }, liveMs)
    );
  };

  const emit = () => deps.onUpdate([...streams.keys()].map((s) => details.get(s)).filter((d): d is TournamentDetail => !!d));

  const read = (slug: string) => {
    if (!running || !streams.has(slug)) return;
    if (reading.has(slug)) {
      if (!fresh.delete(slug)) again.add(slug);
      return;
    }
    reading.add(slug);
    deps.event(slug).then(
      (d) => {
        reading.delete(slug);
        fresh.delete(slug);
        if (!running || !streams.has(slug)) return;
        details.set(slug, d);
        emit();
        poll(slug);
        if (again.delete(slug)) read(slug);
      },
      () => {
        reading.delete(slug);
        fresh.delete(slug);
        // kept as last read; the next change, list read or poll tries again
        poll(slug);
        if (again.delete(slug)) read(slug);
      }
    );
  };

  const drop = (slug: string) => {
    streams.get(slug)?.();
    streams.delete(slug);
    unpoll(slug);
    details.delete(slug);
    again.delete(slug);
    fresh.delete(slug);
  };

  const readMine = () => {
    deps.mine().then(
      (list) => {
        if (!running) return;
        const want = new Set((list?.events ?? []).filter((x) => x.state !== "finished" && x.state !== "cancelled").map((x) => x.slug));
        let changed = false;
        for (const slug of [...streams.keys()])
          if (!want.has(slug)) {
            drop(slug);
            changed = true;
          }
        for (const slug of want) {
          if (!streams.has(slug)) {
            fresh.add(slug);
            streams.set(
              slug,
              deps.watch(
                slug,
                () => read(slug),
                (m) => {
                  const d = details.get(slug);
                  if (!d) return;
                  const next = applyMatch(d, m);
                  if (next === d) read(slug);
                  else {
                    details.set(slug, next);
                    emit();
                    poll(slug);
                  }
                }
              )
            );
          }
          // every list read reads each event too (a stream lost meanwhile cannot leave it stale for long)
          read(slug);
        }
        if (changed) emit();
      },
      () => {
        /* the list stays as it was; asked again at the next tick */
      }
    );
  };

  const tick = () => {
    if (!running) return;
    readMine();
    timer = deps.setTimer(tick, everyMs);
  };

  return {
    start() {
      if (running) return;
      running = true;
      tick();
    },
    stop() {
      running = false;
      if (timer !== null) deps.clearTimer(timer);
      timer = null;
      for (const slug of [...streams.keys()]) drop(slug);
      reading.clear();
    },
    refresh() {
      if (running) readMine();
    },
    following: () => [...streams.keys()]
  };
}
