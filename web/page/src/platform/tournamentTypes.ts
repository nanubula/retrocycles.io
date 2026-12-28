// Tournaments: the platform's shapes, as the contract names them.
// Times are Unix seconds (UTC); colours are #rrggbb. Reads work with no session; the caller's own
// place in an event (`me`) comes with the session cookie.

export type TournamentState = "registration" | "registration_closed" | "check_in" | "ready" | "live" | "finished" | "cancelled";

export interface TeamRef {
  id: string;
  name: string;
  tag: string; // the team's mark: 1-4 printable characters, no spaces, symbols allowed ("Rd", "/%", "/%Rd"); case as typed
  colour: string; // #rrggbb
}

export interface TeamSize {
  min: number; // a match needs this many on each side to start
  target: number; // a full team
  max: number; // players and subs
}

export interface TournamentSummary {
  slug: string; // "ladle-184"
  series: string; // "ladle", "sbt", "tst", other
  number: number | null; // 184
  name: string; // "Ladle 184"
  kicker: string; // "Monthly Fortress Tournament"
  mode: string; // "fortress", "sumo"
  state: TournamentState;
  startsAt: number;
  checkInOpensAt: number;
  checkInClosesAt: number;
  timeZone: string; // "America/New_York": the organiser's; pages show the visitor's
  teamCount: number;
  maxTeams: number;
  teamSize: TeamSize;
  formatLine: string; // "Round robin + best of 3 final"
  keyArtUrl: string | null; // the organiser's upload: a busy moment of the series' last event; root-relative to the platform API, or absolute
  thumbUrl: string | null;
  champion: TeamRef | null;
  finalScore: string | null; // "2-1"
  // where it is played: "desktop", the Retrocycles desktop client only (a match's
  // join answers 409 desktop_required to a browser); absent (an older platform) or "any": the browser too
  clients?: "any" | "desktop";
  finishedAt?: number | null; // when the organiser set it finished (requested of the platform; absent today)
  // "teams" (a Ladle: teams register) or "players" (players sign up alone, captains draft the
  // teams); absent from an older platform = "teams"
  entry?: "teams" | "players";
  signupCount?: number; // a players event: the sign-ups (withdrawn ones not counted)
  // (1v1: a players event with teams of one); all absent from an older platform
  format?: EventFormat;
  accountsOnly?: boolean; // a guest cannot sign up (409 account_required)
  ranking?: { ladder: "fort" | "tst"; season: number | null }; // the tronstats.gg ladder that decides the seeds
  bracket?: Bracket | null; // single elimination; before the draw a forecast from the sign-ups
}

export interface EventFormat {
  kind: "round_robin" | "single_elimination";
  games: number; // best of
  limit: number;
  finalGames: number;
  finalLimit: number;
}

export interface Bracket {
  drawn: boolean; // false: the size, seeds and byes as they would be now
  size: number; // 4 to 64
  seeds: number;
  byes: number;
}

export interface RosterEntry {
  id: string;
  name: string;
  role: "player" | "sub";
  claimed: boolean;
  isCaptain: boolean;
  gid?: string | null; // name@forums: only in the captain's my-team view
  // team managers: the player has the captain's rights (absent from an older platform: no)
  isManager?: boolean;
}

export interface Team extends TeamRef {
  seed: number | null;
  checkedIn: boolean;
  waiting: boolean; // on the waiting list
  notFull: boolean; // fewer than teamSize.target
  captainName: string;
  roster: RosterEntry[];
  signupId?: string | null; // a 1v1 player's sign-up (this team is that one player); null for every other team
}

// a Fortress role; a free agent with no roles plays any
export type FortRole = "center" | "wing" | "sweep" | "defense";
export const FORT_ROLES: readonly FortRole[] = ["center", "wing", "sweep", "defense"];

// the single role before Fortress roles (2026-12): the API still sends it, derived, for one release
export type LegacyRole = "attack" | "defence" | "either";

export interface FreeAgent {
  id: string;
  name: string;
  roles?: FortRole[]; // canonical order; empty = any (missing from an API older than 2026-12)
  role?: LegacyRole;
  checkedIn: boolean;
}

/** The free agent's roles; from the old single role when the API sends no roles. */
export function rolesOf(f: FreeAgent): FortRole[] {
  if (f.roles) return f.roles;
  return f.role === "attack" ? ["center", "wing"] : f.role === "defence" ? ["sweep", "defense"] : [];
}

/** My saved free-agent roles (me.freeAgentRoles), known ones in canonical order; none (any, or an older API): []. */
export function savedRoles(me: Pick<Me, "freeAgentRoles"> | null | undefined): FortRole[] {
  const saved = Array.isArray(me?.freeAgentRoles) ? me.freeAgentRoles : [];
  return FORT_ROLES.filter((r) => saved.includes(r));
}

/** The old single role for a set of roles (an API older than 2026-12 reads only this). */
export function legacyRole(roles: readonly FortRole[]): LegacyRole {
  if (!roles.length) return "either";
  if (roles.every((r) => r === "center" || r === "wing")) return "attack";
  if (roles.every((r) => r === "sweep" || r === "defense")) return "defence";
  return "either";
}

export interface Standing {
  teamId: string;
  played: number;
  won: number;
  lost: number;
  pointsFor: number;
  pointsAgainst: number;
  diff: number;
  rank: number;
  drawn?: number; // two-game matches: matches drawn 1-1; won and lost then count games
  qualifies: boolean;
}

export type MatchState = "scheduled" | "ready" | "live" | "done" | "forfeit" | "walkover" | "cancelled";

export interface Game {
  n: number;
  scoreA: number; // a live game's follow the room
  scoreB: number;
  state: string; // "scheduled", "live", "done", "interrupted" (the room ended it early)
  recordId: string | null;
  startedAt?: number | null; // absent from an older platform
  endedAt?: number | null;
}

// a match's room: a listed server, or a bare address the organiser gave
export interface MatchRoom {
  serverId: string | null; // null for a bare address
  name: string;
  region: string | null; // null for a bare address
  // host:port, for COPY ADDRESS on desktop: an older platform only (since then the address is only
  // in the join answer, and a bare-address room is named "Tournament room")
  address?: string | null;
  live: boolean; // the room's heartbeat is fresh
  humans: number;
}

export interface Match {
  id: string;
  stageId: string;
  round: number;
  label: string; // "Round 1", "Final", "Playoff" (an older platform: "Tie-break")
  bestOf: number;
  scoreLimit: number;
  startsAt: number | null;
  state: MatchState;
  a: TeamRef | null;
  b: TeamRef | null;
  placeholderA: string | null; // "1st in round robin" while the side is not known
  placeholderB: string | null;
  seriesA: number;
  seriesB: number;
  winner: "a" | "b" | null;
  games: Game[];
  // match day; absent from an older platform
  mainRoom?: MatchRoom | null;
  backupRoom?: MatchRoom | null;
  activeRoom?: "main" | "backup" | null;
  backupVotes?: { a: boolean; b: boolean }; // true: that side's captain pressed USE BACKUP
  interrupted?: { scoreA: number; scoreB: number } | null; // the room ended a game early
  // absent from an older platform: the match this one waits for (the one in its
  // room, or the one that decides a side), and the platform's estimate of its start (scheduled/ready only)
  waitingOn?: string | null;
  expectedAt?: number | null;
  // a bracket's match: its 0-based place in its round (the winner goes to place floor(slot / 2) of the next
  // round; a round 1 place with no match is a bye), and the sides' seeds
  slot?: number;
  seedA?: number | null;
  seedB?: number | null;
}

export interface Stage {
  id: string;
  kind: "round_robin" | "bracket";
  name: string; // "Round robin", "Final"
  state: "pending" | "live" | "done";
  standings?: Standing[] | null; // round robin only (null for a bracket)
  matches: Match[];
  tieBreakNeeded: boolean; // round robin: the tie needs the organiser (= tieBreak.needsOrganiser when tieBreak is sent)
  tieBreak?: TieBreak | null; // round robin: teams level for the final, and how the tie rule settled it
}

// the tie rule's outcome: the tied teams in standings order; the one that went to the final
// on head-to-head; the ones cut on head-to-head; the playoff (a match labelled "Playoff", 1 match to
// 100, in this stage or in a stage of its own); needsOrganiser: equal scores at a cut, the organiser decides
export interface TieBreak {
  teamIds: string[];
  autoAdvancedId: string | null;
  eliminatedIds: string[];
  playoffMatchId: string | null;
  needsOrganiser: boolean;
}

export interface Invite {
  id: string;
  teamId: string;
  teamName: string;
  expiresAt: number;
}

export interface Me {
  teamId: string | null;
  // manager: the captain's rights, not the captain
  role: "captain" | "manager" | "player" | null;
  rosterEntryId: string | null;
  freeAgentId: string | null;
  freeAgentCheckedIn: boolean;
  invites: Invite[];
  // match day
  matchId?: string | null; // my team's match: ready or live, else its next scheduled one, else null
  canJoin?: boolean; // a claimed roster entry or the captain of a side of that match
  helpId?: string | null; // my open help request
  // absent from an older platform
  canAddPlayers?: boolean; // the captain or a manager of a team, the event not finished or cancelled: ADD A PLAYER
  presence?: Presence | null; // who of my team is in my match's room (ready or live), else null
  // returning players: my entry was linked to my account by the captain, and I have not said OK
  // yet (POST .../players/me/confirm) nor left (DELETE .../players/me)
  addedByCaptain?: boolean;
  // a players event; absent from an older platform
  signupId?: string | null; // my sign-up
  signupStatus?: "in" | "reserve" | null; // where my sign-up is by the cut now
  signupCheckedIn?: boolean;
  draftTeamId?: string | null; // the team I captain or was picked by
  draftCaptain?: boolean; // I am a captain in the draft
  claimable?: SignupClaim[]; // sign-ups the organizer added with my name, free to claim (only while I have none)
  signupName?: string; // before I sign up, my nickname on tronstats.gg: the name of my sign-up (absent: the one I play under)
  claimRequest?: ClaimRequest | null; // my open request for a pasted name that is not mine (the organizer decides)
  freeAgentRoles?: FortRole[] | null; // my saved free-agent roles (empty = any); null: not a free agent; absent from an older platform
}

// my team in my match's room (the room's latest heartbeat): the roster entries there, and the roster's size
export interface Presence {
  room: "main" | "backup";
  inRoom: string[]; // roster entry ids
  total: number;
}

export interface TournamentDetail extends TournamentSummary {
  rules: string | null; // markdown
  teams: Team[]; // seed order, then registration order; the waiting list last
  freeAgents: FreeAgent[];
  stages: Stage[];
  me: Me | null; // always there from the platform (its fields null with no session or no part in the event)
  version: number;
  announcement?: Announcement | null; // round 6: the organiser's newest; null when none or cleared (an older platform: absent)
  identities?: TeamIdentityLink[]; // each event team's persistent team (absent from an older platform)
  history?: HistoryView | null; // an archive event's dates, sources, rosters' sources and replays; null for others
  // a players event: the sign-ups in sign-up order, the cut now, the draft once it started (null before)
  signups?: Signup[];
  cut?: Cut | null;
  draft?: Draft | null;
  replays?: MatchReplayCount[]; // a live event's matches with replays (the room recordings, published per game); an archive event: history.replays
}

// the organiser's announcement: plain text, up to 280 characters; a new or cleared
// one raises the event's version, so the public stream says `changed`
export interface Announcement {
  text: string;
  at: number; // Unix seconds
  by: string; // the organiser's name ("": the page says "Organisers")
}

// GET /v1/tournaments
export interface TournamentList {
  featured: string | null; // a slug: live, else the next upcoming, else the latest past
  live: TournamentSummary[];
  upcoming: TournamentSummary[];
  past: TournamentSummary[]; // the newest 10
}

// GET /v1/tournaments/{slug}/my-team (the captain)
export interface MyTeam {
  team: Team;
  claimUrl: string;
  canEdit: boolean;
  editClosesAt: number;
  contact: string;
}

// GET /v1/tournaments/claim/{token}
export interface ClaimInfo {
  event: TournamentSummary;
  team: Team;
  me: ClaimMe;
}

// the name the caller holds in the link's event (all null with no session or no claimed name); the team can be another one
export interface ClaimMe {
  rosterEntryId: string | null;
  teamId: string | null;
  name: string | null;
  teamName: string | null;
}

// a roster row as the platform takes it (register, change, ADD A PLAYER). `who` (returning players):
// a search hit's `who`, an auth or a handle: the entry is linked to that account at once (or
// gets that gid, for a shadow profile); with `who`, an empty name is the hit's newest nickname, else the handle
export interface PlayerInput {
  name: string;
  gid?: string;
  who?: string;
  id?: string; // the roster entry this row was (EDIT TEAM): a fixed typo keeps the entry and its claim (platform S8)
}

// POST /v1/tournaments/{slug}/teams and PUT .../teams/{id}
export interface TeamBody {
  name: string;
  tag: string;
  colour: string;
  captainName: string; // row 1: my own name (the one who signs up)
  players: PlayerInput[];
  contact: string;
  acceptRules: boolean;
  captainRow?: number | null; // the captain's row in players; absent or null: row 1
}

// GET /v1/tournaments/players/search?q=&slug= (any session; q 2 to 32 characters): at most 10, exact
// matches (an auth or a handle) first, then by the newest game. Never a display name or an email
export interface PlayerHit {
  who: string; // what to send back as `who`
  handle: string | null;
  nicknames: string[]; // up to 3 names played, newest first (colour codes taken out); can be empty
  auths: string[]; // the primary gid, linked old IDs, a shadow gid
  lastPlayedAt: number | null;
  inEvent: { teamName: string | null } | null; // with slug: already in that event (teamName null: a free agent)
}

export interface PlayerSearch {
  players: PlayerHit[];
}

// GET /v1/tournaments/{slug}/teams/previous: the caller's last team as captain or manager in another event (404 none)
export interface PreviousTeam {
  from: { slug: string; title: string };
  team: { name: string; tag: string; colour: string };
  captainName: string; // row 1: my own name (my entry when I managed the team, else the captain's)
  players: PreviousPlayer[]; // row 1 left out
}

export interface PreviousPlayer {
  name: string;
  who: string | null; // null with handle null and auths empty: no account and no gid
  handle: string | null;
  auths: string[];
  captain?: boolean; // the team's captain (when I managed the team and was not its captain)
}

export interface FreeAgentBody {
  name: string;
  gid?: string;
  contact: string;
  roles: FortRole[];
  role: LegacyRole; // for one release, derived from roles
  showToCaptains: boolean;
}

// GET /v1/tournaments/mine: the events (not finished, not cancelled) where the caller holds a
// roster entry, captains, or is a free agent; empty with no session
export interface MyEvent {
  slug: string;
  state: TournamentState;
  teamId: string | null;
  matchId: string | null;
}

export interface MyEvents {
  events: MyEvent[];
}

// which of a match's rooms a join asks for
export type RoomPick = "active" | "main" | "backup";

// POST /v1/tournaments/{slug}/matches/{id}/join: the private room answer, plus the address.
// A bare address room (no listed server) answers only `name` and `address`: serverId, signalUrl,
// region, ticket and ticketExpiresAt are null and platformLogin false (the page goes by Direct Connect)
export interface MatchJoin {
  serverId: string | null;
  name: string;
  signalUrl: string | null;
  region: string | null;
  platformLogin: boolean;
  ticket: string | null; // single use: goes on the signalling URL as ?ticket=
  ticketExpiresAt: number | null;
  address: string | null; // host:port (null: a listed server with no UDP address known)
}

// POST /v1/tournaments/{slug}/matches/{id}/watch (any caller, no session needed): a spectator's
// way into a ready or live match's room. No ticket (409 no_room for a bare-address room). `relay`: the server is
// a relay of the room (absent from an older platform: the room itself); udpAddress, host:port for the desktop client
export interface MatchWatch {
  serverId: string;
  name: string;
  signalUrl: string;
  region: string | null;
  platformLogin: boolean;
  spectator: true;
  relay?: boolean;
  udpAddress?: string | null;
}

// the platform's refusals (a problem's `code`, also in `error`), by status:
// 400 bad_name (the name filter), bad_tag, bad_colour, bad_player_name, bad_gid, duplicate_player,
//     too_many_players, rules_not_accepted, bad_role, bad_contact, bad_text
// 401 not_signed_in; 403 not_captain; 404 not_found, not_free_agent
// 400 unknown_player (a `who` that names nobody and is no gid)
// 409 name_taken, name_reserved (a returning team's name, kept 12 months), tag_taken, colour_taken,
//     already_on_team, closed, still_open, expired, team_full, captain_entry (a RELEASE of the captain's
//     own name), claimed, already_claimed_in_event, conflict (a lost race: try again), help_closed
// team managers: 400 bad_captain (captainRow names an empty row); 409 self_link (a row links my own
//     account), last_manager (nobody else would keep the team's rights), not_claimed (a manager needs a claimed name)
// match day: 403 not_in_match; 409 no_room, help_open; 503 room_unavailable (+ retryAfter)
export type TourError =
  | "bad_name"
  | "bad_tag"
  | "bad_colour"
  | "bad_player_name"
  | "bad_gid"
  | "duplicate_player"
  | "too_many_players"
  | "rules_not_accepted"
  | "bad_role"
  | "bad_contact"
  | "bad_text"
  | "not_signed_in"
  | "not_captain"
  | "not_found"
  | "not_free_agent"
  | "name_taken"
  | "name_reserved"
  | "tag_taken"
  | "colour_taken"
  | "already_on_team"
  | "unknown_player"
  | "closed"
  | "still_open"
  | "expired"
  | "team_full"
  | "captain_entry"
  | "claimed"
  | "already_claimed_in_event"
  | "conflict"
  | "not_in_match"
  | "no_room"
  | "help_open"
  | "help_closed"
  | "desktop_required"
  | "room_unavailable"
  | "bad_captain"
  | "self_link"
  | "last_manager"
  | "not_claimed"
  | "account_required"; // a guest signs up for an event of accounts only

// ---- past events, team pages, replays (the platform's TournamentHistory.cs) ---------------

// GET /v1/tournaments/history?page=&pageSize= (finished events, newest first; pageSize at most 50)
export interface HistoryEventRow {
  event: TournamentSummary;
  historical: boolean; // from the archive
  dateDoubtful: boolean;
  runnerUp: TeamRef | null;
  championSlug?: string | null; // the team pages of the final's teams (absent from an older platform)
  runnerUpSlug?: string | null;
  replayMatches?: number; // the event's matches with replays
}

export interface HistoryPage {
  events: HistoryEventRow[];
  page: number;
  pageSize: number;
  total: number;
}

// an event team's persistent team (its page: /v1/tournaments/teams/{slug})
export interface TeamIdentityLink {
  teamId: string;
  identityId: string;
  slug: string;
  name: string;
  mark: string | null;
}

export interface HistoryPlayer {
  rosterEntryId: string;
  rounds: number | null; // the rounds this name played in the event's recordings (null: the roster is not from them)
}

export interface HistoryTeamView {
  teamId: string;
  place: number | null; // 1 champion, 2 the final's loser, else the archive's place
  rosterSource: string | null; // "recordings" (who played), "challenge board" or "express table" (who signed up), null: none
  players: HistoryPlayer[];
}

export interface MatchReplayCount {
  matchId: string;
  recordings: number;
  rounds: number;
}

// an archive event's own part of the event view
export interface HistoryView {
  dateOnly: boolean; // only the day is known: startsAt is noon UTC of it
  dateDoubtful: boolean;
  dateNote: string | null; // why the date is not sure (the archive's words, English)
  source: string | null; // the wiki pages the event came from
  note: string | null; // the organisers' fixes
  teams: HistoryTeamView[];
  replays: MatchReplayCount[];
}

export interface ReplayRound {
  n: number; // the room's round serial in the recording (chat.jsonl's `round`)
  game: number; // the game of the recording's series (1, 2, ...): warm-ups and restarts count
  fileUrl: string | null; // the round file, root-relative (null: none)
  partial: boolean; // the recording holds only part of the round
  // what its game was: a warm-up, a game of the match, a game stopped and played
  // again, a game after the match, another match; null: the archive does not say
  role?: GameRole | null;
  matchGame?: number | null; // the game of the match (1, 2, ...) when role is "match"
  // how the round ended: a winner, the match ended in it, an admin stopped it, no winner, the
  // recording ends in it; null: the archive does not say
  end?: RoundEnd | null;
}

export type RoundEnd = "win" | "match" | "reset" | "none" | "cut";

export type GameRole = "warmup" | "match" | "restart" | "after" | "other";

export interface ReplayRecording {
  key: string;
  confidence: "high" | "medium" | string;
  startsLate: boolean;
  endsEarly: boolean;
  clientVersion: string | null;
  recordedAt: number | null;
  chatUrl: string | null; // JSON lines (ChatLine)
  // every published round (compact) and the chat in one file (platform/replayPack.ts); null or
  // missing: none, the rounds' own files then
  packUrl?: string | null;
  // fetched only when one of its rounds is asked for (a clip's whole round): not read ahead, not queued
  later?: boolean;
  rounds: ReplayRound[];
  // the match's game wins this recording shows (its match games only), the match's side a and b;
  // null: not known
  winsA?: number | null;
  winsB?: number | null;
  complete?: boolean; // the recording holds the match up to the game that decided it
}

// GET /v1/tournaments/{slug}/matches/{id}/replays
export interface ReplayIndex {
  matchId: string;
  recordings: ReplayRecording[];
}

// a line of a recording's chat.jsonl
export interface ChatLine {
  session: number;
  clock: number; // the recording's clock
  round: number; // the round serial
  t: number; // the round's game time (replayState().gameTime)
  kind: string; // "chat", "console", "center"
  text: string;
  player?: number;
  scope?: number;
}

export interface TeamNameView {
  name: string;
  from: number;
  to: number | null;
}

export interface EventRef {
  slug: string;
  name: string;
  number: number | null;
  startsAt: number;
}

export interface TeamAccolades {
  titles: EventRef[];
  finals: EventRef[]; // a group's page: GroupFinal
  eventsPlayed: number;
  bestPlace: number | null;
}

export interface PastPlayer {
  name: string; // a screen name as written (no accounts)
  events: number;
  lastEventAt: number;
  bySquad?: Record<string, number>; // a group's page: events on each squad (SquadRecord slug)
}

export interface TeamResult {
  event: EventRef;
  matchId: string;
  label: string;
  opponentName: string | null;
  opponentSlug: string | null;
  seriesFor: number;
  seriesAgainst: number;
  result: "win" | "loss" | "draw";
  squad?: string; // a group's page: the squad that played (SquadRecord slug)
}

// GET /v1/tournaments/teams/{slug|id}
export interface TeamPage {
  id: string;
  slug: string;
  name: string;
  mark: string | null;
  colour: string | null;
  colour2: string | null;
  owned: boolean; // player accounts own the team
  reserved: boolean; // the name is reserved for it
  fromHistory: boolean;
  names: TeamNameView[];
  accolades: TeamAccolades;
  pastPlayers: PastPlayer[];
  recentResults: TeamResult[];
  // groups: one clan's squads (a clan's Alpha and Beta) under its main team's page.
  // A squad's page names its group; the group's page has its squads, and then its accolades, finals,
  // players and results are the group's (its own and every squad's). Absent: no group.
  group?: TeamGroupRef | null;
  squads?: SquadRecord[] | null;
  together?: number; // the group's page: events in which two or more of its squads played
}

export interface TeamGroupRef {
  slug: string; // the group's page (its main team's)
  name: string;
  squads: { slug: string; name: string }[]; // the group's other squads
}

// a squad's line on its group's page; the group's own team is one of them when it played itself
export interface SquadRecord {
  slug: string;
  name: string;
  from: number; // its first and last events (unix seconds)
  to: number;
  eventsPlayed: number;
  titles: number;
  finals: number;
  bestPlace: number | null;
}

// on a group's page each final, result and player carries its squad (a SquadRecord slug)
export interface GroupFinal extends EventRef {
  squad: string;
  won: boolean;
}

// ---- Fort4all (players sign up alone; the top-rated players captain; a snake draft) ----

// a sign-up the organizer added (a pasted list): my name, free to claim
export interface SignupClaim {
  id: string;
  name: string;
  position: number;
}

// the tronstats.gg Fortress "overall" ladder rank as one number (tronstats' TotalLp), or the organizer's
export interface Rating {
  value: number; // the sort key
  rank: string; // "Gold", "Master", "Unranked"
  division: string | null; // "II"
  lp: number;
  provisional: boolean;
  byOrganizer: boolean; // typed by the organizer
}

export interface Signup {
  id: string;
  name: string;
  position: number; // 1-based place in sign-up order
  checkedIn: boolean;
  status: "in" | "reserve"; // by the cut now
  captain: boolean; // a captain of the draft, else a captain if the draft started now
  rating: Rating | null;
  claimed: boolean; // a player holds it (false: the organizer added it)
  claimPending?: boolean; // a player asked for it (THAT'S ME on a name that is not theirs); the organizer decides
  // (1v1); absent from an older platform
  seed?: number | null; // after the draw the seed, else the seed the player would have now
  subNumber?: number | null; // 1: the first sub (status "reserve")
  avatarUrl?: string | null; // the player's picture, served by us; null: none, or turned off
}

// who plays: whole teams of teamSize in sign-up order; before check-in closes every sign-up counts,
// after it only the checked-in ones
export interface Cut {
  basis: "signups" | "checked_in";
  counted: number;
  teamSize: number;
  teams: number;
  playing: number;
  nextTeamAt: number | null; // counted needed for one more team (null at the event's cap)
  locked: boolean; // the draft started
}

export interface DraftPick {
  n: number; // 1-based, overall
  round: number; // 1-based
  teamId: string;
  signupId: string | null; // null: not made yet
  by: "captain" | "organizer" | "auto" | null;
  at: number | null;
}

export interface Draft {
  state: "live" | "paused" | "done";
  teamSize: number;
  captains: { signupId: string; teamId: string; order: number }[]; // order: 1-based place in round 1
  picks: DraftPick[]; // every slot of the snake, made or not, in pick order
  onClock: { n: number; teamId: string; since: number; deadline?: number | null } | null; // null: paused or done
  pickSeconds?: number | null; // the time per pick (null or 0: no limit); the platform picks the top of the pool after it
  pool: string[]; // sign-ups still to pick, rating order
  reserve: string[]; // checked-in sign-ups past the cut, sign-up order
}

// POST /v1/tournaments/{slug}/signups
export interface SignupBody {
  name: string;
  gid?: string;
  contact?: string;
}

// GET and PUT /v1/me/discord-messages
export interface DiscordMessagesState {
  available: boolean; // the bot works and my account has a Discord login
  wanted: boolean;
  chosen: boolean; // I said yes or no before; false: the page asks
  refused: boolean; // Discord did not let the last message through
}

// my THAT'S ME on a pasted name that is not mine: it waits for the organizer
export interface ClaimRequest {
  signupId: string;
  name: string;
  position: number;
}
