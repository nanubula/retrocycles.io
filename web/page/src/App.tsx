// The play page. One fixed viewport: the client's canvas at the bottom (index.html),
// the queue (.frame) over it, the chosen mode (.stage) or the
// Profile stage (from the chip) over that, the game frame on top while a game runs.
// The page's own state is small: which tile has the focus, which mode is grown, the
// note under a tile, the server list's cursor, whether the Profile is up; the session
// state itself is the client's (useClient), never copied, and who is signed in is the
// platform store's (platform/session.ts, usePlatform).
import { useCallback, useEffect, useLayoutEffect, useMemo, useRef, useState } from "react";
import { useClient } from "./aa/useClient";
import { t, useLang } from "./i18n";
import type { Aa, AaConsoleEvent, AaHandshakeEvent, AaMoveEvent, AaPlayer, SessionState, ServerEntry } from "./aa/types";
import { Chip } from "./components/Chip";
import { ConductLine, DocsLine, conductLineSeen, markConductLineSeen } from "./components/Docs";
import { KEYS_LINE_MS, KeysLine, countKeysLine, keysLineWanted } from "./components/KeysLine";
import { Training } from "./components/Training";
import { Profile, type ProfileHandle, type ProfileIntent, type ProfileView } from "./components/Profile";
import type { PlateColour } from "./components/profile/colour";
import { MatchSummary, XpLine } from "./components/Rewards";
import { OfferPanel } from "./components/Offer";
import { stripColors } from "./components/Colored";
import { LEFT_FRESH_MS, withoutLeft, type LeftRoom } from "./platform/leftRoom";
import { AuthPrompt } from "./components/AuthPrompt";
import { ChatOverlay, type ChatOverlayHandle, type ChatTab, type PanelView, type Settings } from "./components/ChatOverlay";
import { useChat } from "./chat/useChat";
import { beginSession, logInput, logNote } from "./chat/log";
import { audible, useChatUnread, type ChatStore } from "./chat/store";
import { watchChatOnlyWhenTyping } from "./chat/onlyWhenTyping";
import { GameFrame } from "./components/GameFrame";
import { Settings as SettingsSheet, type SettingsHandle, type SettingsPreview } from "./components/Settings";
import { SettingsCell } from "./components/SettingsCell";
import type { TabId } from "./settings/schema";
import { useSettingsStore } from "./settings/store";
import { useMyControls } from "./settings/useMyControls";
import { useConfigSync } from "./settings/useConfigSync";
import { laneOf, swatch, type CardSocial, type GameMenuHandle, type MenuDirect } from "./components/GameMenu";
import { Stage, type StageBox } from "./components/Stage";
import type { ServerBrowserHandle } from "./components/ServerBrowser";
import { Strip, type Note } from "./components/Strip";
import { Friends, type FriendDuel, type FriendsHandle } from "./components/Friends";
import { FriendsCell, MessagesCell } from "./components/FriendsCell";
import { NewsCell, NewsPanel } from "./components/NewsBell";
import { markNewsSeen, refreshNews, settleNews, useNews } from "./platform/news";
import { ChatDock, type ChatDockHandle } from "./components/ChatDock";
import { nicknameWhere, useServerNicknames, useTronstatsNames, type NicknameWhere } from "./platform/nicknames";
import { friendsAccount, friendsOn, mutesOn, refreshFriends, refreshFriendsSoon, refreshMutes, setMute, socialText, socialText as messageText, useFriends, useMutes, useRoomPlayers } from "./platform/friends";
import { askFriend, getCommunityOtp, getFriendLogin, getLinkedIds, getServerNicknames, reportPresence, sendMessage, setPlayAs } from "./platform/client";
import { friendStateOf, handleOfLogin, loginOfName, oldIdOfLogin, reachOfRoom, type FriendReach } from "./platform/cardFriend";
import { COMMUNITY_LOGIN_KEY, PENDING_MS, answerFor, asksFor, communityChoiceOf, communityLoginOf, joinLoginWanted, keptAnswerFor, loginLineOf, loginNameOf, ownAuthorityRequest, playAsWanted, refusedLoginStep, teamAgainWanted, teamStepOf, type PendingLogin } from "./platform/communityLogin";
import { plainGid } from "./platform/gameNames";
import { hostLog, onMessage, useConversations, useEventStream, useUnread } from "./platform/messages";
import { directEntry, note as chatNote } from "./chat/sort";
import type { FriendInfo, LinkedIdInfo, PageState } from "./platform/types";
import { configText, playerColor, signedInName } from "./player";
import { isMe } from "./chat/sort";
import type { ChatSocial } from "./chat/useChat";
import { focusableIn, isTextField, moveFocus, wouldWrap } from "./keyboard";
import { HINT_ACTIONS, dropMouseCamera, dropStockF8, embedKeys, raiseSoundSources, hintItems, moveOffOldDefaults, type HintItem } from "./keys";
import { embedSoundOff } from "./embedSound";
import { MODES, isQuick, modeForBoard, modeIndex, quickModeId, setFortress, setPrivateRooms, setRecentGames, setTournaments, type Mode } from "./modes";
import { boardRetryDelay, discordJoinable, invitedServer, loadKeptBoard, loadServers, serverCode, signalUrl, storeKeptBoard } from "./servers";
import { Banned, banText, iceOptionsFor, loginTokenFor, myInviteCode, platformState, platformUnreachable, refreshPlatformUser, subscribePlatform } from "./platform/session";
import { checkConnection, useOffline, worksOffline } from "./offline";
import { usePlatformRetry } from "./platform/usePlatformRetry";
import { noteWebRtcBlocked, noteWebRtcWorked, webRtcBlocked } from "./platform/webrtcFallback";
import { NOTE_MAX, REASONS, reportsOffered, sendReport, type ReasonId, type ReportResult, type ReportTarget, type RoomLine } from "./platform/reports";
import { DUEL_ARRIVE_MS, FindFailure, copyText, findRoom, giveBackSeat, inviteLink, keepLinkOpen, livePlayers, platformServers, preferredRegion, privateRoomLink, privateRoomTicket, privateRoomsEnabled, quickPlayEnabled, readInvite, readPrivateInvite, regionLatencies, type FindingPhase, type JoinTarget } from "./platform/quickplay";
import { blockChallenges, challengesBlocked, duelFailText, msOf, nudgeDuels, setChallenges, setDuelName, unblockChallenges, useDuelSettings, useDuels } from "./platform/duels";
import { PlatformError, acceptDuel, cancelDuel, createDuel, declineDuel, getAccount, goDuel, laterDuel } from "./platform/client";
import { alertArrival, arrivalChirp, flashTitle, primeAlerts, stopFlash, setUnreadBadge } from "./alerts";
import { DuelPanel, type DuelLine } from "./components/Duel";
import { DuelRoom, REMATCH_CLOSED } from "./components/DuelRoom";
import { ConnectAttempt, claimOpened, clientError, countMatch, countRound, deviceClass, endGame, flush, noteAction, reasonOf, sampleGame, setScreen, sinceNavigation, startGame, track, type ConnectMode } from "./platform/analytics";
import { usePlatform } from "./platform/usePlatform";
import { MoveFailure, findMoveSeat, foreignMove, moveLine, moveReason } from "./platform/moves";
import { DIRECT_OFFERED, directReportsOffered, isBlocked, readConnectLink, sendDirectReport, throughGateway, type DirectLine } from "./platform/direct";
import { addressText, signalHost } from "./directAddress";
import { MoveAsk, type MoveAskLine } from "./components/MoveAsk";
import { TeamBar, type TeamChoice, type TeamStep } from "./components/TeamBar";
import { PICK_SLOW_MS, pickByLine, pickByList, pickByTeams, pickDone, pickOf, teamGame, type TeamPick } from "./teamPick";
import type { AaTeam } from "./aa/types";
import { useRewards } from "./platform/useRewards";
import { progressionOn, progressionOwner, refreshProgression, useProgression, xpText } from "./platform/progression";
import { usePlayer } from "./player";
import { CLIP_EMBED, DISCORD, EMBED, INVITE_CODE, WEBSOCKET_TRANSPORT, fullPageLink, pageRoot, readPlayLink } from "./links";
import { sharedTokenOf } from "./platform/playerReplays";
import { clipTokenOf } from "./platform/clips";
import { pickupIdOf, withoutMoment } from "./platform/pickupModel";
import { listenForDesktopLinks } from "./platform/desktopLinks";
import { appOfferOf } from "./platform/desktopLinksModel";
import { appChoice, setAppChoice } from "./settings/appChoice";
import { AppChoice } from "./components/AppChoice";
import type { AppInvite } from "./platform/desktopLinksModel";
import { DISCORD_PLATFORM, DISCORD_SHARED_LINK, DISCORD_SHARED_ROOM, discordInvite, discordPresence, openOutside, useDiscord } from "./discord";
import { DiscordTogether, EmbedPlay, FullGameCell, FullscreenCell, fullscreenOffered } from "./components/Embed";
import { gameDrawsFeed, pageMetersAvailable, touchPrimary, useCompact, useGameHud } from "./compact";
import { useClassicKillFeed, useHudStyle, useKillFeed } from "./settings/hudStyle";
import { desktopCanPlay, hostAppReady, hostClipNote, hostConsoleNote, hostHasClipViewer, hostMenu, hostMenuBack, hostOpenClips, hostUpdateRejoinTaken, isDesktop, isTooOldReason, keepHostContext, onHostUpdate, partIsPage, resumeHostContext } from "./aa/host/interface";
import { DESKTOP_DEVICE_PAGE, DESKTOP_RETURN } from "./platform/desktopSignIn";
import { DesktopDevice } from "./components/DesktopDevice";
import { DesktopReturn } from "./components/DesktopReturn";
import { QuitAsk } from "./components/QuitAsk";
import { StaffNoticeView, useStaffNotices } from "./components/StaffNotice";
import { DesktopTooOldNotice, DesktopUpdateNotice } from "./components/DesktopUpdate";
import { DesktopCrashNotice } from "./components/DesktopCrash";
import { CycleHud } from "./components/CycleHud";
import { GameFeed } from "./components/GameFeed";
import { RespawnCountdown } from "./components/RespawnCountdown";
import { DeathNote } from "./components/DeathNote";
import type { LeaderboardsHandle } from "./components/Leaderboards";
import type { PlayerInput } from "./platform/tournamentTypes";
import type { TournamentsHandle } from "./components/tournaments/Tournaments";
import { LIVE_SOURCE, type TourView, desktopDownloadUrl, laneLine, useTourEvent, withAfterJoin, onDesktop, readTournamentLink, syncTourPath, tourErrorOf, tourViewOfPath, tournamentsOn, laneEventOf, useTournamentList } from "./platform/tournaments";
import { useWinners } from "./platform/useWinners";
import { RELAY_TRIES, RELAY_WELL_MS, isClientExit, isPutOut, joinFailText, keepAutoLogin, keptAutoLogin } from "./platform/watch";
import { newerBuild } from "./platform/pageBuild";
import { JoinFailed, WatchDelayLine } from "./components/JoinFailed";
import { homeCorner } from "./platform/winners";
import { WinnersPanel } from "./components/tournaments/Winners";

import { aaReplayEngine, type GraphicsSettings } from "./platform/replay";
import type { RecentGamesHandle } from "./components/RecentGames";
import { lastEndedRound, recordOn, setRecordOn, useLocalRecorder, useRecordPrefs } from "./platform/localGames";
import { addDraft, setLiveClipHandler } from "./platform/liveClips";
import { useHeldGame } from "./platform/heldGame";
import type { ClipGame } from "./platform/heldModel";
import { clipBefore, clipKey } from "./platform/clipPrefs";
import { clipPress, pickupServerMode, pressNames, type ClipSay } from "./platform/clipsModel";
import { refreshServerGames, roomsRecord } from "./platform/playerReplays";
import { ClipNote, CLIP_NOTE_MS } from "./components/ClipNote";
import { clipNoteText } from "./platform/clipNote";
import { clipsOffered } from "./clipViewer";
import { fold, inMatchRoom, isFolded, matchOver, nextMatchHere, panelOf, pickPanel, readyKey, type Folds, type Where } from "./platform/matchDay";
import { useMatchDay } from "./platform/useMatchDay";
import { MatchReady, YourMatch, YourMatchChip, matchSub } from "./components/tournaments/YourMatch";
import { ReadyCheck } from "./components/tournaments/ReadyCheck";
import { READY_OFF, readyPressed, readyStep, type ReadyState } from "./platform/readyCheck";
import { AnnounceNotice } from "./components/tournaments/Announce";
import { DISMISSED_KEY, dismiss, noticeOf, parseDismissed, type Dismissed } from "./platform/announce";
import { SCORE_TABS, Scoreboard, type ScoreTab } from "./components/Scoreboard";
import { HomeScoreBar, TourScoreBug, TourScoreboard } from "./components/TourBoard";
import { featuredMatch, tourBoard, watchable, type BoardView } from "./platform/tourBoard";
import { boardSorts, leaderboardsOn, readLastBoard, readMyPlaces, saveLastBoard, useBoardList, useBoardSorts, useLeaderboardBaseline, useMatchTally, useRoomBoard } from "./platform/leaderboards";
import type { MyPlace } from "./platform/types";
import { onScoreKey } from "./scoreKeys";
import { TouchControls } from "./components/TouchControls";
import { MenuCell } from "./components/MenuCell";
import { rowLayout, useTouchLayout } from "./touchLayout";
import { HomeScreenHint, homeScreenHintSeen } from "./components/HomeScreenHint";
import { CookieBanner, useCookieBanner } from "./components/CookieBanner";
import { lowGraphics, usePagePaused, useHomeReel } from "./components/homeReel/useHomeReel";
import { HomeReelLine } from "./components/homeReel/HomeReelLine";
import { useYearReady } from "./components/yearReady/useYearReady";
import { YearCell, YearShow } from "./components/yearReady/YearReady";
import { playedOnDevice, yearName } from "./components/yearReady/whose";
import { useHomeBackground } from "./platform/home";
import { setMenuBackground, useMenuBackground } from "./settings/menuBackground";
import { escapeInFullscreen, toggleFullscreen, fullscreenOnPlay, iphoneSafari, nudgeScroll, standalone } from "./fullscreen";
import { BugReport } from "./components/BugReport";
import { noteScreen, record, screenWhy, screenWhyForget, watchPage } from "./bugs/watch";
import { serverOf } from "./bugs/recorder";

const EMPTY_BOX: StageBox = { x: 0, y: 0 };

// an emailed account link (public/account/*/index.html forwards
// /account/verify-email?userId=&token= to /?account=verify-email&userId=&token=):
// read once and removed from the address bar and the history at once, so the token
// is not left behind; the Profile stage opens with it once the page is ready
function readAccountLink(): ProfileIntent | null {
  const query = new URLSearchParams(location.search);
  const kind = query.get("account");
  if (kind !== "verify-email" && kind !== "reset-password") return null;
  const userId = query.get("userId") || "";
  const token = query.get("token") || "";
  query.delete("account");
  query.delete("userId");
  query.delete("token");
  const rest = query.toString();
  history.replaceState(history.state, "", location.pathname + (rest ? "?" + rest : "") + location.hash);
  return userId && token ? { kind, userId, token } : null;
}

// the team choice (TeamBar.tsx): the server's words when it keeps a player off the teams for their access level
// (language/english_base.txt player_teamchanges_accesslevel), and when a login went through (login_message)
const NO_PLAY_ACCESS = /access level is not high enough to play/i;
const LOGGED_IN = /has been logged in as/i;
// how long a player is in a community room before the bar asks (the server teams most players itself)
const TEAM_BAR_AFTER_MS = 4000;
// how long the note after "Hide highlights" stays (where to turn them on again)
const REEL_HID_NOTE_MS = 6000;
// a refused name's note on the home screen, after its sheet closed
const NAME_NOTE_MS = 6000;
// the servers where the player chose JUST WATCH (their signalling or udp:// URLs)
// GO TO MATCH's or WATCH's target: what TRY AGAIN asks for again
type MatchJoinTarget = Extract<JoinTarget, { match: unknown } | { watch: unknown }>;

// an official room (platform login) runs our server, which carries UTF-8 chat; any other server gets the game's Latin-1
// (what it cannot hold goes as '?'). A match watched is in our room or our relay, though with no login
function oursIs(server: ServerEntry): { utf8: boolean; official: boolean } {
  const utf8 = !!server.tourWatch || (!!server.platformLogin && !!server.serverId);
  return { utf8, official: utf8 && !server.direct };
}

const TEAM_WATCH_KEY = "rc.teams.watch";
function loadTeamWatch(): ReadonlySet<string> {
  try {
    const v: unknown = JSON.parse(localStorage.getItem(TEAM_WATCH_KEY) ?? "[]");
    return new Set(Array.isArray(v) ? v.filter((x): x is string => typeof x === "string") : []);
  } catch {
    return new Set();
  }
}
function storeTeamWatch(urls: ReadonlySet<string>, key = TEAM_WATCH_KEY): void {
  try {
    localStorage.setItem(key, JSON.stringify([...urls].slice(-200)));
  } catch {
    // private mode: for this run only
  }
}
// the servers that said they let only logged-in players play (NO_PLAY_ACCESS): the connecting screen waits for the login
// at the next join (its login step), and the team step says LOG IN when it does not go through
const TEAM_LOGIN_KEY = "rc.teams.login";
// the servers that said they check no global IDs (NO_GLOBAL_ID): no login at a join there
const TEAM_NO_LOGIN_KEY = "rc.teams.noGlobalId";
const NO_GLOBAL_ID = /global id not available|does not support authentication/i;
function loadTeamLogin(key = TEAM_LOGIN_KEY): Set<string> {
  try {
    const v: unknown = JSON.parse(localStorage.getItem(key) ?? "[]");
    return new Set(Array.isArray(v) ? v.filter((x): x is string => typeof x === "string") : []);
  } catch {
    return new Set();
  }
}
// a login that the page started and that did not end (no "logged in" line, no failure): the team step comes anyway
const JOIN_LOGIN_MS = 15000;
// and at least this long after the last /login the page sent
const JOIN_LOGIN_SENT_MS = 8000;
const LOGIN_FAILED = /login failed|logins with the same account/i;

// how often a network game's ping is read for play_stats
const PING_SAMPLE_MS = 3000;
// how long `playing` may wait for its first round and the sync before the game is shown anyway
const ROUND_WAIT_MS = 15000;
// Quick Play's way around a room that does not answer (a wedged signalling server):
// the signalling must answer the offer within SIGNAL_STALL_MS (a live room does in well under a
// second), and a connect that fails before the login asks for another room, MAX_REROUTES times
const SIGNAL_STALL_MS = 8000;
const MAX_REROUTES = 2;
// a Direct Connect that has not got through its signalling or its ICE by then is given up, and
// the page says why in plain words
const DIRECT_STALL_MS = 20000;
// how long a server's question to move the player elsewhere stays up unanswered (then: stay)
const MOVE_ASK_MS = 30000;
// a bare flag: this browser's game name was checked once for an account name a sign-in had copied
const ACCOUNT_NAME_DROPPED_KEY = "rc.accountNameDropped";

// "Your match" folded to its chip, per match and state, for the tab's session
const MATCH_FOLDS_KEY = "rc.matchFolds";

function readMatchFolds(): Folds {
  try {
    const raw: unknown = JSON.parse(sessionStorage.getItem(MATCH_FOLDS_KEY) ?? "{}");
    if (!raw || typeof raw !== "object") return {};
    return Object.fromEntries(Object.entries(raw as Record<string, unknown>).filter((e): e is [string, string] => typeof e[1] === "string"));
  } catch {
    return {};
  }
}

// the announcements closed, per event: kept across loads
function readDismissed(): Dismissed {
  try {
    return parseDismissed(localStorage.getItem(DISMISSED_KEY));
  } catch {
    return {};
  }
}

function saveDismissed(d: Dismissed) {
  try {
    localStorage.setItem(DISMISSED_KEY, JSON.stringify(d));
  } catch {
    /* private mode: it may show again */
  }
}

function saveMatchFolds(folds: Folds) {
  try {
    sessionStorage.setItem(MATCH_FOLDS_KEY, JSON.stringify(folds));
  } catch {
    /* storage off: the fold lasts for this page only */
  }
}

// the states in which scene(k) is allowed (API.md: from idle, disconnected, scene)
// the focus out of a sheet that closes: its field's blur commits what was typed there (the name)
function blurInside(sheet: string): void {
  const active = document.activeElement as HTMLElement | null;
  if (active && document.getElementById(sheet)?.contains(active)) active.blur();
}

function canScene(s: SessionState): boolean {
  return s === "idle" || s === "disconnected" || s === "scene";
}

// keys the home screen, the stages and the sheets use themselves
const PAGE_KEYS = new Set(["Enter", " ", "Escape", "Tab", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight", "/"]);

// one of player 1's turn keys, for first_turn: read at the press, not when the game started, since
// the player may change the keys in the game's settings while playing (only until the first turn)
function isTurnKey(aa: Aa | null, code: string): boolean {
  try {
    return !!aa
      ?.getBindings()
      .some((b) => b.player === 1 && b.code === code && (b.action === "CYCLE_TURN_LEFT" || b.action === "CYCLE_TURN_RIGHT"));
  } catch {
    return false;
  }
}

export function App() {
  // the page re-renders in a newly chosen language (i18n/index.ts); everything below follows App
  useLang();
  const canvas = useMemo(() => document.getElementById("canvas") as HTMLCanvasElement | null, []);
  const client = useClient(canvas);
  // the flight recorder of a bug report (bugs/watch.ts): the page's keys, buttons and display, in memory only
  useEffect(() => watchPage(canvas), [canvas]);
  // REPORT A PROBLEM's panel (BugReport.tsx), from the game's menu or the Settings sheet
  const [bugOpen, setBugOpen] = useState(false);
  // the player's words in it, kept when the panel closes (an Esc loses nothing) until a report is sent
  const [bugDraft, setBugDraft] = useState("");
  const openBugReport = useCallback((from: string) => {
    record("note", "bug report panel opened from the " + from);
    setBugOpen(true);
  }, []);
  const { aa, phase, state, scene, error, menuPresses, menuBack, menuAct, chatPresses, chatPrefill, chatHandover, consolePresses, rounds, players, lineup, auth, scores } = client;
  const platform = usePlatform();
  // a staff warning no room showed: asked at start and at each sign-in, shown outside a game (StaffNotice.tsx)
  const staffNotice = useStaffNotices(platform);
  // the desktop client with no network connection (offline.ts): Training and the settings work, the rest says it needs the internet.
  // A platform that gave no answer at the start is asked again when the connection is back, and from time to time while it is
  const offline = useOffline();
  const offlineRef = useRef(offline);
  offlineRef.current = offline;
  usePlatformRetry(offline, platform.mode);
  // the platform's friends: the friends cell, the panel, the card's ADD FRIEND
  const friendsLive = friendsOn(platform);
  const player = usePlayer(aa, platform.mode === "platform" ? platform.apiUrl : null);
  const discord = useDiscord();
  // the Settings sheet edits the game config itself (settings/store.ts)
  const settingsStore = useSettingsStore(aa);
  // the settings profiles and My controls: the profile that was on, and the game's CONTROL_n keys; before the
  // account sync, which reads MAIN's values past a profile
  useMyControls(aa, phase === "ready", settingsStore);
  // a registered player's settings follow the account (settings/configSync.ts); guests and signed-out players stay local
  useConfigSync(aa, phase === "ready", platform.mode === "platform" ? platform.apiUrl : null, platform.mode === "platform" ? platform.user : null, settingsStore);
  // the account's event stream (messages, friend changes) and the unread count
  useEventStream();
  const unreadMessages = useUnread();
  const friendsList = useFriends();
  // the bell (features.news): the posts staff sent to every player, and its panel
  const news = useNews();
  const [newsUp, setNewsUp] = useState(false);

  const [servers, setServers] = useState<ServerEntry[]>([]);
  const [serversLoaded, setServersLoaded] = useState(false);
  // the Server Browser: whether servers.json could be read, and when it last was
  const [serversOk, setServersOk] = useState(true);
  // (the platform's list kept from earlier in the tab's session shows at once, with its time: servers.ts loadKeptBoard)
  const [serversAt, setServersAt] = useState<number | null>(() => loadKeptBoard()?.at ?? null);
  // the board's own list: the platform's (GET /v1/servers: what each server answered last);
  // null: servers.json, as Quick Play reads it
  const [boardList, setBoardList] = useState<ServerEntry[] | null>(() => loadKeptBoard()?.list ?? null);
  const boardListRef = useRef(boardList);
  boardListRef.current = boardList;
  // the board's list came from the platform in this page load (a list kept from before a reload does not count)
  const boardFresh = useRef(false);
  const browserRef = useRef<ServerBrowserHandle>(null);
  const boardsRef = useRef<LeaderboardsHandle>(null);
  const toursRef = useRef<TournamentsHandle>(null);
  const gamesRef = useRef<RecentGamesHandle>(null);
  // the mode that put the player in the room they play now (Recent games names a session's mode by it)
  const roomMode = useRef<Mode | null>(null);
  // the Leaderboards page's PLAY: Quick Play (the board's own mode) once its stage has closed
  const [quickNext, setQuickNext] = useState<Mode | null>(null);
  const [focused, setFocused] = useState(0);
  // the focused line's index, for a change of the list (modes.ts setPrivateRooms) outside a render
  const focusedRef = useRef(0);
  focusedRef.current = focused;
  const [mode, setMode] = useState<Mode | null>(null); // the grown tile
  const [shown, setShown] = useState<Mode | null>(null); // what the stage renders; outlives mode by the shrink
  const [stageOpen, setStageOpen] = useState(false);
  const [box, setBox] = useState<StageBox>(EMPTY_BOX);
  const [sub, setSub] = useState("");
  const [note, setNote] = useState<Note | null>(null);
  // the desktop game's quit question (QuitAsk.tsx): Esc on the home screen with nothing else open
  const [quitAsk, setQuitAsk] = useState(false);
  const [menuOpen, setMenuOpen] = useState(false);
  const dockUnread = unreadMessages;
  // the messages cell stands while the account has any conversation (the way back to them), its count while unread
  const storedConversations = useConversations();
  // unread messages in front of the page's title ("(2) Retrocycles"): a background tab says so
  useEffect(() => setUnreadBadge(unreadMessages), [unreadMessages]);
  const hasConversations = storedConversations.length > 0 || unreadMessages > 0;
  const dockFriends = friendsList;
  const [sessionName, setSessionName] = useState("");
  // the Profile stage: `profile` is it up (like `mode`), `profileOpen` the travel done
  // (like `stageOpen`), `profileShown` rendered, outliving `profile` by the shrink
  const [profile, setProfile] = useState(false);
  const [profileOpen, setProfileOpen] = useState(false);
  const [profileShown, setProfileShown] = useState(false);
  // the Friends panel: the same three phases, from its own status cell
  const [friendsUp, setFriendsUp] = useState(false);
  const [friendsOpen, setFriendsOpen] = useState(false);
  const [friendsShown, setFriendsShown] = useState(false);
  // the Settings sheet: the same three phases, from its status cell (or the Esc
  // menu's SETTINGS lane in a game); its open tab, for the scene behind it
  const [settingsUp, setSettingsUp] = useState(false);
  // a room refused this desktop client for an old release: the update notice shows (DesktopUpdate.tsx)
  const [tooOld, setTooOld] = useState(false);
  // the room that refused: "update and restart" hands it to the new release, which comes back to it (HostUpdateStatus.rejoin)
  const tooOldRejoin = useRef("");
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [settingsShown, setSettingsShown] = useState(false);
  const [settingsTab, setSettingsTab] = useState<TabId | null>(null);
  // the tab Settings opens on when something sent the player to a row there (the Profile's CUSTOM colour)
  const [settingsStart, setSettingsStart] = useState<TabId | null>(null);
  const [settingsPreview, setSettingsPreview] = useState<SettingsPreview>({ camera: false, glance: false, course: 0, zone: false });
  const [accountLink, setAccountLink] = useState<ProfileIntent | null>(() => readAccountLink());
  // Quick Play through the platform: the finding step (null in community mode) and the room it found
  const [finding, setFinding] = useState<FindingPhase | null>(null);
  // my invite link left open to play meanwhile (Challenge a Friend's PLAY WHILE YOU WAIT): its
  // arrival comes over the game or the home screen (GO TO 1V1 / NOT NOW)
  const [openInvite, setOpenInvite] = useState<{ code: string; link: string; until: number } | null>(null);
  const [inviteCopied, setInviteCopied] = useState(0);
  const [quickRoom, setQuickRoom] = useState("");
  // the game runs on a server that logged the player in through the platform: its rounds
  // earn XP (platform/useRewards.ts)
  const [rewardGame, setRewardGame] = useState(false);
  // the Profile opened on a view other than home ("save your progress" in the match summary)
  const [profileStart, setProfileStart] = useState<ProfileView | null>(null);
  // the code of conduct in one line over the game: the first chat in an official room
  const [conductLine, setConductLine] = useState(false);
  // the room the game runs in when it is an official one (platform login): its server id,
  // for reports (the platform attaches that room's chat)
  const [roomServerId, setRoomServerId] = useState<string | null>(null);
  // the leaderboard Quick Play said the room counts on, by the room's server id
  const [saidBoard, setSaidBoard] = useState<{ serverId: string; board: string | null } | null>(null);
  // a ban the platform answered a connect with (shown in the open stage), "" for none
  const [ban, setBan] = useState<string | null>(null);
  // the server id of the room the game runs in, official or not: the invite link's room
  const [gameServerId, setGameServerId] = useState<string | null>(null);
  const [nickWhere, setNickWhere] = useState<NicknameWhere | null>(null); // where the platform asks the server's names (platform/nicknames.ts)
  // the tournament match the running game was joined for (GO TO MATCH), else null
  const [tourGame, setTourGame] = useState<string | null>(null);
  // the tournament match the running game watches (WATCH LIVE), else null: the spectator's board and score bug
  const [tourWatch, setTourWatch] = useState<{ slug: string; matchId: string } | null>(null);
  // the invite code of the server the game runs on (servers.ts serverCode): any listed server
  const [gameCode, setGameCode] = useState<string | null>(null);
  // an invite link's room (?join=), joined once the page is ready
  // a ?join= link, or inside Discord a share link's room (discord.ts DISCORD_SHARED_ROOM)
  const [joinRoom, setJoinRoom] = useState<string | null>(() => readInvite() ?? DISCORD_SHARED_ROOM);
  // a private room's invite link (?duel=<code>), joined once the page is ready
  const [joinPrivate, setJoinPrivate] = useState<string | null>(() => readPrivateInvite());
  // the invite code of the private room the game runs in (its link replaces the room's ?join= one)
  const [privateCode, setPrivateCode] = useState<string | null>(null);
  // Quick Play once the page is ready: the /play link (?play), the embed's PLAY pressed while loading,
  // or a Discord launch (straight into a game; leaving it lands on the menu) unless a share link names a room
  const [playNow, setPlayNow] = useState(() => readPlayLink() || (DISCORD && !DISCORD_SHARED_ROOM && !DISCORD_SHARED_LINK));
  // iPhone Safari: the way to full screen, Add to Home Screen (HomeScreenHint), until put away
  const [homeHint, setHomeHint] = useState(() => !EMBED && iphoneSafari() && !standalone() && !homeScreenHintSeen());
  // Google Analytics' cookie question (googleTag.ts), in the hint's place while it is up
  const cookieBanner = useCookieBanner();
  // how many play now (GET /v1/live), by menu line: Quick Play's and Fortress's own modes
  const [live, setLive] = useState<Partial<Record<Mode, number | null>>>({});
  // the keys line at the start of the first games (KeysLine.tsx)
  const [keysLine, setKeysLine] = useState<HintItem[] | null>(null);
  // the Training screen over the paused local game (components/Training.tsx)
  const [trainingUp, setTrainingUp] = useState(false);
  // the chat overlay's tab (kept from game to game), whether its panel is open and on which
  // view (a chat tab, or the Console)
  const [chatTab, setChatTab] = useState<ChatTab>("all");
  const [chatOpen, setChatOpen] = useState(false);
  // a line the desktop client's own chat handed over (useClient chatHandover) is open
  const [handoverLine, setHandoverLine] = useState(false);
  const [chatView, setChatView] = useState<PanelView>("all");
  // the room carries UTF-8 chat (an official room): Korean, Chinese, Japanese
  const [chatUtf8, setChatUtf8] = useState(false);

  const stripRef = useRef<HTMLElement>(null);
  // the grown mode for callbacks made before it rendered (a connect started by select())
  const modeRef = useRef<Mode | null>(null);
  modeRef.current = mode;
  const chipRef = useRef<HTMLButtonElement>(null);
  const profileRef = useRef<ProfileHandle>(null);
  const friendsRef = useRef<FriendsHandle>(null);
  const dockRef = useRef<ChatDockHandle>(null);
  const friendsCellRef = useRef<HTMLButtonElement>(null);
  const settingsRef = useRef<SettingsHandle>(null);
  const settingsCellRef = useRef<HTMLButtonElement>(null);
  const newsCellRef = useRef<HTMLButtonElement>(null);
  const menuRef = useRef<GameMenuHandle>(null);
  // the desktop client's own Esc menu (src/tron/gHudMenu.h) opened a part of this menu, or Settings: the view it opens
  // on, and the lane Esc goes back to in the game's menu (hostMenuBack)
  const menuDirect = useRef<MenuDirect | null>(null);
  const menuBackTo = useRef<{ act: string; id: number } | null>(null);
  // the lane the menu opens on next (laneOf): the one the player left it by
  const menuFocus = useRef<string | null>(null);
  const chatRef = useRef<ChatOverlayHandle>(null);
  // a friend's room to join once the page is back on the home screen (JOIN from inside a game
  // leaves first), and the spectator switch for the next game and what it was before
  // where to go once this game is left: a room, a friend, a duel, or plain Quick Play (a duel room's QUICK PLAY)
  const [pendingJoin, setPendingJoin] = useState<JoinTarget | { quick: true } | null>(null);
  // for the end of a game: a leave on the way to a join (a friend, a duel, a match) does not go back to the Server Browser
  const pendingJoinRef = useRef(pendingJoin);
  pendingJoinRef.current = pendingJoin;
  // the duel room's opponent by the name they play under (its VS card), while in a duel's room
  const [duelWith, setDuelWith] = useState<string | null>(null);
  const spectateNext = useRef(false);
  const spectatorBefore = useRef<string | null>(null);
  // a watch (tourWatch) also turns the game's own login off (AUTO_LOGIN_1): what it was
  const autoLoginBefore = useRef<string | null>(null);
  // the relays the watch under way could not use, and when its game showed (the count starts again after a good while)
  const relaysFailed = useRef<string[]>([]);
  const watchShownAt = useRef<number | null>(null);
  // a tournament match's join (GO TO MATCH, WATCH) that failed, or a client that ended it: plain words, TRY AGAIN, RELOAD
  // when the site has a newer build of the page (JoinFailed.tsx)
  const [joinFail, setJoinFail] = useState<{ text: string; target: MatchJoinTarget; newer: boolean } | null>(null);
  // the server the game runs on (set by connect): its signalling URL, whether it is one of our
  // rooms, its entry (a Direct Connect's info). A server that is not ours gets the page's chat
  // filter and its reports, and its moves are checked
  const [roomFrom, setRoomFrom] = useState<{ url: string; official: boolean; entry: ServerEntry } | null>(null);
  const roomFromRef = useRef(roomFrom);
  // the room the player just left, and the names this computer plays under in the room now: the board takes them out
  // of that room's line for a minute, as its own poll is behind (platform/leftRoom.ts)
  const leftRoom = useRef<LeftRoom | null>(null);
  const roomNames = useRef<string[]>([]);
  const [, setLeftTick] = useState(0);
  if (roomFrom) {
    const mine = players.filter((p) => p.local).map((p) => p.name);
    if (mine.length) roomNames.current = mine;
  }
  roomFromRef.current = roomFrom;
  // a move such a server asked for to another host: the player answers it (MoveAsk), never the page
  const [moveAsk, setMoveAsk] = useState<{ kind: "ask"; move: AaMoveEvent; until: number } | { kind: "note"; text: string; until: number } | null>(null);
  // a Direct Connect given up by the page: the stage it stood at
  const directStalled = useRef<string | null>(null);
  // ?connect=host:port: the Server Browser with the address filled and the warning up
  const [connectLink, setConnectLink] = useState<{ address: string; warn: boolean } | null>(() => {
    const address = readConnectLink();
    return address ? { address, warn: true } : null;
  });
  const clearConnectLink = useCallback(() => setConnectLink(null), []);
  // an invite link (?join=, ?connect=) opened in a desktop computer's browser: the app or the browser first (AppChoice);
  // the link's join waits until the visitor chose the browser
  const [appOffer, setAppOffer] = useState<string | null>(() => {
    // the website's invite choice (settings/appChoice.ts): "browser" once the visitor chose ALWAYS PLAY IN THE BROWSER
    const always = appChoice() === "browser";
    const invite = joinRoom ? { join: joinRoom } : connectLink ? { connect: connectLink.address } : null;
    return appOfferOf(invite, INVITE_CODE, { browser: !isDesktop() && !EMBED, computer: deviceClass() === "desktop", always });
  });
  const playInBrowser = useCallback((always: boolean) => {
    if (always) setAppChoice("browser");
    setAppOffer(null);
  }, []);
  // the Tournaments page: the platform's; a Tournaments path or ?tournament= / ?team= link opens it
  // on that view once the page is ready
  const toursLive = tournamentsOn(platform);
  const tourSource = LIVE_SOURCE;
  // the page's acts that can put the caller on a team read match day's list again at once
  const matchDayRefresh = useRef<() => void>(() => {});
  const pageTourSource = useMemo(() => withAfterJoin(tourSource, () => matchDayRefresh.current()), [tourSource]);
  const [tourLink, setTourLink] = useState(() => readTournamentLink());
  // a replay share link: Recent games' share view once the page is ready;
  // inside Discord a launch's custom_id "replay-<token>" (discord.ts DISCORD_SHARED_LINK)
  const [sharedReplay, setSharedReplay] = useState<string | null>(() =>
    DISCORD ? (DISCORD_SHARED_LINK?.kind === "replay" ? DISCORD_SHARED_LINK.token : null) : EMBED ? null : sharedTokenOf(location.pathname)
  );
  // a clip's link: the same, on the clip; also the clip card's player (CLIP_EMBED) and
  // a Discord launch's "clip-<token>"
  const [sharedClip, setSharedClip] = useState<string | null>(() =>
    DISCORD ? (DISCORD_SHARED_LINK?.kind === "clip" ? DISCORD_SHARED_LINK.token : null) : CLIP_EMBED ?? (EMBED ? null : clipTokenOf(location.pathname))
  );
  // a pickup match's link (/pickup/<id>): Replays on that match in the viewer; null once it plays
  const [sharedMatch, setSharedMatch] = useState<string | null>(() => (DISCORD || EMBED ? null : pickupIdOf(location.pathname)));
  const sharedOpened = useRef(false);
  // the replay viewer's player: the client's once it is ready;
  // replayOwned: a replay holds the client (the transitions below leave it to the viewer)
  const replayOwned = useRef(false);
  const tourEngine = useMemo(
    () => (aa && phase === "ready" ? aaReplayEngine(aa, { began: () => void (replayOwned.current = true), idle: () => void (replayOwned.current = false) }) : null),
    [aa, phase]
  );
  const tourStart: TourView = tourLink ?? { kind: "hub" };
  const tourList = useTournamentList(toursLive, toursLive ? tourSource : null);
  const laneEvent = laneEventOf(tourList);
  // the panel open now (for handlers that must not take the focus from it), and where the
  // focus was when the Console opened over the home screen (it goes back there)
  const chatOpenRef = useRef(false);
  // the chat seen up to (the newest line's id when the panel last opened or closed), and the newest
  // now: the touch controls' chat cell shows a dot for chat that came in since
  const [chatSeen, setChatSeen] = useState(0);
  const lastChatId = useRef<() => number>(() => 0);
  const consoleReturn = useRef<HTMLElement | null>(null);
  const frameRef = useRef<HTMLElement>(null);
  const leaving = useRef(false);
  // bumped by every connect and every back-out: a connect still waiting for its
  // login token / ICE servers is dropped when the player left meanwhile
  const connectSeq = useRef(0);
  const sceneStarted = useRef(false);
  // the seat Quick Play holds for us until the login went through (given back when the
  // connection fails or the player backs out before), and the running search
  const seat = useRef<string | null>(null);
  const findAbort = useRef<AbortController | null>(null);
  // a Quick Play pick (not an invite, a friend's room or a server of the browser): the rooms
  // that did not answer so far, which the next ask avoids; the seat's room; and whether the
  // page itself ended a connect whose signalling never answered
  const reroute = useRef<{ avoid: string[]; tries: number; mode: Mode } | null>(null);
  const seatRoom = useRef<string | null>(null);
  const stalled = useRef(false);
  // usage events (platform/analytics.ts; nothing is sent without a platform): the connect
  // attempt in progress, the mode of the game being played, the first Play press, the
  // player's turn keys and whether the first turn was reported, the rounds counted so far
  const attempt = useRef<ConnectAttempt | null>(null);
  const playMode = useRef<"quick" | "browser" | "local" | null>(null);
  const firstPlayAt = useRef<number | null>(null);
  const firstTurnSent = useRef(false);
  const inMatch = useRef(false);
  const roundsCounted = useRef(0);
  // the region of the room Quick Play placed us in (play_stats); none for the server browser
  const playRegion = useRef<string | null>(null);
  // Esc stepping back through the Profile over a running game also reaches the game as its
  // menu key (menuOpen): that press must not open the menu
  const profileEscAt = useRef(-1000);
  const loadReported = useRef(false);
  const sceneReported = useRef(false);
  // a move to another room (the room's `move` event, API.md "Moves"): `leaving` until the old
  // session ended, then `joining` (the seat, the connect) until the game runs there. While it
  // is set, the end of the old session is no failure: no note, the stage stays
  // foreign: the move of a server that is not ours, to the entry the page itself made for it (no platform seat)
  const moving = useRef<{ move: AaMoveEvent; phase: "leaving" | "joining"; at: number; foreign: ServerEntry | null } | null>(null);

  // ---- what the page shows ------------------------------------------------------

  // the home menu's list of segments plays on the replay player: to the rest of the page that is the scene
  const [reelHeld, setReelHeld] = useState(false);
  const reelOwned = useRef(false);
  const real: SessionState = state ? (reelHeld && state.state === "replay" ? "scene" : state.state) : "idle";
  const session: SessionState = real;
  // the player's invite code on the room's INVITE link (platform/session.ts myInviteCode), asked once a
  // network game is on; the link works without it
  const [myInvite, setMyInvite] = useState<string | null>(null);
  useEffect(() => {
    if (real !== "playing" || !gameCode) return;
    let live = true;
    void myInviteCode().then((code) => {
      if (live) setMyInvite(code);
    });
    return () => {
      live = false;
    };
  }, [real, gameCode]);
  // a network game shows once there is something to see: `playing` comes while the canvas is
  // still black (a room that was empty wakes up and builds the round, then the client syncs
  // to it, "Syncing with server..."), so the connecting screen stays up until the session's
  // first `round` "started" and the game timer synced (getState().synced, polled: no event),
  // or ROUND_WAIT_MS at most. Once shown it stays shown for the session
  const sessionLive = real === "connecting" || real === "syncing" || real === "fetching" || real === "playing";
  const roundsBefore = useRef(rounds.started);
  const roundsNow = useRef(rounds.started);
  roundsNow.current = rounds.started;
  useEffect(() => {
    if (!sessionLive) roundsBefore.current = rounds.started;
  }, [sessionLive, rounds.started]);
  const [gameShown, setGameShown] = useState(false);
  // a room's message of the day (the API's `message` event) is not held on the connecting screen
  //; the client prints it to the console too, so
  // it reaches the chat overlay's lines like any server line
  // the desktop client: a page that came back into a running game has nothing to wait for
  const connectedHere = useRef(false);
  useEffect(() => {
    setGameShown(false);
    if (real !== "playing" || !aa) return;
    if (isDesktop() && !connectedHere.current) {
      setGameShown(true);
      return;
    }
    const since = performance.now();
    const t = window.setInterval(() => {
      const ready = roundsNow.current > roundsBefore.current && aa.getState().synced;
      if (!ready && performance.now() - since < ROUND_WAIT_MS) return;
      window.clearInterval(t);
      setGameShown(true);
    }, 50);
    // the desktop client draws a room's message of the day itself, full screen (and "Waiting for real players..." after
    // it): the connecting screen gives way to it rather than standing over it
    const off = isDesktop()
      ? aa.on("message", () => {
          window.clearInterval(t);
          setGameShown(true);
        })
      : null;
    return () => {
      window.clearInterval(t);
      off?.();
    };
  }, [real, aa]);
  // the desktop client logs in to a server that said it lets only logged-in players play (joinLogin, below): the
  // connecting screen stays, on its login step, until the login ends
  const [joinHold, setJoinHold] = useState(false);
  const inGame = (session === "playing" && gameShown && !joinHold) || session === "local";
  // the Server Browser's page is up (not a connect from it, not a ban): the status bar works over it
  // (the Leaderboards page stands in the same frame: the status bar works over it too)
  const serversPage =
    (mode === "browser" || mode === "boards" || mode === "tours" || mode === "games") && !ban && !inGame && !(session === "connecting" || session === "syncing" || session === "fetching" || session === "playing");

  // the bell: put away when a game starts; asked again when the player comes back from one
  useEffect(() => {
    if (inGame) setNewsUp(false);
    else void refreshNews();
  }, [inGame]);
  // the server's password request (AuthPrompt.tsx) until it is answered here or the session
  // ends; it takes the menu's place, once the game shows (it lives in the game frame)
  const [answered, setAnswered] = useState<typeof auth>(null);
  // a request being answered with the account's one-time password: no prompt meanwhile
  const [autoAuth, setAutoAuth] = useState<typeof auth>(null);
  // when the player last typed /login (chat or Console): a request soon after is theirs; one
  // the server sends unasked is confirmed first (AuthPrompt.tsx)
  const loginTypedAt = useRef(0);
  // the name that /login asked for (loginNameOf), if any: a kept password answers at once only for that name
  const loginWanted = useRef<string | null>(null);
  const noteLogin = (text: string) => {
    if (!/^\s*\/login(\s|$)/i.test(text)) return;
    loginTypedAt.current = Date.now();
    loginWanted.current = loginNameOf(text);
  };
  const authAsked = useMemo(() => !!auth && (auth.asked === true || Date.now() - loginTypedAt.current < 60000), [auth]);
  const authUp = !!auth && auth !== answered && auth !== autoAuth && session === "playing" && inGame;
  const answerAuth = (run: () => void, request: typeof auth = auth) => {
    run();
    setAnswered(request);
    canvas?.focus({ preventScroll: true });
  };
  useEffect(() => {
    if (authUp) setMenuOpen(false);
  }, [authUp]);
  const loading = phase === "loading";
  // what plays behind the home menu: the platform names it (GET /v1/home, asked once the scene draws)
  const homeBg = useHomeBackground(!!scene && phase === "ready" && !EMBED && !DISCORD);
  const menuBg = useMenuBackground();
  // "Hide highlights" pressed: where to turn them on again, said for a few seconds in the line's place
  const [reelHidNote, setReelHidNote] = useState(false);
  useEffect(() => {
    if (!reelHidNote) return;
    const timer = window.setTimeout(() => setReelHidNote(false), REEL_HID_NOTE_MS);
    return () => window.clearTimeout(timer);
  }, [reelHidNote]);
  const pagePaused = usePagePaused();
  // the bare home screen: no stage, no sheet, no game, nothing on its way
  const bareHome =
    !mode && !stageOpen && !inGame && !loading && !finding && !pendingJoin && !tourLink && !profile && !settingsUp &&
    !((sharedReplay || sharedClip || sharedMatch) && !sharedOpened.current) && (real === "scene" || real === "idle" || real === "disconnected");
  // the year review is ready: said once on the grid behind the menu, then a cell in the status bar. A new visitor gets the cell alone
  const [yearWho, setYearWho] = useState<{ handle: string | null; api: string | null } | null>(null);
  const year = useYearReady({
    who: EMBED || DISCORD ? null : yearWho, // (in another site's frame: nothing of it, the cell neither)
    everyone: !EMBED && !DISCORD && platform.mode === "platform",
    bare: bareHome && phase === "ready" && !newsUp && !friendsUp && !cookieBanner && !EMBED && !DISCORD,
    grid: !!aa && !lowGraphics(aa)
  });
  const reel = useHomeReel({
    aa,
    before: year.before,
    ready: phase === "ready",
    bg: homeBg,
    allowed: !DISCORD && !EMBED && menuBg === "highlights" && !!aa && !lowGraphics(aa),
    active: bareHome,
    paused: pagePaused,
    began: () => {
      reelOwned.current = true;
      setReelHeld(true);
    }
  });
  // a game or the replay viewer takes the client: the list gives it back first
  const reelFree = useRef(reel.free);
  // the list still holds the client (its replay, or one being put on): read by the state machine below
  const reelHolds = useRef(reel.holds);
  reelHolds.current = reel.holds;
  reelFree.current = reel.free;
  const loadFraction = phase === "ready" ? 1 : client.loadFraction ?? 0.05;
  const resource = session === "fetching" ? state?.resource ?? null : null;
  // the keys the connecting screen names, read from the key map when a stage opens
  const stageKeys = useMemo(() => (aa && shown ? hintItems(aa) : []), [aa, shown]);

  // ---- helpers ------------------------------------------------------------------

  const showNote = useCallback((text: string, quiet: boolean, tile: number) => {
    setNote({ text, quiet, tile });
  }, []);

  const playScene = useCallback(
    (k: number) => {
      if (!aa || !canScene(real) || reelOwned.current) return;
      aa.scene(k);
    },
    [aa, real]
  );

  const focusTile = useCallback(
    (i: number, moveDom: boolean) => {
      if (mode) return;
      i = Math.max(0, Math.min(MODES.length - 1, i));
      setFocused(i);
      if (moveDom) {
        const tile = stripRef.current?.children[i] as HTMLElement | undefined;
        tile?.focus({ preventScroll: true });
      }
      playScene(MODES[i].scene);
    },
    [mode, playScene]
  );

  // offline on the home screen: the focus goes to Training, so that Enter plays at once
  useEffect(() => {
    if (!offline || mode || loading) return;
    const at = MODES[focusedRef.current];
    if (at && worksOffline(at.mode)) return;
    const i = modeIndex("local");
    if (i >= 0) focusTile(i, true);
  }, [offline, mode, loading, focusTile]);

  // what a watch turned off goes back: the spectator switch and the game's own login. At the end of a game, and on every
  // way out of an ask that never came to a game (it failed, the player backed out, the connect was refused)
  const restoreWatched = useCallback(() => {
    if (!aa) return;
    if (autoLoginBefore.current !== null) {
      aa.setConfig("AUTO_LOGIN_1", autoLoginBefore.current);
      autoLoginBefore.current = null;
      keepAutoLogin(null);
    }
    if (spectatorBefore.current !== null) {
      aa.setConfig("SPECTATOR_MODE_1", spectatorBefore.current);
      spectatorBefore.current = null;
    }
  }, [aa]);
  // the same, only while no game runs (a game in progress restores at its own end)
  const restoreWatchedOutOfGame = useCallback(() => {
    if (aa && canScene(aa.getState().state)) restoreWatched();
  }, [aa, restoreWatched]);

  const closeStage = useCallback(() => {
    setStageOpen(false);
    setMenuOpen(false);
    setMode(null);
    setFinding(null);
    setBan(null);
  }, []);

  // a Play press: the first one starts the "since Play" clock of first_turn
  const pressed = useCallback(() => {
    if (firstPlayAt.current === null) firstPlayAt.current = performance.now();
  }, []);

  // a connect attempt (Quick Play, or a server of the browser): play_pressed, then its stages
  // viaSocket: it goes over the signalling WebSocket, WebRTC having failed on this tab (Quick
  // Play asks for such a room then; a server of the browser says so in its lobby)
  const startAttempt = useCallback(
    (mode: ConnectMode, viaSocket = mode === "quick" && webRtcBlocked() && !WEBSOCKET_TRANSPORT) => {
      attempt.current?.fail("cancelled"); // an earlier one that never ended
      if (mode !== "quick") reroute.current = null; // a server of the browser is that one server (analytics' "quick" is any Quick Play mode)
      pressed();
      playRegion.current = null;
      const a = new ConnectAttempt(mode, viaSocket ? "websocket" : undefined);
      attempt.current = a;
      return a;
    },
    [pressed]
  );

  // the seat was not used: free it now (the platform would after 30 s); `failed`: the room
  // could not be reached, which the platform counts toward skipping it
  const dropSeat = useCallback((failed = false) => {
    findAbort.current?.abort();
    findAbort.current = null;
    const id = seat.current;
    seat.current = null;
    seatRoom.current = null;
    if (id) void giveBackSeat(id, failed);
  }, []);

  // the move is over: its usage event, and the page is itself again
  const endMove = useCallback((result: "arrived" | "failed" | "cancelled") => {
    const m = moving.current;
    if (!m) return;
    moving.current = null;
    document.documentElement.dataset.move = "";
    document.documentElement.dataset.moveResult = result;
    track("move_result", { reason: moveReason(m.move.reason), result, ms: performance.now() - m.at });
  }, []);

  // what the page holds about the room it plays in. On the desktop client the game keeps a copy: the webview closes in a
  // classic game, and the page that comes back finds itself in the same room
  const noteRoom = useCallback((server: ServerEntry) => {
    setSub(stripColors(server.name));
    setSessionName(stripColors(server.name));
    beginSession(stripColors(server.name));
    // a match watched has no login: no XP, no reports and no room list of the account's there
    const account = !!server.platformLogin && !server.tourWatch;
    setRewardGame(account && !!server.serverId);
    setRoomServerId(account && server.serverId ? server.serverId : null);
    setGameServerId(server.serverId || null);
    setNickWhere(nicknameWhere(server));
    setTourGame(server.tourJoin?.matchId ?? null);
    setTourWatch(server.tourWatch ?? null);
    // no INVITE into a match watched: the way in there is the match's page
    setGameCode(server.tourWatch ? null : serverCode(server.url));
    setPrivateCode(server.privateCode ?? null);
    if (!server.privateCode) setDuelWith(null);
    if (isDesktop()) {
      const { ticket: _single, ...kept } = server;
      keepHostContext(JSON.stringify(kept));
    }
  }, []);

  const connect = useCallback(
    (server: ServerEntry | undefined) => {
      if (!server) {
        showNote(t("home.note.noServer"), false, modeIndex("quick"));
        return;
      }
      noteRoom(server);
      connectedHere.current = true;
      const a = attempt.current && !attempt.current.done ? attempt.current : null;
      if (!aa) {
        a?.fail("error");
        showNote(t("home.note.notLoaded"), false, modeIndex("quick"));
        return;
      }
      // the desktop client plays over UDP: a private room's ticket, or a room known only by its wss:// address, has no way in
      if (isDesktop() && (server.privateCode || !desktopCanPlay(signalUrl(server)))) {
        console.info("desktop: no UDP path to " + (server.serverId ?? "the room"));
        a?.fail("refused");
        dropSeat();
        restoreWatchedOutOfGame();
        // the connecting screen closes, and the note goes under the tile that was pressed (Quick Play or Fortress)
        const pressedMode = modeRef.current;
        closeStage();
        showNote(server.privateCode ? t("home.note.desktopPrivate") : server.tourWatch ? t("tour.watch.desktopNoAddress") : t("home.note.desktopNoUdp"), false, pressedMode ? modeIndex(pressedMode) : modeIndex("quick"));
        return;
      }
      const { utf8, official } = oursIs(server);
      setChatUtf8(utf8);
      setRoomFrom({ url: server.url, official, entry: server });
      setMoveAsk(null);
      directStalled.current = null;
      // SPECTATE (a friend's room), a match or a relay of the board (watchOnly): watch this game; the switch persists as
      // SPECTATOR_MODE_1, so what it was goes back when the game ends
      if (spectateNext.current || server.tourWatch || server.watchOnly) {
        spectateNext.current = false;
        if (spectatorBefore.current === null) spectatorBefore.current = aa.getConfig("SPECTATOR_MODE_1")?.value ?? "0";
        aa.setConfig("SPECTATOR_MODE_1", "1");
      }
      // a match is watched with no login at all: not the game's own either
      if (server.tourWatch) {
        const auto = aa.getConfig("AUTO_LOGIN_1")?.value;
        if (auto && Number(auto) !== 0) {
          autoLoginBefore.current = auto;
          keepAutoLogin(auto);
          aa.setConfig("AUTO_LOGIN_1", "0");
        }
      }
      watchShownAt.current = null;
      aa.setChatUtf8?.(utf8);
      leaving.current = false;
      // the signalling stage counts from here: the login token and ICE servers are fetched first
      a?.begin("signalling");
      if (a) playMode.current = a.mode;
      const seq = ++connectSeq.current;
      // right before connecting, in parallel: a fresh login token for a server with
      // platform login, and the ICE servers (the platform's TURN relay with short-lived
      // credentials, else platform.json's static list). Either may be missing (community
      // mode, a failed fetch): the connect then goes ahead without it. Nothing is kept.
      // WebRTC failed on this tab before: a room that takes the game over its WebSocket goes that way
      // (never through the platform's signalling gateway: that would relay every packet)
      const viaSocket = webRtcBlocked() && server.lobby?.webSocket === true && !server.direct?.gateway;
      // a private room also needs its single-use ticket, which rides on the signalling URL
      // (the desktop client plays over UDP: no ICE servers)
      Promise.all([loginTokenFor(server), isDesktop() ? {} : iceOptionsFor(server.serverId, viaSocket), privateRoomTicket(server), reelFree.current()])
        .then(([loginToken, ice, ticket]) => {
          if (seq !== connectSeq.current) return;
          let url = signalUrl(server);
          // a ticket rides on the signalling URL only: the desktop client's UDP address takes none (the room admits a desktop
          // player by their roster gid), and "udp://host:port?ticket=..." is no address the client can play
          if (ticket && !url.startsWith("udp://")) url += (url.includes("?") ? "&" : "?") + "ticket=" + encodeURIComponent(ticket);
          // false + an `error` event when refused
          if (!aa.connect(url, { ...(loginToken ? { loginToken } : {}), ...ice })) {
            a?.fail("refused");
            restoreWatchedOutOfGame();
            return;
          }
          // a Quick Play room whose signalling never answers: end the connect here rather than
          // at the client's handshake timeout; the `disconnected` state asks for another room
          stalled.current = false;
          if ((reroute.current || server.tourWatch?.relay) && a)
            window.setTimeout(() => {
              if (seq !== connectSeq.current || a.done || a.current !== "signalling") return;
              if (aa.getState().state !== "connecting") return;
              console.info((server.tourWatch ? "watch: " : "quickplay: ") + (server.serverId ?? "the room") + " did not answer in " + SIGNAL_STALL_MS / 1000 + " s");
              stalled.current = true;
              screenWhy("home: the room did not answer in " + SIGNAL_STALL_MS / 1000 + " s", false, true);
              aa.disconnect();
            }, SIGNAL_STALL_MS);
          // a Direct Connect stuck at its signalling (the browser port closed) or its ICE (no path
          // between this network and the server): ended here, the stage named in the note
          if (server.direct && a)
            window.setTimeout(() => {
              if (seq !== connectSeq.current || a.done || aa.getState().state !== "connecting") return;
              directStalled.current = a.current ?? "signalling";
              console.info("direct: " + server.direct?.key + " stuck at " + directStalled.current + " after " + DIRECT_STALL_MS / 1000 + " s");
              screenWhy("home: Direct Connect stuck at " + directStalled.current, false, true);
              aa.disconnect();
            }, DIRECT_STALL_MS);
        })
        .catch((e) => {
          if (seq !== connectSeq.current) return;
          // the platform refused the login token: a ban in force for this room. No connect;
          // the open stage shows the reversed cell (until when and why) with the code of
          // conduct and the way to appeal
          a?.fail(e instanceof Banned ? "login_denied" : "error");
          restoreWatchedOutOfGame();
          endMove("failed");
          const grown = modeRef.current;
          const i = grown ? modeIndex(grown) : modeIndex("quick");
          dropSeat();
          if (e instanceof Banned && grown) {
            // the stage stays up and says so (Stage.tsx BanPane); Esc closes it as always
            setFinding(null);
            setBan(banText(e));
            return;
          }
          closeStage();
          showNote(String(e instanceof Error ? e.message : e), false, i);
          setFocused(i);
          window.setTimeout(() => {
            const tile = stripRef.current?.children[i] as HTMLElement | undefined;
            tile?.focus({ preventScroll: true });
            if (aa && canScene(aa.getState().state)) aa.scene(MODES[i].scene);
          }, 60);
        });
    },
    [aa, closeStage, dropSeat, restoreWatchedOutOfGame, showNote]
  );

  // Quick Play: with the platform's `features.quickplay`, the finding step asks it for a
  // room (retrying while every room is full, about a minute), then the usual connect;
  // otherwise (community mode) the first servers.json entry, as before. An invite link's
  // `room`: the servers.json entry with that server id, else a seat in exactly that room
  // through the platform; a room neither knows is a note under the queue. `line`: the menu line
  // pressed, Quick Play or one of its modes (Fortress); a reroute keeps its mode
  const quickPlay = useCallback((target: JoinTarget | null = null, again: { avoid: string[]; tries: number; mode: Mode } | null = null, line: Mode = "quick") => {
    const room = target && "room" in target ? target.room : null;
    // only a pick may go to another room: an invite or a friend's room is that one room
    reroute.current = target ? null : again ?? { avoid: [], tries: 0, mode: line };
    const qm = target ? "quick" : reroute.current?.mode ?? line;
    // a friend's room watched rather than played: the spectator switch for that game (connect)
    spectateNext.current = !!target && (("friend" in target && target.spectate) || "watch" in target);
    setJoinFail(null);
    const seq = ++connectSeq.current;
    const i = Math.max(0, modeIndex(qm));
    const a = startAttempt("quick");
    // a Discord launch starts before its sign-in is through: that is the first step shown
    if (DISCORD && platformState().mode === "loading") setFinding({ phase: "signing" });
    quickPlayEnabled().then(async (enabled) => {
      if (seq !== connectSeq.current) return;
      let listed = room ? invitedServer(servers, room) : undefined;
      let asked = target;
      // a code from the Server Browser: servers.json holds only part of the board. A room of ours
      // takes a seat through the platform, which knows it by its id; any other server is joined
      if (room && !listed) {
        const onBoard = invitedServer((await platformServers()) ?? [], room);
        if (seq !== connectSeq.current) return;
        if (onBoard?.serverId) asked = { room: onBoard.serverId };
        else listed = onBoard;
      }
      if (listed) {
        connect(listed);
        return;
      }
      if (!enabled && target && !("match" in target) && !("watch" in target)) {
        a.fail("error");
        closeStage();
        showNote(t("home.note.inviteNotHere"), false, i);
        return;
      }
      // a match's room comes from the match's join, Quick Play on or off
      if (!enabled && !(target && ("match" in target || "watch" in target))) {
        connect(servers[0]);
        return;
      }
      setFinding(target && "match" in target ? { phase: "asking", match: true } : target && "watch" in target ? { phase: "asking", watch: true } : { phase: "asking", invite: !!room });
      setQuickRoom("");
      if (target && "match" in target) setSub(target.match.sub);
      if (target && "watch" in target) setSub(target.watch.sub);
      const abort = new AbortController();
      findAbort.current = abort;
      a.begin("quickplay");
      findRoom(abort.signal, (phase) => {
        if (phase.phase === "asking") a.quickTry();
        if (phase.phase === "waiting" && phase.full) a.quickNoRoom();
        if (seq === connectSeq.current) setFinding(phase);
      }, asked, reroute.current?.avoid ?? [], quickModeId(qm))
        .then((found) => {
          if (!found) return; // backed out
          if (seq !== connectSeq.current) {
            void giveBackSeat(found.reservationId);
            return;
          }
          findAbort.current = null;
          seat.current = found.reservationId;
          seatRoom.current = found.server.serverId ?? null;
          const sid = found.server.serverId;
          setSaidBoard(sid && found.board !== undefined ? { serverId: sid, board: found.board } : null);
          setQuickRoom(found.roomId);
          a.quickResult("assigned", found.region);
          playRegion.current = found.region;
          a.ok("quickplay");
          connect(found.server);
          if (found.sub) setSub(stripColors(found.sub));
          if (found.server.privateCode) setDuelWith(found.opponent ? stripColors(found.opponent) : null);
        })
        .catch((e) => {
          if (seq !== connectSeq.current) return;
          findAbort.current = null;
          const giveup = e instanceof FindFailure && e.giveup;
          a.quickResult(giveup ? "giveup" : "error");
          a.fail(giveup && e.full ? "full" : "error");
          // the reversed cell under the queue names the step that failed
          closeStage();
          const said = e instanceof FindFailure && e.plain ? e.message : t("home.note.finding", { why: e instanceof Error ? e.message : String(e) });
          showNote(said, false, i);
          // the spectator switch was for the game that did not come, and not for the next one
          spectateNext.current = false;
          restoreWatchedOutOfGame();
          if (target && ("match" in target || "watch" in target)) setJoinFail({ text: e instanceof FindFailure && e.plain ? e.message : t("watch" in target ? "tour.watch.failed" : "tour.ym.err.notIn"), target, newer: false });
          setFocused(i);
          window.setTimeout(() => {
            const tile = stripRef.current?.children[i] as HTMLElement | undefined;
            tile?.focus({ preventScroll: true });
            if (aa && canScene(aa.getState().state)) aa.scene(MODES[i].scene);
          }, 60);
        });
    });
  }, [aa, closeStage, connect, restoreWatchedOutOfGame, servers, showNote, startAttempt]);

  // from the chip (home), or over a running game on one view only: "save your progress" in
  // the match summary opens the sign-up (a click the player chose; the game goes on beneath)
  const openProfile = useCallback(
    (view?: ProfileView) => {
      if (profile || loading) return;
      if (inGame ? !view : !!mode && !serversPage) return;
      setNote(null);
      setMenuOpen(false);
      setFriendsOpen(false);
      setFriendsUp(false);
      setSettingsOpen(false);
      setSettingsUp(false);
      setProfileStart(view ?? null);
      setProfile(true);
      requestAnimationFrame(() => requestAnimationFrame(() => setProfileOpen(true)));
    },
    [inGame, loading, mode, profile, serversPage]
  );

  // a sign-in a tournament's sign-up asked for: once it is done the sheet closes, and the sign-up is there again
  const signInReturns = useRef(false);

  const closeProfile = useCallback(() => {
    signInReturns.current = false;
    // the name typed in the plate is kept (it commits on blur): Esc and a close keep it, as Enter does
    blurInside("profile");
    setProfileOpen(false);
    setProfile(false);
    setProfileStart(null);
    // back to the game when it runs (the keys are its again), else to the chip
    window.setTimeout(() => {
      if (document.body.classList.contains("is-game")) canvas?.focus({ preventScroll: true });
      else chipRef.current?.focus({ preventScroll: true });
    }, 0);
  }, [canvas]);

  // the Friends panel, from its cell on the home screen (not over a game)
  const openFriends = useCallback(() => {
    if (friendsUp || loading || inGame || (mode && !serversPage)) return;
    // the two sheets share the right edge: one at a time
    if (profile) {
      setProfileOpen(false);
      setProfile(false);
      setProfileStart(null);
    }
    setNote(null);
    setSettingsOpen(false);
    setSettingsUp(false);
    setFriendsUp(true);
    requestAnimationFrame(() => requestAnimationFrame(() => setFriendsOpen(true)));
  }, [friendsUp, inGame, loading, mode, profile, serversPage]);

  // JOIN or SPECTATE a friend (the Friends panel, the in-game menu's Friends view): their room
  // through Quick Play (the platform finds it); from inside a game this one is left first
  const joinFriend = useCallback(
    (friend: FriendInfo, spectate: boolean) => {
      const target: JoinTarget = { friend: friend.user.userId, name: friend.user.name, spectate };
      setFriendsOpen(false);
      setFriendsUp(false);
      setMenuOpen(false);
      if (aa && (real === "playing" || real === "local" || real === "connecting" || real === "syncing" || real === "fetching")) {
        screenWhy("home: JOIN or SPECTATE a friend");
        leaving.current = true;
        if (real === "local") aa.stopLocal();
        else aa.disconnect();
      }
      setPendingJoin(target);
    },
    [aa, real]
  );

  const closeFriends = useCallback(() => {
    setFriendsOpen(false);
    setFriendsUp(false);
    window.setTimeout(() => friendsCellRef.current?.focus({ preventScroll: true }), 0);
  }, []);

  // MESSAGE in the Friends panel: the conversation in the chat dock, at the panel's left; on a
  // phone the panel fills the screen, so it closes first
  const openChat = useCallback((f: FriendInfo) => {
    if (window.matchMedia("(max-width: 760px)").matches) {
      setFriendsOpen(false);
      setFriendsUp(false);
    }
    dockRef.current?.open(f.user.userId);
  }, []);

  // the Settings sheet: from its cell on the home screen (the right edge, one sheet at a
  // time), or from the Esc menu in a game (the menu's place at the left)
  const openSettings = useCallback(() => {
    if (settingsUp || loading || !aa || (!inGame && mode && !serversPage)) return;
    if (profile) {
      setProfileOpen(false);
      setProfile(false);
      setProfileStart(null);
    }
    setFriendsOpen(false);
    setFriendsUp(false);
    setMenuOpen(false);
    setNote(null);
    setSettingsUp(true);
    requestAnimationFrame(() => requestAnimationFrame(() => setSettingsOpen(true)));
  }, [aa, inGame, loading, mode, profile, serversPage, settingsUp]);

  // the replay viewer's Graphics section: the same store as the Settings sheet (saved, synced); its "All
  // graphics settings" opens the sheet on GRAPHICS over the viewer
  const openGraphics = useCallback(() => {
    if (settingsUp || loading || !aa) return;
    setFriendsOpen(false);
    setFriendsUp(false);
    setMenuOpen(false);
    setNote(null);
    setSettingsStart("graphics");
    setSettingsUp(true);
    requestAnimationFrame(() => requestAnimationFrame(() => setSettingsOpen(true)));
  }, [aa, loading, settingsUp]);
  const tourGraphics = useMemo<GraphicsSettings | null>(
    () =>
      aa
        ? {
            get: (name) => {
              const v = settingsStore.get(name);
              return v.known ? v.value : null;
            },
            set: (name, value) => void settingsStore.set(name, value),
            openAll: openGraphics
          }
        : null,
    [aa, settingsStore, openGraphics]
  );

  // the cycle colour, which the Profile's swatch sets (the same COLOR_*_1 as Settings' PLAYER tab)
  const colourKnown = settingsStore.get("COLOR_R_1");
  const plateColour: PlateColour | null =
    colourKnown.known && colourKnown.writable
      ? {
          rgb: [Number(colourKnown.value) || 0, Number(settingsStore.get("COLOR_G_1").value) || 0, Number(settingsStore.get("COLOR_B_1").value) || 0],
          onPick: (rgb) => {
            settingsStore.setMany([
              ["COLOR_R_1", String(rgb[0])],
              ["COLOR_G_1", String(rgb[1])],
              ["COLOR_B_1", String(rgb[2])]
            ]);
            if (aa) document.documentElement.style.setProperty("--player", playerColor(aa));
          },
          onCustom: () => {
            setSettingsStart("player");
            openSettings();
          }
        }
      : null;

  // the bell's panel: opening it asks again and reads everything sent so far; closing settles the
  // rows' NEW marks and gives the focus back to the cell when the keys closed it
  const openNews = useCallback(() => {
    setNewsUp(true);
    void refreshNews().then(markNewsSeen);
    markNewsSeen();
  }, []);
  const closeNews = useCallback((focusCell: boolean) => {
    setNewsUp(false);
    settleNews();
    if (focusCell) newsCellRef.current?.focus({ preventScroll: true });
  }, []);

  // closing saves at once; in a game Esc goes back to the menu it came from
  const closeSettings = useCallback(
    (toMenu = false) => {
      // a field being edited (the player's name) commits on blur, which Esc or a press off the sheet does not give it
      blurInside("settings");
      setSettingsOpen(false);
      setSettingsUp(false);
      setSettingsStart(null);
      settingsStore.saveNow();
      window.setTimeout(() => {
        if (document.body.classList.contains("is-game")) {
          // the desktop client: Esc goes back to the Esc menu that is right now, the game's own or this one, on
          // SETTINGS (Settings may have put the chat or the HUD in the page, or taken them out); the game chooses
          if (toMenu && isDesktop()) {
            canvas?.focus({ preventScroll: true });
            hostMenuBack("settings", 0);
          } else if (toMenu) {
            menuFocus.current = laneOf("settings", 0);
            setMenuOpen(true);
          } else canvas?.focus({ preventScroll: true });
        } else settingsCellRef.current?.focus({ preventScroll: true });
      }, 0);
    },
    [canvas, settingsStore]
  );

  const select = useCallback(
    (m: Mode, room: JoinTarget | null = null) => {
      if (mode || profile || friendsUp || loading) return;
      selectNow(m, room);
    },
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [mode, profile, friendsUp, loading]
  );
  // the same without the "nothing else is up" check, for a stage the page itself brings back (the Server Browser
  // after a game joined from it, App's `disconnected`)
  const selectNow = useCallback(
    (m: Mode, room: JoinTarget | null = null) => {
      const i = modeIndex(m);
      if (i < 0) return; // a mode out of the queue (Ranked)
      // offline: only what works on this computer. The game looks at the connection again at once
      if (offlineRef.current && !worksOffline(m)) {
        checkConnection(m);
        return;
      }
      noteAction("menu-" + m);
      if (isQuick(m) || m === "custom" || m === "browser") roomMode.current = m;
      // a phone or tablet goes full screen where its browser allows (fullscreen.ts; from the press)
      if (isQuick(m) || m === "browser" || m === "local" || m === "custom") fullscreenOnPlay();
      const tile = stripRef.current?.children[i] as HTMLElement | undefined;
      if (tile) {
        // where the line sits now: the stage title travels from here (Stage.tsx)
        const r = tile.getBoundingClientRect();
        setBox({ x: r.left, y: r.top });
      }
      setNote(null);
      setSub("");
      setMode(m);
      setFocused(i);
      playScene(MODES[i].scene);
      requestAnimationFrame(() => requestAnimationFrame(() => setStageOpen(true)));

      if (isQuick(m)) quickPlay(m === "quick" ? room : null, null, m);
      // the private 1v1 sumo room: a new one, or the invite link's
      if (m === "custom") {
        track("play_pressed", { mode: "quick" });
        // the chirp of an arrival may play later without a press (alerts.ts); a new link
        // replaces one left open (the platform withdraws it)
        primeAlerts();
        if (!room) setOpenInvite(null);
        quickPlay(room && ("duel" in room || "duelRoom" in room) ? room : { duel: null });
      }
      if (m === "ranked") track("play_pressed", { mode: "ranked" });
      if (m === "local") {
        setSub(t("home.sub.local"));
        if (!aa) {
          showNote(t("home.note.notLoaded"), false, i);
          closeStage();
          return;
        }
        leaving.current = false;
        pressed();
        beginSession("training");
        track("play_pressed", { mode: "local" });
        playMode.current = "local";
        // the home menu's list gives the client back first (one of scene, replay, game)
        void reelFree.current().then(() => {
          if (!aa.startLocal()) closeStage(); // the refusal arrives as an `error` event
        });
      }
    },
    [aa, closeStage, friendsUp, loading, mode, playScene, pressed, profile, quickPlay, showNote]
  );
  const selectNowRef = useRef(selectNow);
  selectNowRef.current = selectNow;
  // a network session reached `playing` (its end puts the Console away)
  const sessionCameUp = useRef(false);

  useEffect(() => {
    if (!quickNext || mode) return;
    setQuickNext(null);
    select(quickNext);
  }, [quickNext, mode, select]);

  // why: the bug report's reason for the screen change (bugs/watch.ts screenWhy); a click's event is no reason
  const collapse = useCallback((why?: unknown) => {
    if (!mode) return;
    screenWhy(typeof why === "string" ? why : "home: back from the " + mode + " screen");
    noteAction("back");
    // a line the menu leaves out (Tournaments with no live or upcoming event, opened by its tab or a link) has
    // no tile: back lands on the first line
    const i = Math.max(0, modeIndex(mode));
    connectSeq.current++;
    dropSeat();
    endMove("cancelled");
    // backed out before the client had a session to end (finding a room, fetching the token):
    // the attempt ends here; with a session, its `disconnected` ends it
    const a = attempt.current;
    if (a && !a.done && !(real === "connecting" || real === "syncing" || real === "fetching" || real === "playing")) {
      if (a.current === "quickplay") a.quickResult("cancelled");
      a.fail("cancelled");
    }
    if (aa && (real === "connecting" || real === "syncing" || real === "fetching" || real === "playing")) {
      leaving.current = true;
      aa.disconnect(); // the `disconnected` state closes the stage
      return;
    }
    if (aa && real === "local") {
      leaving.current = true;
      aa.stopLocal();
      return;
    }
    // backed out with no session: an ask for another place to watch ends here
    if (aa && canScene(real)) restoreWatched();
    closeStage();
    window.setTimeout(() => {
      const tile = stripRef.current?.children[i] as HTMLElement | undefined;
      tile?.focus({ preventScroll: true });
    }, 0);
    setFocused(i);
    playScene(MODES[i].scene);
  }, [aa, closeStage, dropSeat, endMove, mode, playScene, real, restoreWatched]);

  // the old session ended: the seat in the target, then the usual connect. The stage shows
  // the Quick Play steps with the move's line; a failure is the usual note under Quick Play
  const followMove = useCallback(() => {
    const m = moving.current;
    if (!m) return;
    m.phase = "joining";
    document.documentElement.dataset.move = "joining";
    const seq = ++connectSeq.current;
    const abort = new AbortController();
    findAbort.current = abort;
    const line = moveLine(m.move, stripColors);
    setFinding({ phase: "asking" });
    findMoveSeat(m.move, abort.signal, m.foreign)
      .then((found) => {
        if (!found) return; // backed out
        if (seq !== connectSeq.current || moving.current !== m) {
          if (found.reservationId) void giveBackSeat(found.reservationId);
          return;
        }
        findAbort.current = null;
        seat.current = found.reservationId || null;
        setQuickRoom(found.roomId);
        playRegion.current = found.region || null;
        setFinding({ phase: "found", room: found.server.name });
        connect(found.server);
        setSub(line);
      })
      .catch((e) => {
        if (seq !== connectSeq.current) return;
        findAbort.current = null;
        endMove("failed");
        const i = modeIndex("quick");
        closeStage();
        showNote(t("home.note.moving", { why: e instanceof MoveFailure || e instanceof Error ? e.message : String(e) }), false, i);
        // Quick Play is one key away: its line has the focus
        setFocused(i);
        window.setTimeout(() => {
          const tile = stripRef.current?.children[i] as HTMLElement | undefined;
          tile?.focus({ preventScroll: true });
          if (aa && canScene(aa.getState().state)) aa.scene(MODES[i].scene);
        }, 60);
      });
  }, [aa, closeStage, connect, endMove, showNote]);

  const leaveGame = useCallback((why?: unknown) => {
    if (!aa) return;
    screenWhy(typeof why === "string" ? why : "home: game menu Leave");
    leaving.current = true;
    if (real === "local") aa.stopLocal();
    else aa.disconnect();
    setMenuOpen(false);
  }, [aa, real]);

  // the embed's way to the whole page opened its tab (the link itself does that): this room is
  // left, so the player does not hold a seat here while playing there
  const leaveForFullGame = useCallback(
    (e?: React.MouseEvent<HTMLAnchorElement>) => {
      // Discord's frame opens no tab itself: its own confirmation, then the browser
      if (DISCORD && e) {
        e.preventDefault();
        openOutside(e.currentTarget.href);
      }
      window.setTimeout(() => leaveGame("home: open the full game"), 0);
    },
    [leaveGame]
  );

  // the Server Browser's JOIN or SPECTATE
  const joinServer = useCallback(
    (server: ServerEntry, spectate: boolean) => {
      if (real !== "idle" && real !== "disconnected" && real !== "scene") return;
      spectateNext.current = spectate;
      noteAction(spectate ? "spectate" : "join");
      startAttempt("browser", webRtcBlocked() && !WEBSOCKET_TRANSPORT && server.lobby?.webSocket === true);
      connect(server);
    },
    [connect, real, startAttempt]
  );

  // the platform's list came: the board's, its time, and kept for the tab's session (servers.ts storeKeptBoard)
  const takeBoard = useCallback((listed: ServerEntry[]) => {
    const at = Date.now();
    boardFresh.current = true;
    setBoardList(listed);
    setServersAt(at);
    storeKeptBoard(listed, at);
  }, []);
  // the board's list read again (the Server Browser asks every 20 s while it is up, and on
  // REFRESH): the platform's when it keeps one, else servers.json
  const refreshServers = useCallback(() => {
    void platformServers().then((listed) => {
      if (listed) {
        takeBoard(listed);
        return;
      }
      // the platform did not answer this time: the board keeps the platform's last list (its time shows how old it
      // is) and does not change to servers.json, which only a page without a platform list uses
      if (boardListRef.current) return;
      setBoardList(null);
      return loadServers().then(({ list, ok }) => {
        setServers(list);
        setServersOk(ok);
        setServersLoaded(true);
        setServersAt(Date.now());
      });
    });
  }, [takeBoard]);

  // ---- effects ------------------------------------------------------------------

  useEffect(() => {
    loadServers().then(({ list, ok }) => {
      setServers(list);
      setServersOk(ok);
      setServersLoaded(true);
      // the board's time is its own list's while it has one
      if (!boardListRef.current) setServersAt(Date.now());
    });
  }, []);

  // the platform's list at the page load: again after a failure (no answer, the session not up yet), 2 s, 5 s, 10 s,
  // 20 s, then every 30 s for a while (servers.ts boardRetryDelay), and when the platform's state changes (the
  // session up, the platform reachable again) while there is none yet. A failure never takes a list away
  useEffect(() => {
    let stopped = false;
    let asking = false;
    let failures = 0;
    let timer = 0;
    const ask = () => {
      if (stopped || asking) return;
      asking = true;
      window.clearTimeout(timer);
      void platformServers().then((listed) => {
        asking = false;
        if (stopped) return;
        if (listed) {
          failures = 0;
          takeBoard(listed);
          return;
        }
        const wait = boardRetryDelay(++failures);
        if (wait !== null) timer = window.setTimeout(ask, wait);
      });
    };
    ask();
    const off = subscribePlatform(() => {
      if (!boardFresh.current) ask();
    });
    return () => {
      stopped = true;
      window.clearTimeout(timer);
      off();
    };
  }, [takeBoard]);

  // the client is ready: start the scene at the focused tile
  useEffect(() => {
    if (phase !== "ready" || !aa || !serversLoaded || sceneStarted.current) return;
    sceneStarted.current = true;
    aa.scene(MODES[focused].scene);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [phase, aa, serversLoaded]);

  // an invite link: once the page is ready, Quick Play into that room (the player clicked
  // the link to play there; the sound starts at the first key, as always)
  useEffect(() => {
    if (!joinRoom || phase !== "ready" || !aa || !serversLoaded || appOffer) return;
    setJoinRoom(null);
    window.setTimeout(() => select("quick", { room: joinRoom }), 0);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [joinRoom, phase, aa, serversLoaded, appOffer]);

  // "update and restart" from a room: this new release goes back to it once the page is ready. A failure shows its
  // usual note on the home screen
  const [rejoin, setRejoin] = useState<string | null>(null);
  useEffect(() => (isDesktop() ? onHostUpdate((s) => { if (s.rejoin) setRejoin(s.rejoin); }) : undefined), []);
  useEffect(() => {
    if (!rejoin || phase !== "ready" || !aa || !serversLoaded) return;
    const target = rejoin;
    setRejoin(null);
    hostUpdateRejoinTaken();
    console.info("desktop: back to " + target + " after the update");
    if (target.startsWith("room:")) setPendingJoin({ room: target.slice(5) });
    else if (target.startsWith("match:")) {
      const [slug, matchId, room] = target.slice(6).split("/");
      if (room === "active" || room === "main" || room === "backup") setPendingJoin({ match: { slug, matchId, room, sub: "" } });
    } else if (target.startsWith("udp://")) {
      const listed = servers.find((s) => signalUrl(s) === target);
      const address = target.slice(6);
      window.setTimeout(() => joinServer(listed ?? { name: address, url: target, description: "" }, false), 0);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [rejoin, phase, aa, serversLoaded]);

  // the Challenge a Friend line follows the platform's answer once it came (modes.ts; shown from the
  // first paint as last time); the lines after it move by one, the focus stays on its line
  const [, setModesVersion] = useState(0);
  const privateRoomsLine = useCallback((on: boolean) => {
    const was = MODES[focusedRef.current]?.mode;
    if (setPrivateRooms(on) < 0) return;
    setModesVersion((v) => v + 1);
    if (was) setFocused(Math.max(0, modeIndex(was)));
  }, []);
  useEffect(() => {
    if (platform.mode === "loading") return;
    privateRoomsLine(privateRoomsEnabled());
  }, [platform, privateRoomsLine]);
  // Recent games: the client records while the player has it on. The line is always
  // there; the page reads the room's games when it opens (RecentGames.tsx)
  useLocalRecorder(aa, phase === "ready", {
    pageMode: () => roomMode.current,
    room: () => {
      const r = roomFromRef.current;
      return r ? { name: r.entry.name, address: r.entry.udpAddress ?? r.entry.direct?.key ?? r.url } : null;
    }
  });
  // the Fortress line: there while GET /v1/live counts the fortress mode (livePlayers below);
  // out without Quick Play through a platform
  // keep false: not remembered (the platform gave no answer: the next start shows the line as the platform said last)
  const fortressLine = useCallback((on: boolean, keep = true) => {
    const was = MODES[focusedRef.current]?.mode;
    if (setFortress(on, keep) < 0) return;
    setModesVersion((v) => v + 1);
    if (was) setFocused(Math.max(0, modeIndex(was)));
  }, []);
  useEffect(() => {
    if (platform.mode === "community" || (platform.mode === "platform" && platform.config.features.quickplay !== true)) fortressLine(false, !platformUnreachable());
  }, [platform, fortressLine]);

  // a private room's invite link: into that room once the page and the platform are ready
  useEffect(() => {
    if (!joinPrivate || phase !== "ready" || !aa || platform.mode === "loading") return;
    const code = joinPrivate;
    setJoinPrivate(null);
    if (!privateRoomsEnabled()) {
      showNote(t("connect.fail.privateEnded"), false, modeIndex("quick"));
      return;
    }
    privateRoomsLine(true);
    window.setTimeout(() => select("custom", { duel: code }), 0);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [joinPrivate, phase, aa, platform]);

  // the Tournaments line: there while GET /v1/tournaments lists a live or upcoming event;
  // out without the platform's tournaments
  const toursLine = useCallback((on: boolean, keep = true) => {
    const was = MODES[focusedRef.current]?.mode;
    if (setTournaments(on, keep) < 0) return;
    setModesVersion((v) => v + 1);
    if (was) setFocused(Math.max(0, modeIndex(was)));
  }, []);
  useEffect(() => {
    // always in the menu
    toursLine(true);
  }, [toursLine]);
  // a Tournaments path (/tournaments, /tournaments/<slug>, /tournaments/team/<token>) or a ?tournament=
  // or ?team= link: the Tournaments page on that view, once the page is ready
  useEffect(() => {
    if (!tourLink || phase !== "ready" || !aa || mode || platform.mode === "loading") return;
    if (!toursLive) {
      syncTourPath(null, true);
      setTourLink(null);
      return;
    }
    toursLine(true);
    window.setTimeout(() => select("tours"), 0);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [tourLink, phase, aa, platform]);
  // the address follows the page (platform/tournaments.ts): the Tournaments page's view while it is
  // up (onTourView), the home path once the page left it (not while a link still waits to open it)
  useEffect(() => {
    if (mode !== "tours" && !tourLink && tourViewOfPath(location.pathname)) syncTourPath(null);
  }, [mode, tourLink]);
  // back and forward: another view of the open Tournaments page, home, or (from home) the page again
  useEffect(() => {
    if (EMBED) return;
    const moved = () => {
      const v = tourViewOfPath(location.pathname, location.hash);
      if (mode === "tours") {
        if (v) toursRef.current?.show(v);
        else {
          setTourLink(null);
          collapse();
        }
      } else if (!mode && v) setTourLink(v);
    };
    window.addEventListener("popstate", moved);
    return () => window.removeEventListener("popstate", moved);
  }, [mode, collapse]);

  // the desktop client: a site link pasted outside a text field, or a retrocycles:// link, opens here (desktopLinks.ts)
  useEffect(() => listenForDesktopLinks((invite) => takeInviteRef.current(invite)), []);

  // a replay share link: the Recent games page on the link's game once the page is ready (no sign-in
  // needed); leaving it goes home and the address back to the page's own
  useEffect(() => {
    if (!(sharedReplay || sharedClip || sharedMatch) || sharedOpened.current || phase !== "ready" || !aa || mode || platform.mode === "loading") return;
    sharedOpened.current = true;
    if (setRecentGames(true) >= 0) setModesVersion((v) => v + 1);
    window.setTimeout(() => select("games"), 0);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [sharedReplay, sharedClip, sharedMatch, phase, aa, platform, mode]);
  const ownAddress = useCallback(() => {
    if (sharedTokenOf(location.pathname) || clipTokenOf(location.pathname) || pickupIdOf(location.pathname)) history.replaceState(history.state, "", pageRoot() + withoutMoment(location.search) + location.hash);
  }, []);
  const leaveShared = useCallback(() => {
    setSharedReplay(null);
    setSharedClip(null);
    setSharedMatch(null);
    ownAddress();
    collapse();
  }, [collapse, ownAddress]);
  // a pickup match's link plays: Replays goes on as from its list; the address stays until its viewer or Replays closes
  const matchPlays = useCallback(() => setSharedMatch(null), []);
  useEffect(() => {
    if (sharedOpened.current && !sharedMatch && mode !== "games" && pickupIdOf(location.pathname)) ownAddress();
  }, [mode, sharedMatch, ownAddress]);

  // a ?connect= link: the Server Browser, its Direct Connect pane with the address
  // and the warning; the player joins from there or not at all. The desktop client's connect link (goInvite) the same,
  // once the home screen is back
  useEffect(() => {
    if (!connectLink || !DIRECT_OFFERED || phase !== "ready" || !aa || !serversLoaded || mode || inGame || appOffer) return;
    window.setTimeout(() => select("browser"), 0);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [connectLink, phase, aa, serversLoaded, mode, inGame, appOffer]);

  // the /play link (or the embed's PLAY pressed early, or a Discord launch): Quick Play once the
  // page is ready (a Discord launch's sign-in may still be going: Quick Play shows it as its first step)
  useEffect(() => {
    if (!playNow || phase !== "ready" || !aa || !serversLoaded) return;
    setPlayNow(false);
    window.setTimeout(() => select("quick"), 0);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [playNow, phase, aa, serversLoaded]);

  // a Discord launch goes straight into a game: only the wordmark and its load bar until Quick
  // Play opens (body.is-launch), not a flash of the menu. Over once a mode is up, the load failed,
  // or nothing was started after all (the menu is then the way)
  const [launchHold, setLaunchHold] = useState(DISCORD);
  useEffect(() => {
    if (!launchHold) return;
    if (mode || phase === "failed") return setLaunchHold(false);
    if (playNow || joinRoom || sharedReplay || sharedClip || sharedMatch) return;
    const timer = window.setTimeout(() => setLaunchHold(false), 500);
    return () => window.clearTimeout(timer);
  }, [launchHold, mode, phase, playNow, joinRoom, sharedReplay, sharedClip, sharedMatch]);

  // the old default keys (keys_cursor.cfg) become the browser's template once (keys.ts)
  useEffect(() => {
    if (phase === "ready" && aa) {
      moveOffOldDefaults(aa);
      dropMouseCamera(aa); // mouse motion no longer swings the camera (keys.ts)
      if (dropStockF8(aa)) settingsStore.touch(); // F8 is the clip key, not instant chat 8 (keys.ts)
      if (raiseSoundSources(aa)) settingsStore.touch(); // the stock 10 sound sources become 32 (keys.ts)
      embedKeys(aa); // the embed: the arrows turn and brake, as its hints say
      embedSoundOff(aa); // the embed starts silent unless sound was turned on in it
    }
  }, [phase, aa]);

  // no password the player typed is kept, not even scrambled for this run: on a shared
  // computer the next person's /login with the same id would be answered with it, and any
  // server that asks for that id would get an answer it can try to crack
  useEffect(() => {
    if (phase === "ready" && aa) aa.setConfig("PASSWORD_STORAGE", "-1");
  }, [phase, aa]);

  // the smart camera always glances from the glance position: its own glance is rough, so
  // Settings has no row for it, and a saved 0 from an older page is set back here
  useEffect(() => {
    if (phase === "ready" && aa) aa.setConfig("SMART_GLANCE_CUSTOM_1", "1");
  }, [phase, aa]);

  // SPECTATE turns the spectator switch on for one game and the disconnect turns it back. A tab
  // closed or reloaded while watching keeps it on in the saved config, and every later JOIN or
  // Quick Play then only watches ("Waiting for real players"). The page has no other way to turn
  // it on, so each load starts as a player.
  // The desktop client: a page that comes back into a running game leaves it as it is (turned off there, the watcher would
  // ask for a team), and turns it back when that game ends. The same for the game's own login, which a watch turns off.
  useEffect(() => {
    if (phase !== "ready" || !aa) return;
    const on = Number(aa.getConfig("SPECTATOR_MODE_1")?.value ?? 0) !== 0;
    const kept = keptAutoLogin();
    if (!canScene(aa.getState().state)) {
      if (on && spectatorBefore.current === null) spectatorBefore.current = "0";
      autoLoginBefore.current ??= kept;
      return;
    }
    if (on) aa.setConfig("SPECTATOR_MODE_1", "0");
    if (kept !== null) {
      aa.setConfig("AUTO_LOGIN_1", kept);
      keepAutoLogin(null);
    }
  }, [phase, aa]);

  useEffect(() => {
    if (phase === "failed") showNote(t("home.note.loadFailed", { error: client.loadError ?? "" }), false, 0);
  }, [phase, client.loadError, showNote]);

  // the home menu's list ended (it gave the client back): the scene again, unless a game takes over
  const endReel = useCallback(() => {
    if (!aa) return;
    reelOwned.current = false;
    setReelHeld(false);
    window.setTimeout(() => {
      if (canScene(aa.getState().state)) aa.scene(MODES[modeRef.current ? modeIndex(modeRef.current) : focusedRef.current]?.scene ?? MODES[0].scene);
    }, 60);
  }, [aa]);
  // the list let go of the client (reel.holds false) after its replay had left: the end, as below (the scene comes back
  // only where it may: a game on its way keeps the client)
  useEffect(() => {
    if (reel.holds || !reelOwned.current) return;
    endReel();
  }, [reel.holds, endReel]);

  // the client's transitions (API.md state machine)
  useEffect(() => {
    if (!aa || !state) return;
    // the replay viewer holds the client: the replay's states are its own, and the end of
    // a replay (replayClose: disconnected, "requested") only brings the attract scene back
    if (state.state === "replay") return;
    // the home menu's list ended (it gave the client back): the scene again, unless a game takes over. Not while the
    // list still holds the client: the desktop client passes through idle between the scene and the replay the list
    // loads, and the scene started there ended that replay, so the list loaded it again, over and over; the list's own end comes with reel.holds
    // false (the effect above)
    if (reelOwned.current && (state.state === "disconnected" || state.state === "idle")) {
      if (!reelHolds.current) endReel();
      return;
    }
    if (replayOwned.current && state.state === "disconnected") {
      replayOwned.current = false;
      const at = mode ? modeIndex(mode) : focused;
      window.setTimeout(() => {
        if (canScene(aa.getState().state)) aa.scene(MODES[at]?.scene ?? MODES[0].scene);
      }, 60);
      return;
    }
    // logged in: the room counts us now, the seat has done its job
    if (state.state === "syncing" || state.state === "playing") seat.current = null;
    // the connect attempt's stages: the login was accepted (syncing), in the game (playing)
    const a = attempt.current;
    if (a && !a.done && (state.state === "syncing" || state.state === "playing")) {
      a.setRoute(state.ice);
      // in over WebRTC (direct or relayed): a block remembered from an earlier visit is over
      if (state.ice?.local && state.ice.local !== "websocket") noteWebRtcWorked();
      if (state.state === "syncing" || a.current === "handshake") {
        a.ok("handshake");
        a.begin("sync");
      }
      if (state.state === "playing") a.ok("sync");
    }
    if ((state.state === "playing" || state.state === "local") && !inMatch.current) {
      inMatch.current = true;
      countMatch();
      // a network game: its ping, sampled below, goes out as play_stats when it ends
      if (state.state === "playing" && attempt.current) startGame(attempt.current.attempt, playRegion.current);
      // Training: its screen names the keys over the paused game (Training.tsx), every time
      // (the desktop client's classic Esc menu: no page sheet in the game)
      if (state.state === "local" && partIsPage(aa, "menu")) setTrainingUp(true);
      // the keys, the first few games in this browser (not in Training: its screen names them)
      else if (keysLineWanted()) {
        const items = hintItems(aa);
        if (items.length) {
          countKeysLine();
          setKeysLine(items);
        }
      }
      if (state.state === "local") playMode.current = "local";
    }
    if (state.state === "playing" && moving.current?.phase === "joining") endMove("arrived");
    if (state.state === "disconnected" && moving.current?.phase === "leaving") {
      // the room sent us on: no note, the stage stays and shows the way to the new room
      inMatch.current = false;
      endGame(); // the old room's play_stats; the new room's game starts at its `playing`
      setRewardGame(false);
      setRoomServerId(null);
      leaving.current = false;
      followMove();
      return;
    }
    // the connect to the new room failed: the usual note under Quick Play, prefixed
    const failedMove = state.state === "disconnected" && moving.current?.phase === "joining";
    if (failedMove) endMove("failed");
    // a Quick Play room that could not be reached before the login (its seat still held): the
    // seat goes back as failed and, a few times, the page asks for another room, the stage up
    const wasStalled = stalled.current;
    if (state.state === "disconnected") stalled.current = false;
    // a Direct Connect that never got in: where it stopped, in plain words. Through the
    // gateway a signalling that never answered is the server's browser port; ICE that never found
    // a path is this network (our relay takes no traffic to servers that are not ours)
    const direct = state.state === "disconnected" ? roomFromRef.current?.entry.direct ?? null : null;
    const directStage = !direct || !a || a.done
      ? null
      : directStalled.current ?? (state.reason && state.reason !== "requested" ? reasonOf(state.reason, a.current ?? "signalling") : null);
    if (state.state === "disconnected") directStalled.current = null;
    // a tournament match's room, joined or watched, whose session ended by itself (the server, the network, the client)
    const ended = state.state === "disconnected" ? roomFromRef.current?.entry ?? null : null;
    const reason = state.reason ?? "";
    const byItself = state.state === "disconnected" && (wasStalled || (!!reason && reason !== "requested")) && !leaving.current;
    const directWhy = directStage === "ice" ? t("connect.fail.directBlocked") : directStage === "signalling" && direct?.gateway ? t("connect.fail.directClosed") : null;
    if (state.state === "disconnected") {
      const was = roomFromRef.current;
      if (was && roomNames.current.length) {
        leftRoom.current = { url: was.url, names: roomNames.current, at: Date.now() };
        setLeftTick((n) => n + 1);
        window.setTimeout(() => setLeftTick((n) => n + 1), LEFT_FRESH_MS + 100);
      }
      roomNames.current = [];
      setRoomFrom(null);
      setMoveAsk(null);
    }
    // the signalling answered but no WebRTC path opened: this network lets neither UDP nor the
    // relay through, so the next connects (the reroute below too) go over the WebSocket. Not for a
    // Direct Connect: that one server's ports say nothing about this network's other ways out
    const iceBlocked = state.state === "disconnected" && !wasStalled && !direct && !!a && !a.done && !WEBSOCKET_TRANSPORT && !!state.reason
      && reasonOf(state.reason, a.current ?? "signalling") === "ice";
    if (iceBlocked) noteWebRtcBlocked();
    const unreached = state.state === "disconnected" && !!seat.current && !failedMove && !moving.current
      && (wasStalled || (!!state.reason && state.reason !== "requested"));
    const again = reroute.current;
    if (unreached && again && again.tries < MAX_REROUTES && seatRoom.current) {
      inMatch.current = false;
      endGame();
      setRewardGame(false);
      setGameServerId(null);
      setGameCode(null);
      if (a && !a.done) a.fail(wasStalled ? "signalling" : reasonOf(state.reason, a.current ?? "signalling"));
      // ICE that found no path is this network, not the room: the WebSocket retry may go back to it
      const avoid = iceBlocked ? again.avoid : [...again.avoid, seatRoom.current];
      console.info("quickplay: " + seatRoom.current + " could not be reached (" + (wasStalled ? "no answer" : state.reason) + "), asking for another room");
      dropSeat(true);
      leaving.current = false;
      // the stall's reason was for this room: the next one's way out names its own
      screenWhyForget();
      quickPlay(null, { avoid, tries: again.tries + 1, mode: again.mode });
      return;
    }
    // what ended it, for the person who looks at the console, and its code for the analytics
    if (byItself && (isClientExit(reason) || (!gameShown && (ended?.tourWatch || ended?.tourJoin)))) {
      console.warn("game: the session ended by itself: " + (wasStalled ? "no answer" : reason) + " (" + (ended?.tourWatch ? "watching" : ended?.tourJoin ? "match" : "game") + ")");
      clientError("client_exit", "client", wasStalled ? "signalling" : reasonOf(reason, a?.current ?? "signalling"));
    }
    // a watch through a relay that ended: the platform is asked for another one, or the room, the stage up (watched again
    // only: this never joins to play)
    if (byItself && ended?.tourWatch?.relay && ended.serverId && !isClientExit(reason) && !isPutOut(reason) && !isTooOldReason(reason)) {
      if (watchShownAt.current !== null && performance.now() - watchShownAt.current > RELAY_WELL_MS) relaysFailed.current = [];
      if (relaysFailed.current.length < RELAY_TRIES) {
        relaysFailed.current = [...relaysFailed.current, ended.serverId];
        console.info("watch: " + ended.serverId + " ended (" + (wasStalled ? "no answer" : reason) + "), asking for another place");
        inMatch.current = false;
        endGame();
        setGameServerId(null);
        if (a && !a.done) a.fail(wasStalled ? "signalling" : reasonOf(reason, a.current ?? "signalling"));
        setMenuOpen(false);
        setNote(null);
        setMode("quick");
        setFocused(modeIndex("quick"));
        setStageOpen(true);
        quickPlay({ watch: { slug: ended.tourWatch.slug, matchId: ended.tourWatch.matchId, sub, failed: relaysFailed.current } });
        return;
      }
    }
    if (state.state === "disconnected") {
      // the bug report's reason for the way home when no page path named one (bugs/recorder.ts ScreenTrail)
      // "requested": a leave the client was asked for (the page's, or the game's own menu): the player's choice
      if (state.reason === "requested") screenWhy("home: left the game (requested)", true);
      else screenWhy("home: disconnected: " + (wasStalled ? "no answer" : stripColors(state.reason || "no reason")), true, true);
      inMatch.current = false;
      endGame();
      relaysFailed.current = [];
      restoreWatched();
      // a player who was in the game gets REJOIN from the match's panel; everyone else the plain words here
      if (byItself && ended && !isTooOldReason(reason) && (ended.tourWatch || (ended.tourJoin && (!gameShown || isClientExit(reason))))) {
        const j = ended.tourWatch ?? ended.tourJoin!;
        setJoinFail({
          text: t(joinFailText(reason, !!ended.tourWatch, gameShown)),
          target: ended.tourWatch ? { watch: { slug: j.slug, matchId: j.matchId, sub } } : { match: { slug: j.slug, matchId: j.matchId, room: ended.tourJoin!.room, sub } },
          newer: false
        });
      }
      setRewardGame(false);
      setTrainingUp(false);
      setGameServerId(null);
      setGameCode(null);
      if (a && !a.done) a.fail(wasStalled ? "signalling" : directStage === "ice" ? "ice" : directStage === "signalling" ? "signalling" : state.reason === "requested" && leaving.current ? "cancelled" : reasonOf(state.reason, a.current ?? "signalling"));
      const from = mode ? modeIndex(mode) : focused;
      // a game joined from the Server Browser ends back in it (the player's leave, or the server's end of the game; a
      // failure keeps its note on the home screen). What the game printed stays in the Console's log, put away
      const backToBrowser = mode === "browser" && !wasStalled && !directWhy && (!state.reason || state.reason === "requested");
      if (sessionCameUp.current) chatRef.current?.close();
      sessionCameUp.current = false;
      dropSeat(unreached); // the connection failed before the login: the seat goes back
      reroute.current = null;
      closeStage();
      leaving.current = false;
      // "requested" is the player's own leave (the menu's, or Esc out of a connect): no note
      if (wasStalled) showNote(t("connect.fail.unreachable"), false, from);
      else if (directWhy) showNote(directWhy, false, from);
      // a duel's room closing without a rematch (gPlatformRematch) says so in the page's words
      else if (state.reason && REMATCH_CLOSED.test(state.reason)) showNote(t("game.duelRoom.closed"), false, from);
      // a room that needs a newer release: the desktop client offers the update at once (DesktopTooOldNotice)
      else if (isDesktop() && isTooOldReason(state.reason)) {
        // a tournament match asks the platform for a new ticket, a room of ours for a new seat; any other server is
        // the UDP address the game connected to last (an empty rejoin)
        const entry = roomFromRef.current?.entry;
        const tj = entry?.tourJoin;
        // a match watched: no way back (the game would join its room to play)
        tooOldRejoin.current = entry?.tourWatch ? "none" : tj ? `match:${tj.slug}/${tj.matchId}/${tj.room}` : entry?.serverId && entry.platformLogin ? `room:${entry.serverId}` : "";
        setNote(null);
        setTooOld(true);
      }
      else if (state.reason && state.reason !== "requested") showNote(failedMove ? t("home.note.moving", { why: state.reason }) : state.reason, false, from);
      else setNote(null);
      setFocused(from);
      // deferred: the selector must be displayed again before it can take the focus,
      // and the scene is never restarted from inside the state handler itself
      window.setTimeout(() => {
        const tile = stripRef.current?.children[from] as HTMLElement | undefined;
        // the Console open (it stays over the home screen) keeps the focus; Esc returns it here
        if (chatOpenRef.current) consoleReturn.current = tile ?? null;
        else tile?.focus({ preventScroll: true });
        if (aa.getState().state === "disconnected") aa.scene(MODES[from].scene);
        if (backToBrowser && !pendingJoinRef.current) selectNowRef.current("browser");
      }, 60);
    }
    if (state.state === "playing") sessionCameUp.current = true;
    if (state.state === "playing" || state.state === "local") {
      setMenuOpen(false);
      canvas?.focus({ preventScroll: true });
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [state]);
  // whatever ended the game (a kick, the server gone, a lost connection, the player's leave): the home screen gets its
  // backdrop back. The handler above starts it; this catches a way out it missed (an idle kick left
  // the desktop client's backdrop black). Not while the page goes on to another room
  useEffect(() => {
    if (real !== "disconnected" || loading || inGame || finding || pendingJoin || !aa) return;
    // again until it runs (the client refuses it while a session still ends)
    const late = window.setInterval(() => {
      if (aa.getState().state !== "disconnected" || moving.current || seat.current) return;
      console.info("scene: started again after the game ended");
      aa.scene(MODES[focusedRef.current]?.scene ?? MODES[0].scene);
    }, 1500);
    return () => window.clearInterval(late);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [real, loading, inGame, finding, pendingJoin, aa]);

  // the handshake's steps (API.md `handshake`): the signalling answered, the data channel opened
  useEffect(() => {
    if (!aa) return;
    return aa.on("handshake", (e: AaHandshakeEvent) => {
      const a = attempt.current;
      if (!a || a.done) return;
      if (e.step === "signalling") {
        a.ok("signalling");
        a.begin("ice");
      } else if (e.step === "ice") {
        a.setRoute(aa.getState().ice);
        a.ok("ice");
        a.begin("handshake");
      }
    });
  }, [aa]);

  // the room moves us (API.md "Moves"): one line on the Quick Play stage, leave, and once
  // the session has ended (the state effect above) follow. Never from inside the event: the
  // disconnect waits for the next turn of the event loop
  // a server that is not ours moves the player to another port of its own host
  // only: that move goes at once, to the URL the page makes for it (through the gateway when the
  // game came that way); a move anywhere else is asked first (MoveAsk), and never followed alone
  const foreignTarget = useCallback((e: AaMoveEvent, from: { url: string; entry: ServerEntry }): ServerEntry => {
    const d = from.entry.direct;
    const host = signalHost(e.signalUrl, location.href);
    const url = d?.gateway && host ? (throughGateway(e.signalUrl, host) ?? e.signalUrl) : e.signalUrl;
    return {
      name: e.name || e.serverId || from.entry.name,
      url,
      description: "",
      direct: d ? { ...d, key: host ?? d.key, host: host ?? d.host, browser: null } : undefined
    };
  }, []);

  const startMove = useCallback(
    (e: AaMoveEvent, foreign: ServerEntry | null) => {
      if (!aa) return;
      moving.current = { move: e, phase: "leaving", at: performance.now(), foreign };
      document.documentElement.dataset.move = "leaving";
      document.documentElement.dataset.moveResult = "";
      seat.current = null;
      setMenuOpen(false);
      setMoveAsk(null);
      setNote(null);
      setBan(null);
      setMode("quick");
      setFocused(modeIndex("quick"));
      setStageOpen(true);
      setFinding({ phase: "asking" });
      setSub(moveLine(e, stripColors));
      screenWhy("home: the room moves the player (a move the player accepted)");
      window.setTimeout(() => {
        const s = aa.getState().state;
        if (moving.current?.move === e && s !== "disconnected" && s !== "idle") aa.disconnect();
      }, 0);
    },
    [aa]
  );

  // the player's answer to a server's move elsewhere: MOVE (unless the blocklist refuses the
  // target), or STAY (the game goes on where it is)
  const answerMove = useCallback(
    async (go: boolean) => {
      const ask = moveAsk?.kind === "ask" ? moveAsk : null;
      setMoveAsk(null);
      const from = roomFromRef.current;
      if (!go || !ask || !from || !aa) return;
      const now = aa.getState().state;
      if (moving.current || !(now === "playing" || now === "syncing" || now === "fetching")) return;
      if (await isBlocked(signalHost(ask.move.signalUrl, location.href))) {
        setMoveAsk({ kind: "note", text: t("connect.fail.moveBlocked"), until: Date.now() + 6000 });
        return;
      }
      startMove(ask.move, foreignTarget(ask.move, from));
    },
    [aa, foreignTarget, moveAsk, startMove]
  );

  const moveAskLine: MoveAskLine | null = !moveAsk
    ? null
    : moveAsk.kind === "note"
      ? { kind: "note", text: moveAsk.text }
      : { kind: "ask", name: stripColors(roomFrom?.entry.name || sessionName), address: addressText(moveAsk.move.signalUrl, location.href), until: moveAsk.until };

  // unanswered, the question goes: the player stays
  useEffect(() => {
    if (!moveAsk) return;
    const timer = window.setTimeout(() => setMoveAsk(null), Math.max(0, moveAsk.until - Date.now()));
    return () => window.clearTimeout(timer);
  }, [moveAsk]);

  // an invite the desktop client was given (retrocycles://join/<id>, retrocycles://connect/<host:port>; desktopLinks.ts):
  // from the home screen at once, as the site's ?join= and ?connect= links; in a game the player answers first (MoveAsk's
  // panel, the Esc menu's lanes) and stays if they do not. A connect link only fills Direct Connect's address
  const [linkAsk, setLinkAsk] = useState<{ invite: AppInvite; until: number } | null>(null);
  const goInvite = useCallback(
    (invite: AppInvite) => {
      setMenuOpen(false);
      if (profile) closeProfile();
      if (friendsUp) closeFriends();
      if (settingsUp) closeSettings();
      if ("join" in invite) {
        if (mode) collapse("home: an invite link");
        // before the page is ready (a first start with --open): as the site's ?join= link
        if (phase === "ready" && aa && serversLoaded) setPendingJoin({ room: invite.join });
        else setJoinRoom(invite.join);
        return;
      }
      if (mode && mode !== "browser") collapse("home: a connect link");
      setConnectLink({ address: invite.connect, warn: true });
    },
    [profile, friendsUp, settingsUp, mode, phase, aa, serversLoaded, closeProfile, closeFriends, closeSettings, collapse]
  );
  const takeInvite = useCallback(
    (invite: AppInvite) => {
      if (real === "playing" || real === "local" || real === "connecting" || real === "syncing" || real === "fetching") {
        setLinkAsk({ invite, until: Date.now() + MOVE_ASK_MS });
        return;
      }
      goInvite(invite);
    },
    [real, goInvite]
  );
  const takeInviteRef = useRef(takeInvite);
  takeInviteRef.current = takeInvite;
  const answerLink = useCallback(
    (go: boolean) => {
      const ask = linkAsk;
      setLinkAsk(null);
      if (!go || !ask) return;
      if (aa && (real === "playing" || real === "local" || real === "connecting" || real === "syncing" || real === "fetching")) {
        screenWhy("home: the player took a link given to the desktop client");
        leaving.current = true;
        if (real === "local") aa.stopLocal();
        else aa.disconnect();
      }
      goInvite(ask.invite);
    },
    [aa, real, linkAsk, goInvite]
  );
  useEffect(() => {
    if (!linkAsk) return;
    const timer = window.setTimeout(() => setLinkAsk(null), Math.max(0, linkAsk.until - Date.now()));
    return () => window.clearTimeout(timer);
  }, [linkAsk]);
  // the question over the game: a server's move first, else the invite's
  const askLine: MoveAskLine | null =
    moveAskLine ??
    (linkAsk
      ? "join" in linkAsk.invite
        ? { kind: "invite", text: t("game.linkAsk.join"), foot: null, go: t("game.linkAsk.goJoin"), until: linkAsk.until }
        : { kind: "invite", text: t("game.linkAsk.connect", { address: linkAsk.invite.connect }), foot: t("game.moveAsk.foot"), go: t("game.linkAsk.goConnect"), until: linkAsk.until }
      : null);
  const answerAsk = (go: boolean) => (moveAskLine ? void answerMove(go) : answerLink(go));

  useEffect(() => {
    if (!aa) return;
    return aa.on("move", (e: AaMoveEvent) => {
      const now = aa.getState().state;
      if (moving.current || !e || typeof e.moveId !== "string" || !(now === "playing" || now === "syncing" || now === "fetching")) return;
      const from = roomFromRef.current;
      // a watcher goes nowhere: a move joins to play
      if (from?.entry.tourWatch) {
        console.info("move: not followed, this page only watches");
        return;
      }
      if (from && !from.official) {
        const how = foreignMove(e, from.url);
        console.info("move: " + (from.entry.direct?.key ?? from.url) + " -> " + e.signalUrl + ": " + how);
        if (how === "refuse") return;
        if (how === "ask") {
          setMoveAsk({ kind: "ask", move: e, until: Date.now() + MOVE_ASK_MS });
          return;
        }
        startMove(e, foreignTarget(e, from));
        return;
      }
      moving.current = { move: e, phase: "leaving", at: performance.now(), foreign: null };
      document.documentElement.dataset.move = "leaving";
      document.documentElement.dataset.moveResult = "";
      seat.current = null;
      setMenuOpen(false);
      setNote(null);
      setBan(null);
      setMode("quick");
      setFocused(modeIndex("quick"));
      setStageOpen(true);
      setFinding({ phase: "asking" });
      setSub(moveLine(e, stripColors));
      screenWhy("home: the room moves the player (move event)", false, true);
      window.setTimeout(() => {
        const s = aa.getState().state;
        if (moving.current?.move === e && s !== "disconnected" && s !== "idle") aa.disconnect();
      }, 0);
    });
  }, [aa]);

  // loading: the client is ready (or failed), the attract scene is first on screen
  useEffect(() => {
    if (loadReported.current || (phase !== "ready" && phase !== "failed")) return;
    loadReported.current = true;
    track("bundle_loaded", { ms: sinceNavigation(), ok: phase === "ready" });
  }, [phase]);

  useEffect(() => {
    if (sceneReported.current || !scene) return;
    sceneReported.current = true;
    track("scene_ready", { ms: sinceNavigation() });
  }, [scene]);

  // the poster (index.html): the scene's opening frame, shown while the client loads; it
  // fades into the live scene once the scene draws (or goes when the client failed), and
  // leaves the page so it can never cover the game
  useEffect(() => {
    if (!scene && phase !== "failed") return;
    const poster = document.getElementById("poster");
    if (!poster) return;
    poster.classList.add("is-gone");
    const t = window.setTimeout(() => poster.remove(), 900);
    return () => window.clearTimeout(t);
  }, [scene, phase]);

  // rounds: the API's `round` event is the page's one definition (API.md "Events"); a
  // round started while playing counts for session_end (the joined round included), its
  // end triggers the XP poll (platform/useRewards.ts)
  const playingNow = real === "playing" || real === "local";

  // the clip key in a game (platform/liveClips.ts): a draft of the last seconds where the game is
  // recorded (this device's recording, else one of our rooms for a signed-in player while the platform has replays on),
  // one small panel over the game (components/ClipNote.tsx; on the desktop client, whose page is hidden in a game, a line
  // in the game's console). Where nothing records, the key again turns this device's recording on: the player's own
  // choice, made where they miss it. A game on this computer is not recorded: the note says so
  const [clipNote, setClipNote] = useState<{ key: number; say: ClipSay } | null>(null);
  const clipNoteRef = useRef(clipNote);
  clipNoteRef.current = clipNote;
  const clipNoteTimer = useRef(0);
  const clipAt = useRef(0);
  const clipRoom = !!roomServerId && platform.mode === "platform" && !!platform.user;
  useEffect(() => {
    if (clipRoom) void refreshServerGames();
  }, [clipRoom]);
  useEffect(() => {
    if (!aa || !inGame) {
      setLiveClipHandler(null);
      return;
    }
    const note = (now: number, say: ClipSay) => {
      setClipNote({ key: now, say });
      window.clearTimeout(clipNoteTimer.current);
      clipNoteTimer.current = window.setTimeout(() => setClipNote(null), CLIP_NOTE_MS[say.kind]);
      if (isDesktop()) hostClipNote(clipNoteText(say, clipKey(), clipBefore()));
    };
    // what the desktop client keeps of this game for a press while its page is closed (DESKTOP_CLOSE_PAGE_IN_GAME):
    // the game marks the press, and the page makes the draft when it is back (platform/heldGame.ts)
    // a pickup server (not one of our rooms): the platform keeps its pickup matches (Replays), so a press keeps a draft
    // that finds its round there once the match is in
    const clipPickup = !roomServerId && platform.mode === "platform" ? pickupServerMode(stripColors(roomFrom?.entry.name || sessionName)) : null;
    const clipGame = (): ClipGame => ({
      serverId: roomServerId ?? gameServerId,
      server: stripColors(roomFrom?.entry.name || sessionName),
      room: clipRoom && roomsRecord(),
      device: recordOn(),
      pickup: clipPickup,
      seconds: clipBefore()
    });
    setLiveClipHandler(() => {
      const st = aa.getState();
      if (st.state === "local") {
        note(Date.now(), { kind: "local" });
        return true;
      }
      if (st.state !== "playing") return true;
      const now = Date.now();
      // the same moment pressed twice is one clip
      if (now - clipAt.current < 1500) return true;
      // a spectator's clip follows the player they watched
      const who = pressNames(st.players, st.watching, typeof st.deadFor === "number" && st.deadFor < clipBefore());
      const { say, draft, turnOn, recordConfig } = clipPress(
        {
          now,
          gt: st.gametime,
          room: clipRoom && roomsRecord(),
          device: recordOn(),
          pickup: clipPickup,
          seconds: clipBefore(),
          ended: lastEndedRound(),
          recordSince: st.recordSince,
          recordUnix: st.recordUnix,
          recordWhy: st.recordWhy,
          offBefore: clipNoteRef.current?.say.kind === "off"
        },
        {
          serverId: roomServerId ?? gameServerId,
          server: stripColors(roomFrom?.entry.name || sessionName),
          address: st.url,
          self: who.self === null ? null : stripColors(who.self),
          follow: who.follow === null ? null : stripColors(who.follow)
        }
      );
      if (turnOn) setRecordOn(true);
      // the page's choice is on and the game's setting is off (it never got it): on again now, and the round is
      // recorded from here
      if (recordConfig) aa.setConfig("RECORD_LOCAL", "1");
      if (draft) {
        clipAt.current = now;
        addDraft({ id: Date.now().toString(36) + Math.random().toString(36).slice(2, 6), ...draft });
      }
      note(now, say);
      return true;
    }, clipGame);
    return () => setLiveClipHandler(null);
  }, [aa, inGame, clipRoom, roomServerId, gameServerId, roomFrom, sessionName]);
  // the desktop client's rounds and clip marks from a game where its page was closed (after useLocalRecorder: the
  // rounds come as its recordRound events)
  useHeldGame(phase === "ready", stripColors);
  useEffect(() => () => window.clearTimeout(clipNoteTimer.current), []);

  // ---- inside a Discord Activity (discord.ts) ----
  // the game name is the one played under, else the handle, as a sign-in in the Profile makes
  // it (Discord signs the player in before anything is shown); never the Discord name
  const discordUser = DISCORD && platform.mode === "platform" && platform.user && !platform.user.isGuest ? platform.user : null;
  const discordNamed = useRef<string | null>(null);
  useEffect(() => {
    if (!aa || !discordUser || discordNamed.current === discordUser.id) return;
    discordNamed.current = discordUser.id;
    const item = aa.getConfig("PLAYER_1");
    player.setName(signedInName(item ? configText(item.value) : "", discordUser.handle));
  }, [aa, discordUser, player]);

  // an older sign-in made the game name the account's: for a Google account the full
  // name. Once per browser a name still equal to an account name of more than one word
  // becomes the handle (one typed since then stays)
  const signedIn = platform.mode === "platform" && platform.user && !platform.user.isGuest ? platform.user : null;
  useEffect(() => {
    if (!aa || !signedIn) return;
    try {
      if (localStorage.getItem(ACCOUNT_NAME_DROPPED_KEY)) return;
      localStorage.setItem(ACCOUNT_NAME_DROPPED_KEY, "1");
    } catch {
      return;
    }
    const item = aa.getConfig("PLAYER_1");
    const current = item ? configText(item.value).trim() : "";
    const account = signedIn.name.trim();
    if (current === account && /\s/.test(account) && account !== signedIn.handle) player.setName(signedIn.handle);
  }, [aa, signedIn, player]);

  // the account Discord made has a suggested handle (as a popup sign-up's): the first time the
  // home screen is up, the Profile asks for one, once per launch. The launch's game comes first
  const [handleWanted, setHandleWanted] = useState(false);
  const handleRead = useRef(false);
  useEffect(() => {
    if (!discordUser || handleRead.current || platform.mode !== "platform") return;
    handleRead.current = true;
    getAccount(platform.apiUrl)
      .then((a) => setHandleWanted(a.needsHandle))
      .catch((e) => console.info("platform: no account (" + String(e instanceof Error ? e.message : e) + ")"));
  }, [discordUser, platform]);
  const homeFree = phase === "ready" && !launchHold && !mode && !inGame && !profile && !friendsUp && !settingsUp;
  useEffect(() => {
    if (!handleWanted || !homeFree) return;
    setHandleWanted(false);
    openProfile("handle");
  }, [handleWanted, homeFree, openProfile]);

  // what the player's Discord profile says: in a room (its name, since when) or choosing
  const playingSince = useRef<number | null>(null);
  useEffect(() => {
    if (!DISCORD || !discordUser) return;
    if (real === "playing") {
      playingSince.current ??= Date.now();
      discordPresence(t("home.discord.presencePlaying"), sessionName ? stripColors(sessionName) : null, playingSince.current);
    } else if (real !== "connecting" && real !== "syncing") {
      playingSince.current = null;
      discordPresence(t("home.discord.presenceChoosing"), null, null);
    }
  }, [real, sessionName, discordUser]);

  // a phone running hot (Discord's thermal state, serious or worse): the lowest graphics tier
  // until it cools; the tier the player had comes back then
  const tierBeforeHeat = useRef<string | null>(null);
  useEffect(() => {
    if (!aa || !DISCORD) return;
    const hot = discord.thermal >= 2;
    if (hot && tierBeforeHeat.current === null) {
      tierBeforeHeat.current = aa.getConfig("BROWSER_QUALITY")?.value ?? "0";
      aa.setConfig("BROWSER_QUALITY", "1");
      console.info("discord: the phone is hot, graphics at Low");
    } else if (!hot && tierBeforeHeat.current !== null) {
      aa.setConfig("BROWSER_QUALITY", tierBeforeHeat.current);
      tierBeforeHeat.current = null;
    }
  }, [aa, discord.thermal]);
  useEffect(() => {
    const fresh = rounds.started - roundsCounted.current;
    roundsCounted.current = rounds.started;
    for (let i = 0; i < fresh; i++) countRound();
    document.documentElement.dataset.rounds = String(rounds.started);
    document.documentElement.dataset.roundsEnded = String(rounds.ended);
  }, [rounds]);

  // the network game's ping for play_stats: a reading soon after the start, then every few
  // seconds (getState() is cheap; API.md says to poll it)
  const networkGame = real === "playing";
  useEffect(() => {
    if (!aa || !networkGame) return;
    const read = () => {
      const s = aa.getState();
      sampleGame(s.ping, s.fps);
    };
    const first = window.setTimeout(read, 1000);
    const every = window.setInterval(read, PING_SAMPLE_MS);
    return () => {
      window.clearTimeout(first);
      window.clearInterval(every);
    };
  }, [aa, networkGame]);

  // an API call was refused: the line under the tile you are on
  useEffect(() => {
    if (!error || inGame) return;
    showNote(error.text, false, mode ? modeIndex(mode) : focused);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [error]);

  // the game's own menu key (menuOpen) toggles the page's menu while a game runs (not
  // while the Profile is open over it: there Esc steps back through the Profile). Inside
  // the open menu the keys are the page's, so a press reaches here only from the game
  // (the focus on the canvas, e.g. after a click on it). A match summary on screen takes
  // the first press (it closes); the next opens the menu
  const menuKey = useRef<() => void>(() => {});
  menuKey.current = () => {
    if (!inGame || profile || authUp || performance.now() - profileEscAt.current < 500) return;
    if (settingsUp) return closeSettings(true);
    if (summary && !menuOpen) return rewards.closeSummary();
    // the team panel at a join takes the first press: it goes for this room (the Esc menu keeps TEAMS)
    if (teamBarUp && !menuOpen) return setTeamBarHidden(roomFromRef.current?.url ?? "");
    // the chat's lines paged back (PageUp): the press takes them back to the newest; the next opens the menu
    if (!menuOpen && chatRef.current?.pagedBack()) return chatRef.current.page("end");
    screenWhy(menuOpen ? "game: the game's menu key closed the menu" : "menu: the game's menu key (menuOpen)");
    setMenuOpen((open) => !open);
  };
  useEffect(() => {
    if (menuPresses === 0) return;
    // the desktop client's way back out of Settings or a part its own menu opened: this menu, open, on that lane
    if (menuBack && inGame && !settingsUp) {
      menuFocus.current = laneOf(menuBack.act, menuBack.id);
      screenWhy("menu: back from " + menuBack.act + " (the desktop client's menu)");
      setMenuOpen(true);
      return;
    }
    menuKey.current();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [menuPresses]);

  // Esc in full screen is the menu key too (fullscreen.ts escapeInFullscreen): locked to the page
  // where the browser allows it, where the client still leaves it to the browser (sdl_shim.cpp
  // BrowserKey), so the page presses the menu key for it; where it left full screen anyway, the
  // menu opens as it went
  const escLeft = useRef<() => void>(() => {});
  escLeft.current = () => {
    if (menuOpen || profile || authUp || settingsUp || summary || trainingUp) return;
    screenWhy("menu: Esc left fullscreen");
    setMenuOpen(true);
  };
  const escLocked = useRef<() => void>(() => {});
  escLocked.current = () => {
    if (!chatOpen && !trainingUp) menuKey.current();
  };
  useEffect(() => {
    if (!inGame || EMBED || DISCORD) return;
    return escapeInFullscreen(
      () => escLeft.current(),
      () => escLocked.current()
    );
  }, [inGame]);

  // the menu opens on its home view with the focus inside (the keys become the page's);
  // closed, the focus goes back to the canvas and the keys to the game
  const menuWasOpen = useRef(false);
  useEffect(() => {
    if (menuOpen) {
      menuRef.current?.reset(menuDirect.current, menuFocus.current);
      menuDirect.current = null;
      menuFocus.current = null;
    } else {
      menuBackTo.current = null;
      if (menuWasOpen.current && document.body.classList.contains("is-game") && !profile) canvas?.focus({ preventScroll: true });
    }
    menuWasOpen.current = menuOpen;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [menuOpen]);

  // reports from the player card go to the room's /report while this game runs (or to
  // POST /v1/reports when the card knows the player's gid; platform/reports.ts)
  // On a server that is not ours a report goes to POST /v1/direct/reports with the
  // server's address and the chat lines this page saw there (chatLines: set once `chat` is made)
  const chatLines = useRef<ChatStore | null>(null);
  const foreignReport = !!roomFrom && !roomFrom.official && session === "playing" && directReportsOffered();

  // the team choice (TeamBar.tsx): a server that is not ours, a network game, the player on no team now or next round.
  // The server's own words say when only logged-in players play, and when this player's login went through
  // (communitySession: the same before the game shows, while the desktop client logs in on the connecting screen, and
  // while the browser fetches a map: `fetching` comes and goes in a game, and is no new stay)
  const communitySession = !!roomFrom && !roomFrom.official && (real === "playing" || real === "fetching");
  const communityGame = communitySession && inGame;
  const meNow = players.find((p) => p.local) ?? null;
  const meNowRef = useRef(meNow);
  meNowRef.current = meNow;
  const teamless = communityGame && !!meNow && meNow.teamId === null && meNow.nextTeamId === null;
  const [teamNeedsLogin, setTeamNeedsLogin] = useState(false);
  const [teamList, setTeamList] = useState<AaTeam[]>([]);
  const [teamWatch, setTeamWatch] = useState<ReadonlySet<string>>(loadTeamWatch);
  const [teamBarDue, setTeamBarDue] = useState(false);
  // the team change asked for last (teamPick.ts): the pressed team marked and the server's answer, in the panel and the menu
  const [teamPick, setTeamPick] = useState<TeamPick | null>(null);
  const teamPickRef = useRef(teamPick);
  teamPickRef.current = teamPick;
  // the panel stays up with the answer to a choice made from it (on the team now or next round, refused), then goes
  const teamPanelHold = communityGame && !!teamPick && teamPick.from.teamId === null && teamPick.from.nextTeamId === null;
  // the desktop client's own login on such a server: it runs, it went through, or it failed or took too long
  const [loginRun, setLoginRun] = useState<"running" | "done" | "failed" | null>(null);
  const loginRunRef = useRef(loginRun);
  loginRunRef.current = loginRun;
  // the join login runs once per connection to a room ("server|connect"): never again in the same stay, whatever the
  // session's state does meanwhile (a map fetch, a team step)
  const loginTriedFor = useRef<string | null>(null);
  const stayKey = () => (roomFromRef.current?.url ?? "") + "|" + connectSeq.current;
  // the login wait of earlier versions (rc.communityLogin.backoff) is gone (the quiet login is enough); its
  // stored waits go too, so nobody stays without a login at a join
  useEffect(() => {
    try {
      localStorage.removeItem("rc.communityLogin.backoff");
    } catch {
      // no storage
    }
  }, []);
  // when the page last sent a team change (teamAgainWanted)
  const teamChangeAt = useRef(0);
  // the kept passwords sent once on a server in this run (keptAnswerFor's `tried`), by "server|name": a 0.2.9 server
  // does not say that a login failed, so one is not sent again unasked. One the server took (its "logged in" line) is
  // sent again at the next join
  const keptTried = useRef(new Set<string>());
  // the last kept password sent ("server|name"), until the server's "logged in" or "Login failed" line. Names whose kept
  // password a server refused in this run (lower case): the prompt asks for it at the next login (keptAnswerFor's
  // `refused`); the page sends no login again by itself
  const keptSent = useRef<string | null>(null);
  const keptRefused = useRef(new Set<string>());
  const teamLogin = useRef(loadTeamLogin());
  const teamNoLogin = useRef(loadTeamLogin(TEAM_NO_LOGIN_KEY));
  // the player said NOT NOW (or CANCEL) to a linked ID's password at a join to a server that lets anyone play: no more
  // logins at a join to such servers in this run (servers that need a login still ask)
  const openDeclined = useRef(false);
  // the team the player chose when the server said "log in first": chosen again once the login went through
  const teamWanted = useRef<{ join: number } | { create: true } | null>(null);
  useEffect(() => {
    const url = roomFrom?.url ?? "";
    // a server that said so before: the login comes at once (the effect below)
    setTeamNeedsLogin(teamLogin.current.has(url));
    setLoginRun(null);
    setJoinHold(false);
    teamWanted.current = null;
    if (!communitySession || !aa) return;
    const off = aa.on("console", (e: AaConsoleEvent) => {
      if (NO_PLAY_ACCESS.test(e.text)) {
        setTeamNeedsLogin(true);
        if (url && !teamLogin.current.has(url)) {
          teamLogin.current.add(url);
          storeTeamWatch(teamLogin.current, TEAM_LOGIN_KEY);
        }
      } else if (LOGGED_IN.test(e.text)) {
        const me = meNowRef.current;
        if (me && stripColors(e.text).includes(stripColors(me.name))) {
          for (const k of [...keptTried.current]) if (k.startsWith(loginServer() + "|")) keptTried.current.delete(k);
          if (keptSent.current?.startsWith(loginServer() + "|")) keptRefused.current.delete(keptSent.current.slice(loginServer().length + 1));
          keptSent.current = null;
          setTeamNeedsLogin(false);
          setLoginRun((r) => (r === "running" ? "done" : r));
        }
      } else if (LOGIN_FAILED.test(e.text) || NO_GLOBAL_ID.test(e.text)) {
        // a server with no authentication at all says so in its own line, without "Login failed"
        setLoginRun((r) => (r === "running" ? "failed" : r));
        const sent = keptSent.current;
        keptSent.current = null;
        if (sent?.startsWith(loginServer() + "|") && LOGIN_FAILED.test(e.text)) {
          // a kept password refused (one changed since?): the next request asks for it
          keptRefused.current.add(sent.slice(loginServer().length + 1));
        }
        if (NO_GLOBAL_ID.test(e.text) && url && !teamNoLogin.current.has(url)) {
          teamNoLogin.current.add(url);
          storeTeamWatch(teamNoLogin.current, TEAM_NO_LOGIN_KEY);
        }
      }
    });
    return () => {
      off();
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [communitySession, aa, roomFrom?.url]);
  useEffect(() => {
    setTeamBarDue(false);
    if (!communityGame) return;
    // a moment in the room first: the server puts most players on a team itself. After a login, a short one: the server
    // may team the player now
    const after = loginRunRef.current === "done" || loginRunRef.current === "failed" ? 1000 : TEAM_BAR_AFTER_MS;
    const due = window.setTimeout(() => setTeamBarDue(true), after);
    return () => window.clearTimeout(due);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [communityGame, roomFrom?.url]);
  // another room: no pick, and not the last room's teams (the menu's TEAMS waits for this room's)
  useEffect(() => {
    setTeamPick(null);
    setTeamList([]);
  }, [roomFrom?.url]);
  // the answer: the player's teams (now, next round), the server's lines, no answer for a while, then the pick goes
  useEffect(() => {
    const p = teamPick;
    if (!p || !meNow || pickDone(p.state)) return;
    const s = pickByTeams(p, meNow);
    if (s && s !== p.state) setTeamPick({ ...p, state: s });
    // a wait for a full team: the kept wish seen as the next team, so that its end shows (pickByTeams "dropped")
    else if (p.state === "waiting" && !p.wish && meNow.nextTeamId === p.team) setTeamPick({ ...p, wish: true });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [meNow?.teamId, meNow?.nextTeamId, teamPick]);
  const pickOpen = !!teamPick && !pickDone(teamPick.state);
  useEffect(() => {
    if (!aa || !pickOpen) return;
    return aa.on("console", (e: AaConsoleEvent) => {
      const p = teamPickRef.current;
      const me = meNowRef.current;
      if (!p || !me || pickDone(p.state)) return;
      const r = pickByLine(p, e.text, me.name);
      if (r) setTeamPick((x) => (x && x.at === p.at ? { ...x, state: r.state, reason: r.reason } : x));
    });
  }, [aa, pickOpen]);
  useEffect(() => {
    const p = teamPick;
    if (!p) return;
    const at = p.at;
    const state = p.state;
    const ms = state === "pending" ? PICK_SLOW_MS : state === "now" ? 3000 : state === "next" ? 6000 : state === "refused" || state === "dropped" ? 9000 : 0;
    if (!ms) return;
    const timer = window.setTimeout(
      () => setTeamPick((x) => (!x || x.at !== at || x.state !== state ? x : state === "pending" ? { ...x, state: "slow" } : null)),
      ms
    );
    return () => window.clearTimeout(timer);
  }, [teamPick]);
  // the panel goes soon after the server took the choice (from the next round, kept until the teams' balance allows it,
  // or no answer): the chat says what the server made of it, and the Esc menu keeps the teams. It comes back in another room, with a refusal, or when the wish is gone
  const [teamWishTaken, setTeamWishTaken] = useState(false);
  // the room whose team panel Esc put away (menuKey)
  const [teamBarHidden, setTeamBarHidden] = useState<string | null>(null);
  // A wait for a place on a full team keeps the panel while the player is on no team (it says so, and other teams stay a
  // choice); once the server puts the player on a team meanwhile, the Esc menu's TEAMS keeps it
  const waitingTeamless = teamPick?.state === "waiting" && (meNow?.teamId ?? null) === null;
  useEffect(() => {
    const state = teamPick?.state;
    if (state === "refused" || state === "dropped" || state === "pending" || waitingTeamless) return setTeamWishTaken(false);
    if (state !== "next" && state !== "waiting" && state !== "slow") return;
    const timer = window.setTimeout(() => setTeamWishTaken(true), 1500);
    return () => window.clearTimeout(timer);
  }, [teamPick?.state, teamPick?.at, waitingTeamless]);
  const nextTeamBefore = useRef<number | null>(null);
  useEffect(() => {
    const next = meNow?.nextTeamId ?? null;
    const dropped = nextTeamBefore.current !== null && next === null && (meNow?.teamId ?? null) === null;
    nextTeamBefore.current = next;
    if (dropped || ((meNow?.teamId ?? null) !== null && teamPickRef.current?.state !== "waiting")) setTeamWishTaken(false);
  }, [meNow?.teamId, meNow?.nextTeamId]);
  useEffect(() => setTeamWishTaken(false), [roomFrom?.url]);
  // the teams, read each second while the choice can show: no team, the answer awaited, or the menu open in a network game.
  // On the desktop client the whole network game: its own Esc menu has TEAMS only when this list says it is a team game,
  // and the page's menu is not open then
  const teamsWanted = teamless || teamPanelHold || !!teamPick || ((menuOpen || isDesktop()) && inGame && session === "playing");
  useEffect(() => {
    if (!teamsWanted || !aa?.getTeams) return;
    // a list as it was keeps the one held: no new render each second for nothing
    const read = () => {
      const next = aa.getTeams?.() ?? [];
      setTeamList((was) => (JSON.stringify(was) === JSON.stringify(next) ? was : next));
    };
    read();
    const again = window.setInterval(read, 1000);
    return () => window.clearInterval(again);
  }, [teamsWanted, aa]);
  // a wait for a team that is gone
  useEffect(() => {
    const p = teamPick;
    if (p && pickByList(p, teamList)) setTeamPick({ ...p, state: "dropped" });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [teamList]);
  // communityLogin.ts: a community server's request for the account's own login is answered with a one-time
  // password (the desktop client and the browser; never a guest). LOG IN (the team bar, the menu) fetches it and starts the login itself (sendLogin); a request the
  // player did not start asks first (AuthPrompt's account step), then this server is answered at once for the run
  const communityLogin = platform.mode === "platform" ? communityLoginOf(platform.user, platform.config) : null;
  const communityOn = () => settingsStore.page(COMMUNITY_LOGIN_KEY) !== "off";
  // the account's linked old IDs (name@forums): LOG IN uses one by default, so the player keeps the rights server admins
  // gave it. Read at sign-in and each time Settings or the Profile opens or closes (a link made or chosen meanwhile).
  // The desktop client: the ID in use is also the login token's "play as" (playAsWanted; a link made in the browser)
  const [linkedIds, setLinkedIds] = useState<LinkedIdInfo[] | null>(null);
  const linkingOn = platform.mode === "platform" && platform.config.features.linking === true;
  useEffect(() => {
    if (!communityLogin || !linkingOn || platform.mode !== "platform") return setLinkedIds(null);
    let live = true;
    const url = platform.apiUrl;
    getLinkedIds(url)
      .then(async (ids) => {
        if (!live) return;
        // the IDs first: a failed play-as write below must not leave the page without them
        setLinkedIds(ids);
        const want = isDesktop() ? playAsWanted(communityChoiceOf(settingsStore.page(COMMUNITY_LOGIN_KEY), communityLogin, ids), ids) : null;
        if (want) {
          await setPlayAs(url, want.gid);
          const now = await getLinkedIds(url);
          if (live) setLinkedIds(now);
        }
      })
      .catch(() => {});
    return () => {
      live = false;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [communityLogin, linkingOn, settingsOpen, profileOpen]);
  const communityChoice = () => communityChoiceOf(settingsStore.page(COMMUNITY_LOGIN_KEY), communityLogin, linkedIds);
  // the page's login: the game's own (aa.login), which the server gets as an AuthWanted message, no chat
  // line. A typed /login goes through a stock server's chat spam protection, and logins at each join got players kicked
  // and banned there. The server asks for the password the same way after either. A client with no aa.login:
  // the /login line. False when it could not go
  const sendLogin = (id: string): boolean => {
    if (!aa) return false;
    loginTypedAt.current = Date.now();
    loginWanted.current = loginNameOf("/login " + id);
    const sent = aa.login ? aa.login(id) : aa.chat("/login " + id);
    return sent;
  };
  // LOG IN with a linked old ID: name@forums, with the plain name ("Blue Comet@forums", loginLineOf). A password the OS store keeps answers at once (keptAnswerFor: the
  // player started it); else the prompt asks for it, with "remember on this computer"
  // auto: the page's own login at a join; one the game refuses ends it, no chat (refusedLoginStep)
  const startLinkedLogin = (gid: string, auto = false) => {
    const line = loginLineOf(gid);
    if (!aa || sendLogin(plainGid(gid))) return;
    let requestWaiting = false;
    try {
      requestWaiting = aa.getState().authPending === true;
    } catch {
      // no state: as no request
    }
    const step = refusedLoginStep({ auto, hasLogin: !!aa.login, requestWaiting });
    if (step === "failed") {
      console.info("community login: no automatic login (the game sent none)");
      setLoginRun((r) => (r === "running" ? "failed" : r));
    } else if (step === "chat") window.setTimeout(() => chatRef.current?.open(line), 0);
  };
  // the name of the linked old ID chosen for game servers, as a server's request names it (lower case), else null
  const chosenLinkedName = () => {
    const choice = communityChoice();
    return choice.kind === "linked" ? loginNameOf(loginLineOf(choice.login))?.toLowerCase() ?? null : null;
  };
  const pendingLogin = useRef<PendingLogin | null>(null);

  const approvedLogins = useRef(new Set<string>());
  const loginServer = () => roomFromRef.current?.url ?? sessionName;
  const answerWithAccount = async (request: NonNullable<typeof auth>) => {
    if (platform.mode !== "platform" || !communityLogin) return;
    setAutoAuth(request);
    try {
      let pending = pendingLogin.current;
      pendingLogin.current = null;
      const sentByPage = !!pending && Date.now() - pending.at <= PENDING_MS;
      if (!pending || !sentByPage) {
        const otp = await getCommunityOtp(platform.apiUrl);
        pending = { login: otp.login, password: otp.password, at: Date.now() };
      }
      // the platform's login and the one the page knows are the same, and the server asks for it
      if (pending.login.toLowerCase() !== communityLogin.toLowerCase() || !asksFor(request, pending.login, sentByPage))
        throw new Error("the server asks for " + request.username);
      approvedLogins.current.add(loginServer());
      const password = pending.password;
      answerAuth(() => aa?.auth(request.username, password), request);
    } catch (e) {
      console.info("community login: no automatic answer (" + String(e instanceof Error ? e.message : e) + ")");
      setAutoAuth(null); // the prompt shows
      setLoginRun((r) => (r === "running" ? "failed" : r));
      setJoinHold(false);
    }
  };
  // auto: the page's own login (joinLogin, below): a failure ends it and the team step shows LOG IN, no chat line
  const startCommunityLogin = async (auto = false) => {
    if (platform.mode !== "platform" || !aa) return;
    try {
      const otp = await getCommunityOtp(platform.apiUrl);
      pendingLogin.current = { login: otp.login, password: otp.password, at: Date.now() };
      if (!sendLogin(otp.login)) throw new Error("not in a game");
    } catch (e) {
      pendingLogin.current = null;
      if (auto) {
        console.info("community login: no automatic login (" + String(e instanceof Error ? e.message : e) + ")");
        setLoginRun((r) => (r === "running" ? "failed" : r));
        return;
      }
      console.info("community login: LOG IN by hand (" + String(e instanceof Error ? e.message : e) + ")");
      window.setTimeout(() => chatRef.current?.open("/login "), 0);
    }
  };
  // a login the OS password store keeps (W5, name@forums): the game asks the page first; the same rule as the account
  const keptKey = (request: NonNullable<typeof auth>) => loginServer() + "|" + request.username.toLowerCase();
  const answerKept = (request: NonNullable<typeof auth>) => {
    if (!aa?.authStored) return;
    approvedLogins.current.add(loginServer());
    keptTried.current.add(keptKey(request));
    keptSent.current = keptKey(request);
    answerAuth(() => aa.authStored?.(), request);
  };
  const sentByPage = !!pendingLogin.current && Date.now() - pendingLogin.current.at <= PENDING_MS;
  const authApproved = approvedLogins.current.has(loginServer());
  const authAnswer = auth ? answerFor(auth, communityLogin, communityOn(), sentByPage, authAsked || sentByPage, authApproved) : "prompt";
  // a request for the platform's own authority: no kept password (it is another ID's) and none kept from it
  const ownRequest = !!auth && platform.mode === "platform" && ownAuthorityRequest(auth, platform.config.communityAuthority || platform.config.authority);
  const keptRefusedNow = !!auth && keptRefused.current.has(auth.username.toLowerCase());
  const keptAnswer = auth && authAnswer === "prompt" && !ownRequest && aa?.authStored ? keptAnswerFor(auth, authAsked, authApproved, keptTried.current.has(keptKey(auth)), authAsked ? loginWanted.current : null, keptRefusedNow) : "prompt";
  useEffect(() => {
    if (!auth || auth === answered || auth === autoAuth || session !== "playing") return;
    // a match watched: the page answers no server with a login; one the player did not ask for is dropped
    if (roomFrom?.entry.tourWatch) {
      if (!authAsked) answerAuth(() => aa?.authCancel());
      return;
    }
    if (authAnswer === "auto") void answerWithAccount(auth);
    else if (keptAnswer === "auto") answerKept(auth);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [auth, session]);
  useEffect(() => {
    // a new room: its own question
    pendingLogin.current = null;
  }, [roomFrom?.url]);
  // the login LOG IN sends: the linked old ID or the account (Settings' choice), else /login by hand
  const loginAsChosen = (auto: boolean) => {
    const choice = communityChoice();
    if (choice.kind === "account") void startCommunityLogin(auto);
    else if (choice.kind === "linked") startLinkedLogin(choice.login, auto);
    else window.setTimeout(() => chatRef.current?.open("/login "), 0);
  };
  const loginAsChosenRef = useRef(loginAsChosen);
  loginAsChosenRef.current = loginAsChosen;
  // joinLogin: a player with an account
  // logs in at each join to a community server without a question (the page starts the login: the player's own act,
  // as LOG IN). On a server that said it lets only logged-in players play (rc.teams.login), or that keeps the player off a
  // team, the connecting screen waits on its login step, and the team step comes when the server's "logged in" line
  // comes, on a failure, or after JOIN_LOGIN_MS; a team chosen meanwhile is chosen again. Once per connection, never on a
  // server backed off after a kick or a failure (backOff). On a server that lets anyone
  // play the login runs while the player plays, and a failure shows nothing; which servers and IDs: joinLoginWanted
  const autoLoginOn = !!communityLogin && communityOn() && communityChoice().kind !== "off";
  useEffect(() => {
    if (!communitySession || loginTriedFor.current === stayKey() || !autoLoginOn || !aa) return;
    // not before the linked IDs are known: without them the choice is the account, not the old ID the player keeps
    if (linkingOn && linkedIds === null) return;
    const wanted = joinLoginWanted({
      needsLogin: teamNeedsLogin,
      noGlobalIds: teamNoLogin.current.has(roomFromRef.current?.url ?? ""),
      choice: communityChoice().kind,
      canKeep: !!aa.authStored,
      declined: openDeclined.current
    });
    if (!wanted) return;
    // not before the client has this player: a /login with no player reaches no one (at a join to a server
    // in rc.teams.login it went 0.9 s after the join with no player yet, was lost, and the login ran out after
    // JOIN_LOGIN_MS with LOG IN on the team step)
    const me = meNowRef.current;
    if (!me || (teamNeedsLogin && (me.teamId !== null || me.nextTeamId !== null))) return;
    loginTriedFor.current = stayKey();
    setLoginRun("running");
    if (teamNeedsLogin && !gameShown) setJoinHold(true);
    loginAsChosen(true);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [communitySession, teamNeedsLogin, autoLoginOn, aa, !!meNow, linkingOn && linkedIds === null]);
  useEffect(() => {
    if (loginRun !== "running") {
      setJoinHold(false);
      if (loginRun === "done") {
        const wanted = teamWanted.current;
        teamWanted.current = null;
        const me = meNowRef.current;
        // not when a team change went a moment ago (the player's own, still on its way): the panel stays for another
        if (wanted && me && me.teamId === null && me.nextTeamId === null && teamAgainWanted(teamChangeAt.current, Date.now())) {
          teamChangeAt.current = Date.now();
          if ("join" in wanted) aa?.joinTeam?.(wanted.join);
          else aa?.createTeam?.();
        }
      }
      return;
    }
    // not soon after a login went
    const fail = () => {
      if (Date.now() - loginTypedAt.current < JOIN_LOGIN_SENT_MS) {
        late = window.setTimeout(fail, 500);
        return;
      }
      console.info("community login: no answer in " + JOIN_LOGIN_MS / 1000 + " s");
      setLoginRun((r) => (r === "running" ? "failed" : r));
    };
    let late = window.setTimeout(fail, JOIN_LOGIN_MS);
    return () => window.clearTimeout(late);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [loginRun]);
  // a server's question that needs the player (a linked ID's password, a refused answer): the game shows, with the prompt
  useEffect(() => {
    if (joinHold && auth && auth !== answered && authAnswer !== "auto" && keptAnswer !== "auto") setJoinHold(false);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [auth, joinHold]);
  // the team step (TeamBar.tsx). A server that lets only logged-in players play: the account's login runs by itself
  // (logging); with no account (a guest, nobody signed in), one act opens the Profile's sign-in, where an account is
  // also made, and the login runs by itself once it is there (account); an account whose login did not go through gets
  // one LOG IN (login). Without a platform that has accounts, LOG IN opens the chat's /login line
  const accountLogin = !!communityLogin;
  const accountsOffered = platform.mode === "platform" && platform.config.features.accounts === true;
  const teamStep: TeamStep = teamStepOf({ loginRunning: loginRun === "running" && teamNeedsLogin, needsLogin: teamNeedsLogin, accountLogin, accountsOffered });
  const spectateHere = () => {
    const url = roomFrom?.url;
    if (spectatorBefore.current === null && aa) spectatorBefore.current = aa.getConfig("SPECTATOR_MODE_1")?.value ?? "0";
    aa?.setSpectating?.(true);
    setMenuOpen(false);
    if (!url) return;
    setTeamWatch((old) => {
      const next = new Set(old).add(url);
      storeTeamWatch(next);
      return next;
    });
  };
  // a JOIN (the panel, the menu): the game's own team wish; the menu stays open with the answer
  const joinPick = (team: AaTeam) => {
    const me = meNowRef.current;
    if (!me || !aa?.joinTeam) return;
    teamWanted.current = { join: team.id };
    setTeamPick(pickOf(team, me, performance.now()));
    teamChangeAt.current = Date.now();
    aa.joinTeam(team.id);
  };
  // STOP WAITING (a wait for a place on a full team): the wish for the player's own team, the classic menu's way to keep
  // it. A player on no team has no such act (the game sends no wish for no team): another team or SPECTATE
  const stopWait = () => {
    const me = meNowRef.current;
    if (!me || me.teamId === null || !aa?.joinTeam) return;
    teamWanted.current = null;
    setTeamPick(null);
    teamChangeAt.current = Date.now();
    aa.joinTeam(me.teamId);
  };
  const teamChoice: TeamChoice | null =
    (teamless || teamPanelHold) && (teamNeedsLogin || loginRun === "running" || !!aa?.getTeams)
      ? {
          step: teamStep,
          server: stripColors(roomFrom?.entry.name || sessionName),
          teams: teamList,
          pick: teamPick,
          onJoin: joinPick,
          onStopWait: meNow && meNow.teamId !== null ? stopWait : null,
          onNew: () => {
            const me = meNowRef.current;
            teamWanted.current = { create: true };
            if (me) setTeamPick(pickOf("new", me, performance.now()));
            teamChangeAt.current = Date.now();
            aa?.createTeam?.();
          },
          onSpectate: spectateHere,
          onLogin: () => {
            setMenuOpen(false);
            if (!accountLogin) {
              window.setTimeout(() => chatRef.current?.open("/login "), 0);
              return;
            }
            // the player's own press: the login as Settings chose it, the account where Settings turned it off
            const choice = communityChoice();
            loginTriedFor.current = stayKey();
            setLoginRun("running");
            if (choice.kind === "linked") startLinkedLogin(choice.login);
            else void startCommunityLogin(true);
          },
          onAccount: () => {
            setMenuOpen(false);
            openProfile("signin");
          }
        }
      : null;
  // the in-game menu's TEAMS: a player on a team in any team game, ours or not (not a tournament match,
  // where the room seats the teams, nor watching one)
  const teamSwitch: TeamChoice | null =
    !teamChoice && inGame && session === "playing" && !tourGame && !tourWatch && !!meNow && meNow.teamId !== null && !!aa?.joinTeam && teamGame(teamList)
      ? {
          step: "teams",
          server: stripColors(roomFrom?.entry.name || sessionName),
          teams: teamList,
          current: meNow.teamId,
          pick: teamPick,
          onJoin: joinPick,
          onStopWait: stopWait,
          onNew: null,
          onSpectate: spectateHere,
          onLogin: () => {},
          onAccount: () => {}
        }
      : null;
  const teamBarUp = !!teamChoice && teamBarDue && !teamWishTaken && !(roomFrom && (teamWatch.has(roomFrom.url) || teamBarHidden === roomFrom.url));
  const teamShown = teamChoice;
  const teamSwitchShown = teamSwitch;
  const canReport = foreignReport || (!!roomServerId && session === "playing" && platform.mode === "platform" && reportsOffered());
  const report = useCallback(
    async (target: ReportTarget, reason: ReasonId, note: string): Promise<ReportResult> => {
      const from = roomFromRef.current;
      if (from && !from.official) {
        const code = REASONS.find((r) => r.id === reason)?.code ?? "other";
        const address = from.entry.direct?.key ?? from.url;
        // the lines' clock: performance.now() when each came, as Unix seconds
        const offset = Date.now() / 1000 - performance.now() / 1000;
        const lines: DirectLine[] = (chatLines.current?.get() ?? [])
          .filter((e) => (e.kind === "say" || e.kind === "team" || e.kind === "whisper") && !e.dm)
          // what was said, not the page's stars (filterEntry keeps it as raw)
          .map((e) => ({ name: e.from?.name ?? "", text: e.raw ?? e.text, at: Math.round(offset + e.at / 1000) }));
        const sent = await sendDirectReport(address, target.name, code, note.replace(/\s+/g, " ").trim().slice(0, NOTE_MAX), lines);
        if (sent === "sent") return { ok: true, text: t("game.report.sentDirect") };
        if (sent === "limited") return { ok: false, text: t("game.report.tooMany"), limited: true };
        return { ok: false, text: sent === "unavailable" ? t("game.report.directNotTaken") : t("game.report.failed"), limited: false };
      }
      const room: RoomLine = {
        say: (line) => !!aa && aa.chat(line),
        listen: (fn) => (aa ? aa.on("console", (e: AaConsoleEvent) => fn(e.text)) : () => {})
      };
      return sendReport(target, reason, note, roomServerId, room);
    },
    [aa, roomServerId]
  );

  // the game's CHAT key (chatOpen) opens the chat overlay's line, with the prefill of a
  // template instant chat; not while the menu or the Profile has the left of the screen.
  // The first time this browser opens it in an official room (a server with platform login,
  // like rewardGame), the code of conduct in one line for 10 s too; remembered as a bare
  // "seen" flag (components/Docs.tsx), so the line says what applies before anyone types.
  useEffect(() => {
    if (chatPresses === 0 || !inGame || menuOpen || profile) return;
    // the desktop client's own line handed over (text it cannot show): the page's line shows for this one line
    if (chatHandover) {
      setHandoverLine(true);
      document.body.classList.remove("is-classic-chat");
    }
    chatRef.current?.open(chatPrefill);
    if (!rewardGame || conductLineSeen()) return;
    markConductLineSeen();
    setConductLine(true);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [chatPresses]);

  // the game's console scroll keys (PageUp/PageDown/End, the `chatScroll` event) page through the
  // chat lines at rest; the open panel has its own keys
  useEffect(() => {
    if (!aa) return;
    return aa.on("chatScroll", (e: { dir?: string }) => {
      if (e?.dir === "up" || e?.dir === "down" || e?.dir === "end") chatRef.current?.page(e.dir);
    });
  }, [aa]);

  // the Console: the chat panel on its raw log, from the game's CONSOLE_INPUT key
  // (consoleOpen), or ` on the home screen (not in the Esc menu). In a game not while the
  // menu or the Profile has the left of the screen; out of one only over the queue itself
  // (no stage, no Profile), where the focus goes back when it closes
  const openConsole = useCallback(() => {
    if (loading || !aa || profile) return;
    if (inGame ? menuOpen : !!mode) return;
    if (!inGame && !chatOpenRef.current) {
      const el = document.activeElement as HTMLElement | null;
      consoleReturn.current = el && el !== document.body ? el : null;
    }
    chatRef.current?.openConsole();
  }, [aa, inGame, loading, menuOpen, mode, profile]);

  useEffect(() => {
    if (consolePresses > 0) openConsole();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [consolePresses]);

  // what the Console line runs: plain text is a setting or a console command, run here at
  // the owner's level exactly as typed (aa.console); /... goes to the room as typed
  // (aa.chat: the room's own commands and spam limits, as on the desktop). The answers are
  // the game's own lines; the page only says when it could not run the line at all
  const runConsole = useCallback(
    (text: string) => {
      logInput(text);
      noteLogin(text);
      if (!aa) {
        logNote(t("home.console.notLoaded"));
        return;
      }
      if (text.startsWith("/")) {
        if (aa.chat(text)) return;
        const now = aa.getState().state;
        logNote(
          now === "local"
            ? t("home.console.trainingNoRoom")
            : now === "playing"
              ? t("home.console.waitRound")
              : t("home.console.joinFirst")
        );
        return;
      }
      if (!aa.console(text)) logNote(t("home.console.refused"));
    },
    [aa]
  );

  // CHAT_ONLY_WHEN_TYPING as the game has it: the overlay follows a change from the game's console too
  const [chatTypingOnly, setChatTypingOnly] = useState(false);
  useEffect(() => {
    if (!aa) {
      setChatTypingOnly(false);
      return;
    }
    return watchChatOnlyWhenTyping(aa, setChatTypingOnly);
  }, [aa]);

  // the setting names the Console line completes, and a setting's current value (its ghost)
  const settings = useMemo<Settings | null>(
    () =>
      aa
        ? {
            names: (prefix) => {
              try {
                return aa.listConfig(prefix).map((c) => c.name).sort();
              } catch {
                return [];
              }
            },
            value: (name) => {
              try {
                return aa.getConfig(name)?.value ?? null;
              } catch {
                return null;
              }
            }
          }
        : null,
    [aa]
  );

  // the room's lines (chat/useChat.ts) while a game runs: chat, deaths, rounds, who came and went
  const playersNow = players.length ? players : state?.players ?? [];

  // in a platform room's game: the room and this page's own player there (room_joined), which
  // the room's roster names too, so the platform knows where its page players play (a desktop
  // browser, a phone, the X embed); once per connection (net ids are per session), sent now
  const localId = real === "playing" && gameServerId && !tourWatch ? playersNow.find((p) => p.local)?.id : undefined;
  const joinedSent = useRef("");
  useEffect(() => {
    if (localId == null || !gameServerId) {
      if (real !== "playing") joinedSent.current = "";
      return;
    }
    const key = gameServerId + " " + localId;
    if (joinedSent.current === key) return;
    joinedSent.current = key;
    track("room_joined", { server: gameServerId, netId: localId });
    flush(false);
  }, [real, gameServerId, localId]);

  // who the official room's players are: the accounts or guests its
  // server verified, by network id (platform/friends.ts), for the card's ADD FRIEND and MUTE,
  // /f and /mute, and to leave a muted player's chat out in every room
  const socialRoom = roomServerId && real === "playing" && (friendsLive || mutesOn(platform)) ? roomServerId : null;
  const others = useMemo(() => playersNow.filter((p) => !p.bot && !isMe(p)).map((p) => p.id), [playersNow]);
  const roomPlayers = useRoomPlayers(socialRoom, others);
  // the tronstats nicknames over the cycles, in the scores, the feed and the chat (platform/nicknames.ts): the server's, while
  // the player chose them (Settings, HUD & CHAT); a server the platform cannot ask keeps the players' own names. The same
  // answer gives the players' logins to the device's recordings while the player records their games
  const nicknamesOn = useTronstatsNames();
  const recordingOn = useRecordPrefs().on;
  useServerNicknames(aa, (nicknamesOn || recordingOn) && real === "playing" ? nickWhere : null, playersNow, nicknamesOn);
  const mutedUsers = useMutes();
  const mutedIds = useMemo(() => {
    const ids = new Set<number>();
    for (const [id, p] of roomPlayers.byNetId) if (mutedUsers.has(p.user.userId)) ids.add(id);
    return ids;
  }, [roomPlayers.byNetId, mutedUsers]);

  // another server's game (a community server, Direct Connect): no room list, but the logins the server lists for its
  // players' names, and an account's own login names its handle (platform/cardFriend.ts)
  const loginRoom = !socialRoom && friendsLive && real === "playing" && !tourWatch && nickWhere ? nickWhere : null;
  const playersRef = useRef(playersNow);
  playersRef.current = playersNow;
  const friendsListRef = useRef(friendsList);
  friendsListRef.current = friendsList;
  // who a player of this game is to the platform, asked now (the card's ADD FRIEND, or the reason there is none)
  const friendReach = useCallback(
    async (p: AaPlayer): Promise<FriendReach> => {
      if (platform.mode !== "platform") return { kind: "none" };
      if (socialRoom) {
        const known = roomPlayers.byNetId.get(p.id);
        const info = known ?? (await roomPlayers.lookup(p.id)) ?? undefined;
        return reachOfRoom(info);
      }
      if (!loginRoom) return { kind: "none" };
      try {
        const logins = await getServerNicknames(platform.apiUrl, loginRoom);
        const login = loginOfName(p.name, logins, playersRef.current.map((x) => x.name));
        const own = [platform.config.communityAuthority, platform.config.authority];
        const handle = handleOfLogin(login, own);
        if (handle) return { kind: "handle", handle, friend: friendStateOf(friendsListRef.current, handle) };
        // an old ID (name@forums): the platform says if an account linked it and takes requests by it, never which account
        const oldId = oldIdOfLogin(login, own);
        const state = oldId ? await getFriendLogin(platform.apiUrl, oldId) : null;
        if (oldId && state && state !== "self") return { kind: "linked", login: oldId, friend: state };
        return /^g-/i.test(login ?? "") ? { kind: "guest" } : { kind: "none" };
      } catch (e) {
        console.info("server logins not read: " + String(e));
        return { kind: "none" };
      }
    },
    [platform, socialRoom, loginRoom, roomPlayers]
  );

  // a friend request for a player of this room (by network id: the account its server
  // verified; on another server the handle of the account's own login, or the old ID it linked)
  // or a typed handle; the line the chat or the card says
  const askFor = useCallback(
    async (typed: string, p: AaPlayer | null): Promise<string> => {
      if (platform.mode !== "platform" || !friendsOn(platform)) return t("home.social.friendsOff");
      if (!friendsAccount(platform)) return t("home.social.needAccount");
      const name = p?.name ?? typed;
      // a player the room did not know yet (a join a moment ago, a page that just came back) is asked about once more first
      const reach = p ? await friendReach(p) : null;
      if (reach && reach.kind === "guest") return t("game.card.guestNoFriend", { name });
      if (reach && reach.kind !== "room" && reach.kind !== "handle" && reach.kind !== "linked") return t("game.card.noAccountFriend", { name });
      try {
        const answer = await askFriend(
          platform.apiUrl,
          reach?.kind === "room" && socialRoom ? { serverId: socialRoom, netId: p!.id } : { handle: reach?.kind === "handle" ? reach.handle : reach?.kind === "linked" ? reach.login : typed.replace(/^@/, "") }
        );
        roomPlayers.refresh();
        void refreshFriends().catch(() => {});
        return answer.state === "friends" ? t("home.social.friendsNow", { name }) : t("home.social.requestSent", { name });
      } catch (e) {
        return socialText(e, name);
      }
    },
    [platform, roomPlayers, socialRoom, friendReach]
  );

  // a mute through the platform for a verified player; null when it cannot (the chat then
  // mutes by name for this room)
  const muteFor = useCallback(
    async (p: AaPlayer, on: boolean): Promise<string | null> => {
      const known = roomPlayers.byNetId.get(p.id);
      if (!mutesOn(platform) || !known) return null;
      try {
        await setMute(known.user.userId, on);
        roomPlayers.refresh();
        return on ? t("home.social.mutedEverywhere", { name: p.name }) : t("home.social.unmuted", { name: p.name });
      } catch (e) {
        return t("home.social.notMuted", { why: socialText(e, p.name) });
      }
    },
    [platform, roomPlayers]
  );

  // a direct message to the friend of a typed name or handle: "" when sent (the
  // stream brings it back as a line), the reason when not, null when no friend is called that
  const messageFriend = useCallback(
    async (typed: string, text: string): Promise<string | null> => {
      if (platform.mode !== "platform" || !friendsAccount(platform)) return null;
      const want = typed.trim().replace(/^@/, "").replace(/_/g, " ").toLowerCase();
      const friend = friendsList?.friends.find((f) => f.user.name.toLowerCase() === want || f.user.handle.toLowerCase() === want);
      if (!friend) return null;
      try {
        await sendMessage(platform.apiUrl, friend.user.userId, text);
        return "";
      } catch (e) {
        return t("home.social.notSent", { why: messageText(e, friend.user.name) });
      }
    },
    [platform, friendsList]
  );

  const messageUser = useCallback(
    async (userId: string, text: string): Promise<string> => {
      if (platform.mode !== "platform") return t("home.social.noPlatform");
      try {
        await sendMessage(platform.apiUrl, userId, text);
        return "";
      } catch (e) {
        return t("home.social.notSent", { why: messageText(e) });
      }
    },
    [platform]
  );

  const social = useMemo<ChatSocial | null>(
    () => (socialRoom || friendsAccount(platform) ? { mute: muteFor, friend: askFor, message: messageFriend, messageTo: messageUser } : null),
    [socialRoom, platform, muteFor, askFor, messageFriend, messageUser]
  );
  // a server that is not ours: its lines through the page's own chat filter
  const foreignRoom = !!roomFrom && !roomFrom.official;
  const chat = useChat(aa, playingNow, playersNow, chatUtf8 && real === "playing", social, foreignRoom);
  chatLines.current = chat.store;

  // a typed name the platform refused after its sheet closed (Esc and a close keep the edit; the name stays as it was): the
  // reason, once, where the player is now (the open sheet shows it itself: Settings' row, the Profile's notice)
  const refusedAt = player.refused?.at;
  useEffect(() => {
    if (!refusedAt || !player.refused || settingsUp || profile) return;
    const text = t("settings.row.name.refused", { name: player.refused.name });
    if (inGame) {
      chat.addDirect(chatNote(text, performance.now()));
      if (isDesktop()) hostConsoleNote(text);
    } else {
      showNote(text, false, focused);
      window.setTimeout(() => setNote((n) => (n && n.text === text ? null : n)), NAME_NOTE_MS);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [refusedAt]);
  lastChatId.current = () => {
    const heard = audible(chat.store.get(), chat.mutes, mutedIds);
    return heard.length ? heard[heard.length - 1].id : 0;
  };
  const chatUnread = useChatUnread(chat.store, chat.mutes, mutedIds, chatSeen);

  // a direct message, either way, while a game runs: a whisper line in the chat overlay, with the
  // friend's room when they play elsewhere (their presence)
  const dmContext = useRef({ friends: friendsList, me: "", myName: "", room: gameServerId, add: chat.addDirect, on: playingNow });
  dmContext.current = {
    friends: friendsList,
    me: platform.mode === "platform" && platform.user ? platform.user.id : "",
    myName: player.name,
    room: gameServerId,
    add: chat.addDirect,
    on: playingNow
  };
  useEffect(
    () =>
      onMessage((m) => {
        const c = dmContext.current;
        if (!c.on || !c.me) {
          if (isDesktop()) hostLog("message " + m.id + ": not shown in a game (" + (c.on ? "no account" : "no game") + ")");
          return;
        }
        const mine = m.from === c.me;
        const other = mine ? m.to : m.from;
        const friend = c.friends?.friends.find((f) => f.user.userId === other);
        const room = friend?.presence?.room;
        const name = friend?.user.name ?? t("home.social.aFriend");
        c.add(directEntry(m.text, mine, c.myName, name, other, room && room.serverId !== c.room ? room.name : null, performance.now()));
        if (!mine && isDesktop()) {
          hostConsoleNote(t("social.dm.arrived", { name, text: m.text }));
          hostLog("message " + m.id + ": shown in the game");
        }
      }),
    []
  );

  // the player card's view of the same (GameMenu.tsx): MUTE goes through the chat's mute
  // (the platform when it can, else by name for this room)
  // ---- duels: a challenge from a player's card, answered over the game ----
  // the platform is asked about duels while a network game runs (a private room's too: a
  // challenge there is answered with the same panel, though none is made from one), and on the
  // home screen for a signed-in player (their presence says "menu"), where a friend's challenge
  // from the Friends panel comes up at the lower left and theirs is made
  const onMenu = friendsAccount(platform) && !finding && (real === "idle" || real === "disconnected" || real === "scene");
  const duelsLive = (real === "playing" || onMenu || !!openInvite) && privateRoomsEnabled();
  const duels = useDuels(duelsLive);
  const myUserId = platform.mode === "platform" ? platform.user?.id ?? null : null;
  // duels this page already acted on (accepted, cancelled, told): their later states are not news
  const duelsDone = useRef(new Set<string>());
  const [duelNote, setDuelNote] = useState<string | null>(null);
  const [duelBusy, setDuelBusy] = useState(false);
  const [duelMoving, setDuelMoving] = useState<string | null>(null);
  useEffect(() => {
    if (!duelNote) return;
    const timer = window.setTimeout(() => setDuelNote(null), 6000);
    return () => window.clearTimeout(timer);
  }, [duelNote]);
  useEffect(() => {
    if (real !== "playing") setDuelMoving(null);
  }, [real]);
  const incomingDuel = duelsLive ? duels.incoming.find((d) => d.state === "pending" && !duelsDone.current.has(d.code)) ?? null : null;
  // the challenges this page made from a card, with the challenged player's name as the game
  // shows it: my newest duel is one of them, not a link (an accepted link names its opener too,
  // and its creator is already in its room)
  const myChallenges = useRef(new Map<string, string>());
  // the game's own PLAYER_1 at the moment it is sent (the page's copy may not be read yet)
  useEffect(() => setDuelName(() => {
    const item = aa?.getConfig("PLAYER_1");
    return stripColors(item ? configText(item.value) : player.name);
  }), [aa, player.name]);
  // the name the room shows for me (what the other player sees), else the page's
  const myGameName = stripColors(playersNow.find((p) => isMe(p))?.name ?? player.name);
  const myChallenge = duelsLive && duels.outgoing && duels.outgoing.from.userId === myUserId && myChallenges.current.has(duels.outgoing.code) ? duels.outgoing : null;

  // into the duel's room: this game is left first (as a friend's JOIN), then the 1v1 line's
  // connecting screen names the room and the opponent
  const goToDuel = useCallback(
    (roomCode: string, opponent: string | null) => {
      setMenuOpen(false);
      setDuelMoving(opponent ?? "");
      if (aa && (real === "playing" || real === "connecting" || real === "syncing" || real === "fetching")) {
        screenWhy("home: go to a 1v1 room");
        leaving.current = true;
        aa.disconnect();
      }
      // from the home screen: what is up over it goes first (the join waits for the bare menu)
      if (!inGame) {
        if (profile) closeProfile();
        if (friendsUp) closeFriends();
        if (settingsUp) closeSettings();
        if (mode) collapse("home: go to a 1v1 room");
      }
      setPendingJoin({ duelRoom: roomCode, opponent });
    },
    [aa, real, inGame, profile, friendsUp, settingsUp, mode, closeProfile, closeFriends, closeSettings, collapse]
  );

  // a duel room's QUICK PLAY: this room is left, then Quick Play as from the home screen
  const leaveToQuickPlay = useCallback(() => {
    setMenuOpen(false);
    if (aa && (real === "playing" || real === "connecting" || real === "syncing" || real === "fetching")) {
      screenWhy("home: QUICK PLAY from a 1v1 room");
      leaving.current = true;
      aa.disconnect();
    }
    setPendingJoin({ quick: true });
  }, [aa, real]);

  // ---- match day: "Your match", for a player on a tournament roster ----
  // the events I play in, followed only while the lane's event is in check-in, about to start or
  // live (a visitor on an ordinary day asks nothing)
  const matchDayOn = toursLive && !!laneEvent && (laneEvent.state === "check_in" || laneEvent.state === "ready" || laneEvent.state === "live");
  const matchDay = useMatchDay(matchDayOn, matchDayOn ? tourSource : null, platform.mode === "platform" ? platform.user?.id ?? null : null);
  matchDayRefresh.current = matchDay.refresh;
  // the matches this page played in (this load): leaving one turns its panel to REJOIN
  const playedMatches = useRef(new Set<string>());
  const where: Where = { inGame, serverId: real === "playing" && !tourWatch ? gameServerId : null, viaMatch: real === "playing" ? tourGame : null, wasIn: (id) => playedMatches.current.has(id) };
  const matchPanel = pickPanel(matchDay.events.map((e) => panelOf(e, where)));
  // the next match in the room this game plays in (the same room's next round): the board and the panel follow it
  useEffect(() => {
    if (!tourGame || real !== "playing") return;
    for (const e of matchDay.events) {
      const next = nextMatchHere(e, tourGame, gameServerId);
      if (next) return setTourGame(next);
    }
  }, [matchDay.events, tourGame, real, gameServerId]);
  const readyK = matchPanel ? readyKey(matchPanel) : null;
  useEffect(() => {
    if (real !== "playing") return;
    for (const e of matchDay.events) for (const st of e.stages) for (const m of st.matches) if (inMatchRoom(m, where)) playedMatches.current.add(m.id);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [matchDay.events, real, gameServerId, tourGame, inGame]);
  const [matchError, setMatchError] = useState<string | null>(null);
  const [matchBusy, setMatchBusy] = useState(false);
  const [helping, setHelping] = useState(false);
  const [adding, setAdding] = useState(false); // ADD A PLAYER's sheet in the panel
  // ALERT ME: the browser's notification permission ("unsupported" where there is none; a frame may not ask)
  const [alertPerm, setAlertPerm] = useState<NotificationPermission | "unsupported">(() => (typeof Notification === "undefined" || EMBED ? "unsupported" : Notification.permission));
  const [addressCopied, setAddressCopied] = useState(0);
  useEffect(() => {
    setMatchError(null);
    setHelping(false);
  }, [matchPanel?.kind, readyK]);
  useEffect(() => setAdding(false), [matchPanel?.slug]);
  useEffect(() => {
    if (!addressCopied) return;
    const timer = window.setTimeout(() => setAddressCopied(0), 2000);
    return () => window.clearTimeout(timer);
  }, [addressCopied]);

  // into the match's room (GO TO MATCH, GO NOW, REJOIN; `other`: BACKUP ROOM or MAIN ROOM): as a
  // duel's, this game is left first, then the Quick Play line's connecting screen names the match
  const goToMatch = useCallback(
    (other: boolean) => {
      const p = matchPanel;
      if (!p || !p.match || (p.kind !== "ready" && p.kind !== "elsewhere" && p.kind !== "disconnected")) return;
      if (p.desktopOnly && !onDesktop()) return; // the desktop client only: the panel offers its download
      setMatchError(null);
      setMenuOpen(false);
      if (aa && (real === "playing" || real === "local" || real === "connecting" || real === "syncing" || real === "fetching")) {
        screenWhy("home: GO TO MATCH");
        leaving.current = true;
        if (real === "local") aa.stopLocal();
        else aa.disconnect();
      }
      if (!inGame) {
        if (profile) closeProfile();
        if (friendsUp) closeFriends();
        if (settingsUp) closeSettings();
        if (mode) collapse("home: GO TO MATCH");
      }
      setPendingJoin({ match: { slug: p.slug, matchId: p.match.id, room: other ? p.otherIs : "active", sub: matchSub(p) } });
    },
    [matchPanel, aa, real, inGame, profile, friendsUp, settingsUp, mode, closeProfile, closeFriends, closeSettings, collapse]
  );

  // the page never takes a player into their match: GO TO MATCH, GO NOW and REJOIN are presses. Also while they watch,
  // their own match too: the room their match is in counts as "not there" (where, above), so the offer shows
  // the folds of the floating panel
  const [matchFolds, setMatchFolds] = useState<Folds>(readMatchFolds);

  // over another game: the offer to go; NOT YET closes it for this match and room
  const [notYet, setNotYet] = useState<string | null>(null);
  const held = matchPanel?.kind === "elsewhere" && !!readyK && notYet === readyK;

  // a match that turns ready is said outside the tab too: the duel's chirp, the title alternating
  // MATCH READY while the tab is hidden, and a notification where the player allowed them already
  // (the page never asks). The chirp needs an audio context made on a press: any press while an
  // event is followed makes it
  const noticed = useRef(new Set<string>());
  const flashing = useRef(false);
  useEffect(() => {
    if (!readyK || matchPanel?.kind === "disconnected" || noticed.current.has(readyK)) return;
    noticed.current.add(readyK);
    arrivalChirp();
    flashTitle(t("tour.ym.titleReady"));
    flashing.current = true;
    if (document.hidden && typeof Notification !== "undefined" && Notification.permission === "granted" && matchPanel)
      try {
        new Notification(t("tour.ym.titleReady"), { body: t("tour.ym.notify", { event: matchPanel.event, team: matchPanel.opponentName }), tag: "rc-match" });
      } catch {
        /* a browser that wants a service worker for it */
      }
  }, [readyK, matchPanel]);
  useEffect(() => {
    if (readyK || !flashing.current) return;
    flashing.current = false;
    stopFlash();
  }, [readyK]);
  const following = matchDay.events.length > 0;
  useEffect(() => {
    if (!following) return;
    const prime = () => primeAlerts();
    window.addEventListener("pointerdown", prime, { capture: true, once: true });
    window.addEventListener("keydown", prime, { capture: true, once: true });
    return () => {
      window.removeEventListener("pointerdown", prime, { capture: true });
      window.removeEventListener("keydown", prime, { capture: true });
    };
  }, [following]);

  // WATCH LIVE (a live match's card, the hub's LIVE NOW, a match's page, "Your match"): this game is left, the page
  // closes, and the connecting screen names the match; the connect watches (SPECTATOR_MODE_1 for it) with no login
  const watchLive = useCallback(
    (slug: string, matchId: string, sub: string) => {
      setMenuOpen(false);
      if (aa && (real === "playing" || real === "local" || real === "connecting" || real === "syncing" || real === "fetching")) {
        screenWhy("home: WATCH LIVE");
        leaving.current = true;
        if (real === "local") aa.stopLocal();
        else aa.disconnect();
      }
      setTourLink(null);
      if (mode) collapse("home: WATCH LIVE");
      setPendingJoin({ watch: { slug, matchId, sub } });
    },
    [aa, real, mode, collapse]
  );

  // STANDINGS, WATCH THE FINAL: the event page on that stage
  const openTourView = useCallback(
    (v: TourView) => {
      if (mode === "tours") {
        toursRef.current?.show(v);
        return;
      }
      if (mode) collapse();
      setTourLink(v);
    },
    [mode, collapse]
  );

  // a match-day act refused (USE BACKUP, CALL ORGANISER, CANCEL), in plain words
  const matchErrorWords = (code: string): string => {
    if (code === "help_open") return t("tour.ym.err.helpOpen");
    if (code === "help_limit") return t("tour.ym.err.helpLimit");
    if (code === "not_in_event") return t("tour.ym.err.notInEvent");
    if (code === "not_captain") return t("tour.ym.err.notCaptain");
    if (code === "no_room") return t("tour.ym.err.noBackup");
    if (code === "closed") return t("tour.ym.err.closed");
    if (code === "help_closed") return t("tour.ym.err.helpClosed");
    if (code === "desktop_required") return t("tour.ym.err.desktopRequired");
    if (code === "not_signed_in") return t("tour.err.notSignedIn");
    if (code === "bad_text") return t("tour.ym.err.badText");
    if (code === "not_found") return t("tour.ym.err.notFound");
    if (code === "room_unavailable") return t("tour.ym.err.unavailable");
    if (code === "network") return t("tour.err.network");
    return t("tour.ym.err.failed");
  };
  // ADD A PLAYER's find (returning players): one function while the match's event stays (the find waits 300 ms
  // after the last key, and a new function would start the wait again)
  const findSlug = matchPanel?.slug ?? null;
  const findPlayer = useCallback((q: string, signal: AbortSignal) => tourSource.searchPlayers(q, findSlug, signal), [tourSource, findSlug]);
  const matchProps = (home: boolean) => {
    const p = matchPanel;
    if (!p) return null;
    const slug = p.slug;
    const matchId = p.match?.id ?? null;
    const stageOf = (kind: "round_robin" | "bracket") => matchDay.events.find((e) => e.slug === slug)?.stages.find((st) => st.kind === kind)?.id ?? "overview";
    const act = async (run: () => Promise<unknown>) => {
      setMatchBusy(true);
      setMatchError(null);
      try {
        await run();
        matchDay.refresh();
      } catch (e) {
        setMatchError(matchErrorWords(tourErrorOf(e)));
      } finally {
        setMatchBusy(false);
      }
    };
    return {
      panel: p,
      home,
      busy: matchBusy,
      error: matchError,
      desktop: onDesktop(),
      copied: !!addressCopied,
      helping,
      onGo: goToMatch,
      // WATCH beside GO TO MATCH, for the roster too (a player who sits out, a captain who looks in)
      onWatch:
        p.match && watchable(p.match) && platform.mode === "platform"
          ? () => watchLive(slug, p.match!.id, t("tour.watch.sub", { event: p.event, a: p.match!.a?.name ?? "?", b: p.match!.b?.name ?? "?" }))
          : undefined,
      onNotYet: () => setNotYet(readyK),
      onCall: () => setHelping(true),
      adding,
      onAdd: p.canAddPlayers ? () => setAdding(true) : undefined,
      onFindPlayer: findPlayer,
      onCloseAdd: () => setAdding(false),
      onAddPlayer: async (input: PlayerInput) => {
        if (!p.teamId) return { error: "not_captain" };
        try {
          const r = await tourSource.addPlayer(slug, p.teamId, input);
          matchDay.refresh();
          return r;
        } catch (e) {
          return { error: tourErrorOf(e) };
        }
      },
      onCloseHelp: () => setHelping(false),
      onSendHelp: async (text: string, about: boolean) => {
        try {
          await tourSource.help(slug, about ? matchId : null, text);
          setHelping(false);
          matchDay.refresh();
          return null;
        } catch (e) {
          return matchErrorWords(tourErrorOf(e));
        }
      },
      onCancelHelp: () => void act(() => (p.helpId ? tourSource.cancelHelp(slug, p.helpId) : Promise.resolve())),
      onVote: (on: boolean) => void act(() => (matchId ? tourSource.useBackup(slug, matchId, on) : Promise.resolve())),
      onCopy: () => {
        const r = p.kind === "ready" || p.kind === "elsewhere" || p.kind === "disconnected" ? p.active : null;
        if (r?.address) void copyText("connect " + r.address).then((ok) => ok && setAddressCopied(Date.now()));
      },
      alert: alertPerm === "default" ? ("ask" as const) : alertPerm === "granted" ? ("on" as const) : null,
      onAlert: () => {
        if (typeof Notification === "undefined") return;
        void Notification.requestPermission().then((r) => setAlertPerm(r), () => setAlertPerm(Notification.permission));
      },
      onStandings: () => openTourView({ kind: "event", slug, tab: stageOf("round_robin") }),
      onWatchFinal: () => openTourView({ kind: "event", slug, tab: stageOf("bracket") })
    };
  };
  // over a game only what asks for an answer now: the offer to go (not after NOT YET)
  const matchInGame = !!matchPanel && matchPanel.kind === "elsewhere" && !held && inGame;
  // on the home screen and over the pages (not the connecting screen: it names the match itself)
  const matchHomeProps = !loading && !inGame && matchPanel && matchPanel.kind !== "elsewhere" ? matchProps(true) : null;
  // on the Tournaments page it stands in the page's flow (Stage: tourTop); over the other pages it floats
  const matchInTours = !!matchHomeProps && stageOpen && mode === "tours";
  const matchOverStage = !!matchHomeProps && stageOpen && !!mode && mode !== "tours" && !isQuick(mode) && mode !== "custom" && mode !== "local";
  const matchAtHome = !!matchHomeProps && (!stageOpen || matchOverStage || matchInTours);
  // floating, it folds to a chip; the folds are kept per match and state for the tab's session
  const matchFolded = isFolded(matchFolds, matchPanel);
  const foldMatch = useCallback(
    (on: boolean) => {
      if (!matchPanel) return;
      setMatchFolds((was) => {
        const next = fold(was, matchPanel, on);
        saveMatchFolds(next);
        return next;
      });
    },
    [matchPanel]
  );
  // the match ready (or left) takes the screen (MatchReady) until NOT NOW or Esc folds it to the chip;
  // on the Tournaments page it stays in the page's flow
  const matchTake = !!matchHomeProps && matchAtHome && !matchFolded && !matchInTours && (matchHomeProps.panel.kind === "ready" || matchHomeProps.panel.kind === "disconnected");
  const floatingMatch = (props: NonNullable<typeof matchHomeProps>) =>
    matchTake ? null : matchFolded ? (
      <YourMatchChip panel={props.panel} home busy={props.busy} onUnfold={() => foldMatch(false)} onGo={() => props.onGo(false)} />
    ) : (
      <YourMatch {...props} onFold={() => foldMatch(true)} />
    );

  // the organiser's announcement: a follower's notice on the home screen and over
  // the pages (not the Tournaments page, whose band has it; never over a game or the connecting
  // screen), once per announcement: CLOSE keeps its time per event (rc.announceSeen)
  const [announceSeen, setAnnounceSeen] = useState<Dismissed>(readDismissed);
  const notice = noticeOf(matchDay.events, announceSeen);
  const noticeOverStage = !!notice && stageOpen && !!mode && mode !== "tours" && !isQuick(mode) && mode !== "custom" && mode !== "local";
  const noticeUp = !!notice && !loading && !inGame && !profile && !settingsUp && !friendsUp && (!stageOpen || noticeOverStage);
  const closeNotice = useCallback(() => {
    if (!notice) return;
    setAnnounceSeen((was) => {
      const next = dismiss(was, notice.slug, notice.announcement.at);
      saveDismissed(next);
      return next;
    });
  }, [notice]);
  const noticeEl = notice && noticeUp ? <AnnounceNotice n={notice} home onClose={closeNotice} onOpen={() => openTourView({ kind: "event", slug: notice.slug, tab: "overview" })} /> : null;
  // while the notice says it, the panel above it does not say it again (CLOSE gives the panel its line)
  const quietLine = (props: NonNullable<typeof matchHomeProps>) =>
    noticeEl && notice && props.panel.slug === notice.slug ? { ...props, panel: { ...props.panel, announcement: null } } : props;

  // the home screen's score bar: while the lane's event is live, its featured
  // match (the final while it is on, else a live match), from the event's public stream, or match
  // day's copy of it. Only the platform's stream: the bar never opens a game connection
  const homeBarSlug = laneEvent?.state === "live" && !loading && !inGame && !mode && !stageOpen ? laneEvent.slug : null;
  const homeBarDay = homeBarSlug ? matchDay.events.find((e) => e.slug === homeBarSlug) : undefined;
  const homeBarWatched = useTourEvent(homeBarSlug && !homeBarDay ? homeBarSlug : null, homeBarSlug && !homeBarDay ? tourSource : null);
  const homeBarEvent = homeBarSlug ? homeBarDay ?? homeBarWatched : null;
  const homeFeatured = homeBarEvent ? featuredMatch(homeBarEvent, matchPanel?.slug === homeBarEvent.slug ? matchPanel.match?.id : null) : null;

  // the winners message: for 72 hours after an event's final, once per visitor,
  // in the "Your match" corner on the home screen; it gives way to "Your match" and to a duel
  // (homeCorner), and waits while a sheet or the cookie banner is up
  const winnersState = useWinners(tourList, toursLive ? tourSource : null);

  // my challenge answered: accepted, both go; declined or unanswered, a line says so
  useEffect(() => {
    const d = myChallenge;
    if (!d || d.state === "pending" || duelsDone.current.has(d.code)) return;
    duelsDone.current.add(d.code);
    const name = myChallenges.current.get(d.code) ?? d.to?.name ?? "";
    if (d.state === "accepted" && d.room) goToDuel(d.room.code, name);
    else if (d.state === "declined") setDuelNote(t("game.duel.declined", { name }));
    else if (d.state === "expired") setDuelNote(t("game.duel.expired", { name }));
  }, [myChallenge, goToDuel]);

  // my challenge still waiting when this page stops watching (Quick Play from the menu, a game
  // left): withdrawn, so it neither hangs on the other side until it lapses nor counts as unanswered
  // (declared before the ref's update below: it reads the last pending one)
  const pendingMine = useRef<string | null>(null);
  useEffect(() => {
    const code = pendingMine.current;
    if (duelsLive || !code || platform.mode !== "platform") return;
    pendingMine.current = null;
    duelsDone.current.add(code);
    void cancelDuel(platform.apiUrl, code).catch(() => {});
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [duelsLive]);
  useEffect(() => {
    pendingMine.current = myChallenge && myChallenge.state === "pending" && !duelsDone.current.has(myChallenge.code) ? myChallenge.code : null;
  }, [myChallenge]);

  // ---- my invite link left open while I play: someone opens it, I say GO or NOT NOW ----
  const inviteDuel = openInvite && duels.outgoing && duels.outgoing.code === openInvite.code ? duels.outgoing : null;
  // the arrivals already answered here (their arrivedAt): NOT NOW, GO, or announced as ended
  const arrivalsDone = useRef(new Set<number>());
  const arrival = inviteDuel && inviteDuel.state === "arrived" && !arrivalsDone.current.has(inviteDuel.arrivedAt ?? 0) ? inviteDuel : null;
  // announced once per arrival: the chirp, and the title while the tab is in the background
  const announced = useRef(0);
  useEffect(() => {
    if (!arrival) return;
    const at = arrival.arrivedAt ?? 0;
    if (announced.current === at) return;
    announced.current = at;
    alertArrival();
  }, [arrival]);
  // an arrival over without my answer (they backed out, or a minute passed), the link over, or another one made
  const lastArrival = useRef<{ at: number; name: string } | null>(null);
  useEffect(() => {
    if (!openInvite) return;
    if (arrival) {
      lastArrival.current = { at: arrival.arrivedAt ?? 0, name: arrival.to?.name ?? "" };
      return;
    }
    stopFlash();
    const was = lastArrival.current;
    if (was && inviteDuel?.state === "pending" && !arrivalsDone.current.has(was.at)) {
      arrivalsDone.current.add(was.at);
      lastArrival.current = null;
      if (inviteDuel.arrivalEnd === "left") setDuelNote(t("game.duel.opponentLeft", { name: was.name }));
      else if (inviteDuel.arrivalEnd === "no_answer") setDuelNote(t("game.duel.arrivalLapsed", { name: was.name }));
    }
    const other = duels.outgoing && duels.outgoing.code !== openInvite.code;
    if (other || (inviteDuel && (inviteDuel.state === "expired" || inviteDuel.state === "cancelled" || inviteDuel.state === "declined"))) {
      if (inviteDuel?.state === "expired") setDuelNote(t("game.duel.inviteExpired"));
      setOpenInvite(null);
    }
    // its time is up with no word from the platform (the page asleep, the network gone)
    if (!inviteDuel && Date.now() > openInvite.until + 5000) setOpenInvite(null);
  }, [openInvite, arrival, inviteDuel, duels.outgoing]);
  useEffect(() => {
    if (!inviteCopied) return;
    const timer = window.setTimeout(() => setInviteCopied(0), 2000);
    return () => window.clearTimeout(timer);
  }, [inviteCopied]);

  const goArrival = useCallback(async () => {
    const d = arrival;
    if (!d || duelBusy || platform.mode !== "platform") return;
    const name = d.to?.name ?? "";
    setDuelBusy(true);
    try {
      const view = await goDuel(platform.apiUrl, d.code);
      if (!view.room) throw new Error("no room");
      arrivalsDone.current.add(d.arrivedAt ?? 0);
      duelsDone.current.add(d.code);
      stopFlash();
      setOpenInvite(null);
      goToDuel(view.room.code, name);
    } catch (e) {
      if (e instanceof PlatformError && e.code === "opponent_left") {
        arrivalsDone.current.add(d.arrivedAt ?? 0);
        setDuelNote(t("game.duel.opponentLeft", { name }));
      } else setDuelNote(duelFailText(e));
      nudgeDuels();
    } finally {
      setDuelBusy(false);
    }
  }, [arrival, duelBusy, platform, goToDuel]);

  const notNowArrival = useCallback(() => {
    const d = arrival;
    if (!d || platform.mode !== "platform") return;
    arrivalsDone.current.add(d.arrivedAt ?? 0);
    lastArrival.current = null;
    stopFlash();
    setDuelNote(t("game.duel.toldNotNow", { name: d.to?.name ?? "" }));
    nudgeDuels();
    void laterDuel(platform.apiUrl, d.code).catch(() => {});
  }, [arrival, platform]);

  const copyInvite = useCallback(() => {
    if (!openInvite) return;
    void copyText(openInvite.link).then((ok) => ok && setInviteCopied(Date.now()));
  }, [openInvite]);

  const cancelInvite = useCallback(() => {
    if (!openInvite || platform.mode !== "platform") return;
    const code = openInvite.code;
    duelsDone.current.add(code);
    setOpenInvite(null);
    stopFlash();
    nudgeDuels();
    void cancelDuel(platform.apiUrl, code).catch(() => {});
  }, [openInvite, platform]);

  // a challenge to me withdrawn or timed out while its panel was up: said once
  const shownIncoming = useRef<{ code: string; name: string } | null>(null);
  useEffect(() => {
    const was = shownIncoming.current;
    shownIncoming.current = incomingDuel ? { code: incomingDuel.code, name: incomingDuel.from.name } : null;
    if (was && !incomingDuel && !duelsDone.current.has(was.code)) {
      duelsDone.current.add(was.code);
      setDuelNote(was.name ? t("game.duel.endedFrom", { name: was.name }) : t("game.duel.ended"));
    }
  }, [incomingDuel]);

  const acceptIncoming = useCallback(async () => {
    const d = incomingDuel;
    if (!d || duelBusy || platform.mode !== "platform") return;
    setDuelBusy(true);
    try {
      const answer = await acceptDuel(platform.apiUrl, d.code, await regionLatencies(1500), myGameName);
      duelsDone.current.add(d.code);
      // a challenge's accept always claims its room (only a link's opener arrives without one)
      if (!answer.room) throw new Error("no room");
      goToDuel(answer.room.code, d.from.name);
    } catch (e) {
      setDuelNote(duelFailText(e));
    } finally {
      setDuelBusy(false);
    }
  }, [incomingDuel, duelBusy, platform, goToDuel, myGameName]);

  const declineIncoming = useCallback(() => {
    const d = incomingDuel;
    if (!d || platform.mode !== "platform") return;
    duelsDone.current.add(d.code);
    nudgeDuels();
    void declineDuel(platform.apiUrl, d.code).catch(() => {});
  }, [incomingDuel, platform]);

  const cancelChallenge = useCallback(async (): Promise<string> => {
    const d = myChallenge;
    if (!d || platform.mode !== "platform") return "";
    duelsDone.current.add(d.code);
    try {
      await cancelDuel(platform.apiUrl, d.code);
    } catch {
      /* it ended anyway */
    }
    nudgeDuels();
    return t("game.duel.withdrawn", { name: myChallenges.current.get(d.code) ?? d.to?.name ?? "" });
  }, [myChallenge, platform]);

  // my say over challenges (the switch, who I blocked), read once the menu is up in a game
  const duelSettings = useDuelSettings(duelsLive && menuOpen);

  // the Esc menu's two quiet acts under a challenge: no more from them, or from anyone (this one
  // declined either way, by the platform)
  const blockIncoming = useCallback(async (): Promise<string> => {
    const d = incomingDuel;
    if (!d) return "";
    duelsDone.current.add(d.code);
    try {
      await blockChallenges(d.from.userId, d.from.name);
      return t("game.duel.blocked", { name: d.from.name });
    } catch {
      return t("game.duel.failedSetting");
    }
  }, [incomingDuel]);

  const challengesOff = useCallback(async (): Promise<string> => {
    const d = incomingDuel;
    if (d) duelsDone.current.add(d.code);
    try {
      await setChallenges(false);
      return t("game.duel.off");
    } catch {
      return t("game.duel.failedSetting");
    }
  }, [incomingDuel]);

  // the card's CHALLENGE TO 1V1: another browser player the room verified, from an official room
  // (not a private one: that is a duel already); BLOCK CHALLENGES beside it
  const cardDuel = useMemo<CardSocial["duel"]>(() => {
    if (!duelsLive || privateCode || !socialRoom || platform.mode !== "platform") return null;
    const apiUrl = platform.apiUrl;
    const server = socialRoom;
    return {
      can: (p) => roomPlayers.byNetId.get(p.id)?.browser === true,
      sent: (p) => {
        const known = roomPlayers.byNetId.get(p.id);
        return !!known && !!myChallenge && myChallenge.state === "pending" && myChallenge.to?.userId === known.user.userId;
      },
      onChallenge: async (p) => {
        try {
          const made = await createDuel(apiUrl, await regionLatencies(1500), { serverId: server, netId: p.id }, myGameName);
          myChallenges.current.set(made.code, stripColors(p.name));
          nudgeDuels();
          return t("game.duel.sent", { name: p.name });
        } catch (e) {
          return duelFailText(e);
        }
      },
      onCancel: cancelChallenge,
      blocked: (p) => {
        const known = roomPlayers.byNetId.get(p.id);
        return !!known && challengesBlocked(duelSettings, known.user.userId);
      },
      onBlock: async (p, on) => {
        const known = roomPlayers.byNetId.get(p.id);
        if (!known) return t("game.duel.failedSetting");
        try {
          if (on) await blockChallenges(known.user.userId, stripColors(p.name));
          else await unblockChallenges(known.user.userId);
          return t(on ? "game.duel.blocked" : "game.duel.unblocked", { name: stripColors(p.name) });
        } catch {
          return t("game.duel.failedSetting");
        }
      }
    };
  }, [duelsLive, privateCode, socialRoom, platform, roomPlayers.byNetId, myChallenge, cancelChallenge, myGameName, duelSettings]);

  // the Friends card's CHALLENGE TO 1V1 (Friends.tsx): a friend whose page hears it now (their
  // presence's challengeable), no room shared; the answer comes as for a card's
  const friendDuel = useMemo<FriendDuel | null>(() => {
    if (!duelsLive || !onMenu || platform.mode !== "platform") return null;
    const apiUrl = platform.apiUrl;
    return {
      can: (f) => !!f.presence?.challengeable,
      sent: (f) => !!myChallenge && myChallenge.state === "pending" && myChallenge.to?.userId === f.user.userId,
      onChallenge: async (f) => {
        try {
          const made = await createDuel(apiUrl, await regionLatencies(1500), { friendId: f.user.userId }, myGameName);
          myChallenges.current.set(made.code, f.user.name);
          nudgeDuels();
          return t("game.duel.sent", { name: f.user.name });
        } catch (e) {
          return duelFailText(e);
        }
      },
      onCancel: cancelChallenge
    };
  }, [duelsLive, onMenu, platform, myChallenge, myGameName, cancelChallenge]);

  // the challenger's swatch: their cycle in this room, by the name the game shows (none when
  // the room does not list them)
  const challenger = incomingDuel ? playersNow.find((p) => !p.local && !p.bot && stripColors(p.name).trim() === incomingDuel.from.name.trim()) : undefined;
  const realDuelLine: DuelLine | null = duelMoving !== null
    ? { kind: "moving", opponent: duelMoving }
    : incomingDuel
      ? { kind: "incoming", duel: incomingDuel, busy: duelBusy, color: challenger ? swatch(challenger) : undefined }
      : arrival
        ? { kind: "arrived", duel: arrival, name: arrival.to?.name ?? "", busy: duelBusy }
        : myChallenge && myChallenge.state === "pending" && !duelsDone.current.has(myChallenge.code)
          ? { kind: "waiting", duel: myChallenge, name: myChallenges.current.get(myChallenge.code) ?? myChallenge.to?.name ?? "" }
          : duelNote
            ? { kind: "note", text: duelNote }
            : openInvite
              ? { kind: "invite", until: openInvite.until, copied: !!inviteCopied }
              : null;
  const duelLine = realDuelLine;
  // the home screen's panel (no game holds the keys: its acts are in the Tab order)
  const homeDuel =
    !loading && !inGame && duelLine ? (
      <DuelPanel
        home
        line={duelLine}
        onAccept={() => (duelLine.kind === "arrived" ? void goArrival() : void acceptIncoming())}
        onDecline={() => (duelLine.kind === "arrived" ? notNowArrival() : declineIncoming())}
        onCancel={() => (duelLine.kind === "invite" ? cancelInvite() : void cancelChallenge())}
        onCopy={() => copyInvite()}
      />
    ) : null;
  // the connecting screen covers the home screen until the room starts a round (a Quick Play into a
  // round already running waits for its end): an arrival, a challenge or my open invite stands over
  // it at the same corner (on the way to the duel itself the screen says it already)
  const duelOverStage = !!homeDuel && stageOpen && (isQuick(mode) || mode === "custom") && duelLine?.kind !== "moving";
  // the winners message's turn in the corner: the bare home screen, nothing more urgent in it
  const winnersFree = !loading && !inGame && !mode && !stageOpen && !profile && !settingsUp && !friendsUp && !newsUp && !cookieBanner;
  const homeWinners = winnersState.winners && homeCorner(!!matchHomeProps, !!homeDuel, winnersFree) === "winners" ? winnersState.winners : null;
  const markWinnersSeen = winnersState.seen;
  useEffect(() => {
    if (homeWinners) markWinnersSeen();
  }, [homeWinners, markWinnersSeen]);
  const menuDuel = incomingDuel
    ? {
        from: incomingDuel.from.name,
        color: challenger ? swatch(challenger) : undefined,
        until: msOf(incomingDuel.expiresAt),
        busy: duelBusy,
        onAccept: () => void acceptIncoming(),
        onDecline: declineIncoming,
        onBlock: blockIncoming,
        onOff: challengesOff
      }
    : arrival
      ? {
          kind: "arrived" as const,
          from: arrival.to?.name ?? "",
          until: msOf(arrival.arrivedAt ?? arrival.createdAt) + DUEL_ARRIVE_MS,
          busy: duelBusy,
          onAccept: () => {
            setMenuOpen(false);
            void goArrival();
          },
          onDecline: notNowArrival,
          onBlock: async () => "",
          onOff: async () => ""
        }
      : null;

  const cardSocial = useMemo<CardSocial>(
    () => ({
      friends: friendsLive && (!!socialRoom || !!loginRoom),
      who: (id) => roomPlayers.byNetId.get(id),
      reach: friendReach,
      muted: (p) => {
        const known = roomPlayers.byNetId.get(p.id);
        return (!!known && mutedUsers.has(known.user.userId)) || chat.mutes.has(p.name.trim().toLowerCase());
      },
      onFriend: (p) => askFor(p.name, p),
      onMute: (p, on) => chat.mute(p, on),
      duel: cardDuel
    }),
    [friendsLive, socialRoom, loginRoom, roomPlayers.byNetId, friendReach, mutedUsers, askFor, chat.mutes, chat.mute, cardDuel]
  );

  // the overlay takes the game console's place: the game's own scrolling lines (TEXT_OUT)
  // are off while a game runs and back to what they were after it (the scene keeps them
  // off itself; client.html, which shares the settings, shows them)
  // the compact view (the embed, a phone, a small window: compact.ts): the chat at rest says
  // less, and the game's HUD keeps the speed, rubber and brake meters, larger and spread out
  const compact = useCompact();
  // the page's own meters (the rail and the danger edge) where the client can tell it its cycle's
  // (the HUD style MODERN, settings/hudStyle.ts: on every device; CLASSIC keeps the game's HUD)
  const hudStyle = useHudStyle();
  const pageMeters = hudStyle === "modern" && pageMetersAvailable(aa);
  // a touch device's own controls (TouchControls): the turns and the menu, with a client that turns
  const touch = touchPrimary() && !!aa && typeof aa.turn === "function";
  // the touch buttons' layout (Settings, CONTROLS), always the one chosen: a client without
  // aa.brake shows its brake key dimmed (TouchControls) rather than another layout
  const touchLayout = useTouchLayout();
  const touchKeys = touch && rowLayout(touchLayout);
  useEffect(() => {
    document.body.classList.toggle("is-touch-keys", touchKeys);
  }, [touchKeys]);
  // the rail's brake bar only where there is a brake to press: a touch layout without a brake key,
  // or Discord on a phone (whatever its pointer says), shows the speed alone
  const hudBrakes = touchKeys || !(touchPrimary() || DISCORD_PLATFORM === "mobile");
  // the game feed (GameFeed.tsx): the room's events at the top right, apart from the chat, with the
  // page's HUD (MODERN) in a game; not in the embed's small frame, where they stay in the chat
  // turned off (Settings > HUD, kill feed), the events are in the chat too
  // CLASSIC has it too while turned on (off by default): over the game's own HUD in the browser
  const feedOn = useKillFeed();
  const classicFeedOn = useClassicKillFeed();
  const gameFeed = playingNow && !EMBED && (pageMeters ? feedOn : hudStyle === "classic" && classicFeedOn && !isDesktop());
  // the feed the desktop client draws (INTERFACE_HUD 2, or 0 with CLASSIC's switch on) shows the events too
  const feedUp = gameFeed || (playingNow && gameDrawsFeed(aa, feedOn, classicFeedOn));
  // a sheet over the game (Settings, Friends): the HUD, the touch buttons and the resting chat
  // lines step aside, so nothing of the game is drawn over the sheet (the menu cell on its X)
  const sheetUp = settingsUp || friendsUp;

  // the tournament scoreboard: in the match this page joined through GO TO MATCH (the event is one
  // match day follows), or the match a spectator watches (tourWatch: WATCH LIVE's connect sets it).
  // Its event, when match day does not follow it, from the event's own stream
  const boardWant: { slug: string | null; matchId: string; view: BoardView } | null =
    tourWatch && real === "playing"
      ? { ...tourWatch, view: "spectator" }
      : tourGame && real === "playing"
        ? { slug: null, matchId: tourGame, view: "player" }
        : null;
  // the room's ready check: read from its lines while this page plays in a tournament
  // match's room; READY (or R) sends /ready
  const [readyLive, setReadyLive] = useState<ReadyState>(READY_OFF);
  const tourRoom = inGame && real === "playing" && !!tourGame;
  const myNameRef = useRef(myGameName);
  myNameRef.current = myGameName;
  useEffect(() => {
    setReadyLive(READY_OFF);
    if (!tourRoom || !aa) return;
    return aa.on("console", (e: AaConsoleEvent) => setReadyLive((s) => readyStep(s, e.text, myNameRef.current)));
  }, [tourRoom, aa]);
  const readyState = tourRoom && !matchOver(matchDay.events, tourGame) ? readyLive : READY_OFF;
  const readyUp = inGame && readyState.phase !== "off" && !menuOpen && !profile && !authUp;
  const pressReady = useCallback(() => {
    if (aa?.chat("/ready")) setReadyLive(readyPressed);
  }, [aa]);
  const boardDayEvent = boardWant ? matchDay.events.find((e) => e.stages.some((st) => st.matches.some((m) => m.id === boardWant.matchId))) : undefined;
  const boardWatched = useTourEvent(boardWant && !boardDayEvent ? boardWant.slug : null, boardWant && !boardDayEvent ? tourSource : null);
  const boardEvent = boardDayEvent ?? boardWatched;
  const boardPlayers = playersNow;
  const tourModel = useMemo(
    () => (boardWant && boardEvent ? tourBoard(boardEvent, boardWant.matchId, boardPlayers, boardWant.view, boardEvent.me?.teamId ?? null) : null),
    [boardWant?.matchId, boardWant?.view, boardEvent, boardPlayers]
  );

  // the scoreboard: the game's SCORE key shows and hides it (the `scores` event), each
  // show on MATCH; with the platform's leaderboards, TODAY, THIS WEEK and ALL TIME after it
  const boardsLive = leaderboardsOn(platform);
  const [scoreTab, setScoreTab] = useState<ScoreTab>("match");
  const [scoreBoard, setScoreBoard] = useState<string | null>(null);
  const scoresUp = inGame && scores.shown && !menuOpen && !profile && !authUp && !sheetUp;
  useEffect(() => {
    if (scores.shown) setScoreTab("match");
  }, [scores.n, scores.shown]);

  const leaderboardList = useBoardList(boardsLive && inGame);
  const scoreBoards = boardsLive && platform.mode === "platform" && !!platform.user ? leaderboardList : [];
  // the room's board: what Quick Play said, else the room's match; the window, the death
  // note and the match summary read it, and the Leaderboards page opens on the last one (or the
  // last one chosen there), kept over reloads
  const roomBoard = useRoomBoard(roomServerId, saidBoard && saidBoard.serverId === roomServerId ? saidBoard.board : undefined);
  const [lastBoard, setLastBoard] = useState<string | null>(readLastBoard);
  const keepBoard = useCallback((board: string) => {
    setLastBoard(board);
    saveLastBoard(board);
  }, []);
  useEffect(() => {
    if (roomBoard) keepBoard(roomBoard);
  }, [roomBoard, keepBoard]);
  // a new room opens the window on its own board
  useEffect(() => setScoreBoard(null), [roomServerId]);
  const [sortOf, chooseSort] = useBoardSorts(leaderboardList);
  const scoreBoardId = scoreBoard ?? (roomBoard && scoreBoards.some((b) => b.id === roomBoard) ? roomBoard : scoreBoards[0]?.id ?? null);
  const scoreSort = sortOf(scoreBoardId);
  // what the death note and the match summary read: the room's board in its own default sort
  const placesBoard = roomBoard && leaderboardList.some((b) => b.id === roomBoard) ? roomBoard : undefined;
  const placesSort = placesBoard ? boardSorts(leaderboardList.find((b) => b.id === placesBoard))[0] : undefined;
  const tally = useMatchTally(roomServerId, scoresUp && scoreTab === "match");
  // the teams while MATCH shows, read each second: each team's head and names take the team's own colour
  const [scoreTeams, setScoreTeams] = useState<AaTeam[]>([]);
  const scoreTeamsWanted = scoresUp && scoreTab === "match";
  useEffect(() => {
    if (!scoreTeamsWanted || !aa?.getTeams) return;
    const read = () => setScoreTeams(aa.getTeams?.() ?? []);
    read();
    const again = window.setInterval(read, 1000);
    return () => window.clearInterval(again);
  }, [scoreTeamsWanted, aa]);
  // the places the first death note compares with: read when an official game starts
  useLeaderboardBaseline(boardsLive && real === "playing" && !!roomServerId, placesBoard, placesSort);
  // Shift with the SCORE key: the next tab (scoreKeys.ts keeps that press from the game); on the
  // tournament board, which has no tabs, it does nothing
  const tourBoardUp = !!tourModel;
  useEffect(() => {
    if (!scoresUp || (!scoreBoards.length && !tourBoardUp)) return onScoreKey(null);
    onScoreKey((e) => {
      if (!e.shiftKey || e.ctrlKey || e.altKey || e.metaKey || !boundKey("SCORE", e.code, ["Tab"])) return false;
      if (!e.repeat && !tourBoardUp) setScoreTab((tab) => SCORE_TABS[(SCORE_TABS.indexOf(tab) + 1) % SCORE_TABS.length]);
      return true;
    });
    return () => onScoreKey(null);
  }, [scoresUp, scoreBoards.length, tourBoardUp, aa]);
  // the SCORE key's name, for the window's SHIFT TAB NEXT
  const scoreKeyLabel = useMemo(() => {
    try {
      return aa?.getBindings().find((b) => b.action === "SCORE" && b.code)?.keyName ?? null;
    } catch {
      return null;
    }
  }, [aa, scoresUp]);
  useEffect(() => {
    document.body.classList.toggle("is-sheet-up", sheetUp);
  }, [sheetUp]);
  useGameHud(aa, playingNow, compact, hudStyle, pageMetersAvailable(aa), touch);
  // iPhone Safari: a game starting tries the scroll that folds the browser's bars away (fullscreen.ts)
  useEffect(() => {
    if (playingNow) nudgeScroll();
  }, [playingNow]);

  // the desktop client's classic chat: the page's overlay steps aside (but for a line the game handed over)
  useEffect(() => {
    document.body.classList.toggle("is-classic-chat", !partIsPage(aa, "chat") && !handoverLine);
  });

  useEffect(() => {
    // the desktop client draws or hides its own lines by INTERFACE_CHAT (src/tron/gBrowserDesktop.cpp)
    if (!aa || !playingNow || isDesktop()) return;
    const before = aa.getConfig("TEXT_OUT")?.value ?? "1";
    aa.setConfig("TEXT_OUT", "0");
    return () => {
      aa.setConfig("TEXT_OUT", before);
    };
  }, [aa, playingNow]);

  // the line closed: the keys go back to the game, or over the home screen the focus to where
  // it was (unless a click put it somewhere already). Chatting is the effect below
  const onChatOpen = useCallback(
    (open: boolean, view: PanelView) => {
      const was = chatOpenRef.current;
      chatOpenRef.current = open;
      setChatOpen(open);
      if (!open) setHandoverLine(false);
      setChatSeen(lastChatId.current());
      setChatView(view);
      if (open || !was) return;
      if (document.body.classList.contains("is-game")) {
        if (!document.body.classList.contains("is-menu-game")) canvas?.focus({ preventScroll: true });
        return;
      }
      const back = consoleReturn.current;
      consoleReturn.current = null;
      window.setTimeout(() => {
        const at = document.activeElement;
        if (at && at !== document.body) return;
        if (back && back.isConnected) back.focus({ preventScroll: true });
        else (stripRef.current?.children[focused] as HTMLElement | undefined)?.focus({ preventScroll: true });
      }, 0);
    },
    [aa, canvas, focused]
  );

  useEffect(() => {
    if (!conductLine) return;
    const t = window.setTimeout(() => setConductLine(false), 10000);
    return () => window.clearTimeout(t);
  }, [conductLine]);

  useEffect(() => {
    if (!inGame) {
      setConductLine(false);
      setKeysLine(null);
    }
  }, [inGame]);

  useEffect(() => {
    if (!keysLine) return;
    const t = window.setTimeout(() => setKeysLine(null), KEYS_LINE_MS);
    return () => window.clearTimeout(t);
  }, [keysLine]);

  // a match watched: the game stays a spectator's (the TOGGLE_SPECTATOR key would ask the room for a team); through a
  // relay, its delay is said for a few seconds
  const [delayLine, setDelayLine] = useState(false);
  const watchingNow = !!tourWatch && real === "playing";
  useEffect(() => {
    if (watchingNow && meNow && !meNow.spectating) aa?.setSpectating?.(true);
  }, [aa, watchingNow, meNow]);
  useEffect(() => {
    if (!watchingNow || !gameShown) return setDelayLine(false);
    watchShownAt.current = performance.now();
    if (!roomFromRef.current?.entry.tourWatch?.relay) return;
    setDelayLine(true);
    const t = window.setTimeout(() => setDelayLine(false), 10000);
    return () => window.clearTimeout(t);
  }, [watchingNow, gameShown]);

  // the failed join's notice: RELOAD when the site has a newer build of the page than this tab; gone with the next join
  const joinFailed = !!joinFail;
  useEffect(() => {
    if (!joinFailed) return;
    let live = true;
    void newerBuild().then((newer) => {
      if (live && newer) setJoinFail((f) => (f ? { ...f, newer: true } : f));
    });
    return () => {
      live = false;
    };
  }, [joinFailed]);
  useEffect(() => {
    if (real === "connecting" || real === "playing" || real === "local") setJoinFail(null);
  }, [real]);

  // how many play now, for the Quick Play line: asked while the queue is on screen, every
  // 30 s (the platform caches it 15 s); null in community mode or below its minShown
  useEffect(() => {
    if (platform.mode !== "platform" || inGame) return;
    let gone = false;
    const ask = () =>
      void livePlayers().then((n) => {
        if (gone || !n) return;
        // an older platform counts everyone as Quick Play's; a newer one each mode apart: Quick Play is
        // everyone outside the fortress rooms (its test room's players are Quick Play's too)
        setLive(n.modes ? { quick: n.players === null ? null : Math.max(0, n.players - (n.modes["qp-fort"] ?? 0)), fort: n.modes["qp-fort"] ?? null } : { quick: n.players });
        fortressLine(!!n.modes && "qp-fort" in n.modes);
      });
    ask();
    const t = window.setInterval(ask, 30000);
    return () => {
      gone = true;
      window.clearInterval(t);
    };
  }, [platform.mode, inGame, fortressLine]);

  // the stage keeps rendering its body while it shrinks back into the tile (380 ms)
  useEffect(() => {
    if (mode) {
      setShown(mode);
      return;
    }
    const t = window.setTimeout(() => setShown(null), 380);
    return () => window.clearTimeout(t);
  }, [mode]);

  // a friend's room to join, once the home screen is back and nothing else is up (taken when
  // the timer fires: clearing it here would re-run this effect, whose cleanup ends the timer)
  useEffect(() => {
    if (!pendingJoin || mode || inGame || profile || friendsUp || loading || !canScene(real)) return;
    const target = pendingJoin;
    const t = window.setTimeout(() => {
      setPendingJoin(null);
      if ("quick" in target) select("quick");
      else select("duelRoom" in target ? "custom" : "quick", target);
    }, 80);
    return () => window.clearTimeout(t);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [pendingJoin, mode, inGame, profile, friendsUp, loading, real]);

  // presence: what this page is doing, for its friends' lists, when it changes
  // and every minute while the tab is visible; nothing while it plays in an official room (the
  // room's roster says that), for a guest, or without the platform's friends
  const pageState: PageState | null = !friendsAccount(platform)
    ? null
    : real === "local"
      ? "local"
      : real === "playing"
        ? roomServerId
          ? null
          : tourWatch
            ? "menu"
            : "community"
        : finding || real === "connecting" || real === "syncing" || real === "fetching"
          ? "queue"
          : "menu";
  useEffect(() => {
    if (!pageState || !aa || platform.mode !== "platform") return;
    const url = platform.apiUrl;
    const send = () => {
      // a browser tab in the background is not there; the desktop client's page is hidden in every game while the
      // player plays (friends saw desktop players go offline after 3 minutes of a game)
      if (document.visibilityState !== "visible" && !isDesktop()) return;
      void reportPresence(url, pageState, playerColor(aa)).catch((e) => console.info("presence not sent: " + String(e)));
    };
    send();
    const t = window.setInterval(send, 60000);
    document.addEventListener("visibilitychange", send);
    return () => {
      window.clearInterval(t);
      document.removeEventListener("visibilitychange", send);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [pageState, platform.mode === "platform" ? platform.user?.id : null, aa]);

  // the Friends panel keeps rendering while it shrinks back into its cell (380 ms); a game
  // that starts closes it
  useEffect(() => {
    if (friendsUp) {
      setFriendsShown(true);
      return;
    }
    const t = window.setTimeout(() => setFriendsShown(false), 380);
    return () => window.clearTimeout(t);
  }, [friendsUp]);

  // shown before the browser paints or runs a timer: the Esc menu's SETTINGS closes the menu in the same render, and on
  // the desktop client a sheet that came a frame later gave the keys back to the game in between, so the page hid over
  // the game and came back (a flash in fullscreen)
  useLayoutEffect(() => {
    if (settingsUp) {
      setSettingsShown(true);
      return;
    }
    const t = window.setTimeout(() => setSettingsShown(false), 380);
    return () => window.clearTimeout(t);
  }, [settingsUp]);

  /* The Settings sheet's live preview: with CAMERA open over the home screen the
     attract scene follows a cycle with the player's own custom camera (SCENE_PLAYER_CAMERA, not
     saved) and a focused glance row holds a glance (SCENE_PLAYER_GLANCE); whenever the camera
     shows the player's cycle in the middle of the screen (that preview, or any tab over a game)
     the 3D view's centre moves to the middle of the part the sheet leaves free
     (BROWSER_LENS_SHIFT, in half widths). The scene then drives its camera course
     (SCENE_PLAYER_COURSE: a cycle in the player's colour on straights, S-bends, reversals and a
     brake, the part chosen by the focused row) instead of the recorded rounds. On GRAPHICS a
     focused ZONES row shows one zone drawn with the player's own ZONE_* settings and a cycle
     driving a square in it (SCENE_ZONE_PREVIEW). All of them go back to 0 when the sheet closes. A
     bundle without them is left alone (setConfig of an unknown name raises an error). */
  useEffect(() => {
    if (!aa) return;
    const set = (name: string, value: string) => {
      const item = aa.getConfig(name);
      if (item && Number(item.value) !== Number(value)) aa.setConfig(name, value);
    };
    const look = settingsUp && settingsPreview.camera && !inGame;
    set("SCENE_PLAYER_CAMERA", look ? "1" : "0");
    set("SCENE_PLAYER_GLANCE", look && settingsPreview.glance ? "1" : "0");
    // the camera course instead of the recorded rounds, the part the focused row needs
    set("SCENE_PLAYER_COURSE", look ? String(settingsPreview.course) : "0");
    const zone = settingsUp && settingsPreview.zone && !inGame;
    set("SCENE_ZONE_PREVIEW", zone ? "1" : "0");
    const shift = () => {
      let s = 0;
      const el = document.getElementById("settings");
      if (settingsUp && el && (look || zone || inGame)) {
        const r = el.getBoundingClientRect();
        const w = window.innerWidth;
        // the sheet at the right: the middle of what is left of it; at the left, of what is right
        if (w > 0 && r.width > 0 && r.width < w * 0.8) s = r.left > w - r.right ? r.left / w - 1 : r.right / w;
      }
      set("BROWSER_LENS_SHIFT", String(Math.round(s * 1000) / 1000));
    };
    // after the layout settles (the sheet changes sides with CAMERA in a game)
    const id = window.requestAnimationFrame(() => window.requestAnimationFrame(shift));
    window.addEventListener("resize", shift);
    return () => {
      window.cancelAnimationFrame(id);
      window.removeEventListener("resize", shift);
    };
  }, [aa, settingsUp, settingsPreview, inGame, settingsTab]);

  // a game that starts or ends under an open sheet closes it (its place changes sides)
  const settingsInGame = useRef(inGame);
  useEffect(() => {
    if (settingsInGame.current !== inGame && settingsUp) {
      setSettingsOpen(false);
      setSettingsUp(false);
    }
    settingsInGame.current = inGame;
  }, [inGame, settingsUp]);

  useEffect(() => {
    if (!inGame || !friendsUp) return;
    setFriendsOpen(false);
    setFriendsUp(false);
  }, [inGame, friendsUp]);

  // the friends cell's count of requests and the friends' names: read for whoever is signed in, every minute while the
  // queue is up, and when the window comes back in front (the panel reads it again whenever it opens; a message from
  // someone reads it too, messages.ts)
  const friendsUserId = platform.mode === "platform" && platform.user ? platform.user.id : null;
  useEffect(() => {
    if (!friendsAccount(platform) || inGame) return;
    const read = () => void refreshFriends().catch((e) => console.info("friends not read: " + String(e)));
    read();
    const t = window.setInterval(read, 60000);
    const back = () => {
      if (document.visibilityState === "visible") refreshFriendsSoon();
    };
    window.addEventListener("focus", back);
    document.addEventListener("visibilitychange", back);
    return () => {
      window.clearInterval(t);
      window.removeEventListener("focus", back);
      document.removeEventListener("visibilitychange", back);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [friendsUserId, friendsLive, inGame]);

  // this player's mutes: read for whoever plays now, and when a game starts
  useEffect(() => {
    void refreshMutes();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [friendsUserId, platform.mode === "platform" && platform.config.features.mutes, inGame]);

  // the Profile stage keeps rendering while it shrinks back into the chip (380 ms)
  useEffect(() => {
    if (profile) {
      setProfileShown(true);
      return;
    }
    const t = window.setTimeout(() => setProfileShown(false), 380);
    return () => window.clearTimeout(t);
  }, [profile]);

  // the desktop client: a reloaded page finds its room again, and only then may events and keys that waited arrive
  useEffect(() => {
    if (!aa || !isDesktop()) return;
    const saved = resumeHostContext();
    const s = aa.getState().state;
    if (saved && (s === "playing" || s === "syncing" || s === "fetching")) {
      const server = JSON.parse(saved) as ServerEntry;
      noteRoom(server);
      const { utf8, official } = oursIs(server);
      setChatUtf8(utf8);
      setRoomFrom({ url: server.url, official, entry: server });
    }
    const ready = window.setTimeout(hostAppReady, 0);
    return () => window.clearTimeout(ready);
  }, [aa, noteRoom]);

  // the desktop client's sign-in, in the player's browser: the Profile's forms, once
  const desktopAsked = useRef(false);
  useEffect(() => {
    if ((!DESKTOP_RETURN && !DESKTOP_DEVICE_PAGE) || desktopAsked.current || phase === "loading" || platform.mode !== "platform") return;
    desktopAsked.current = true;
    if (!platform.user || platform.user.isGuest) openProfile("signin");
  }, [phase, platform, openProfile]);

  // an emailed account link opens the Profile stage once the page is ready (the scene
  // runs behind it as always); without a platform it is dropped
  useEffect(() => {
    if (!accountLink || phase === "loading" || platform.mode === "loading") return;
    if (platform.mode !== "platform") {
      setAccountLink(null);
      return;
    }
    openProfile();
  }, [accountLink, phase, platform.mode, openProfile]);

  // who is signed in may change elsewhere (another tab, a revoked session, a password
  // reset): ask again when this tab comes back, at most every 10 s. It only updates
  // the chip and the next connect; a running game keeps its login (the server
  // authenticated that connection already).
  useEffect(() => {
    if (platform.mode !== "platform") return;
    let last = Date.now();
    const again = () => {
      if (document.visibilityState !== "visible" || Date.now() - last < 10000) return;
      last = Date.now();
      void refreshPlatformUser();
    };
    window.addEventListener("focus", again);
    document.addEventListener("visibilitychange", again);
    return () => {
      window.removeEventListener("focus", again);
      document.removeEventListener("visibilitychange", again);
    };
  }, [platform.mode]);

  // Quick Play through the platform: time the regions once, before the first press
  useEffect(() => {
    if (platform.mode === "platform" && platform.config.features.quickplay === true) void preferredRegion();
  }, [platform]);


  /* Chatting, as the desktop client has it: while its chat line, its console or its in-game menu
     is open the player is marked chatting (the others see it) and the game's chatbot steers the
     cycle meanwhile (gCycle.cpp, the owner's client). Here every page layer over a game counts:
     the chat panel on any view, the Esc menu, a password prompt, Settings, Friends, the Profile.
     Set again on every round start and state change: a flag set before the round's player
     existed would be lost (the local game too: its state is "local", not "playing"). */
  const chatting = (session === "playing" || session === "local") && (chatOpen || menuOpen || authUp || settingsUp || friendsUp || profile);
  useEffect(() => {
    if (!aa || phase !== "ready") return;
    const s = aa.getState().state;
    if (s === "playing" || s === "local" || !chatting) aa.setChatting(chatting);
  }, [aa, phase, chatting, session, rounds.started]);

  // body classes carry the page's phases to the CSS; data-* on <html> expose the scene
  useEffect(() => {
    const body = document.body;
    body.classList.toggle("is-loading", loading);
    body.classList.toggle("is-launch", launchHold);
    body.classList.toggle("is-stage", !!mode && !inGame);
    // the Server Browser's own page: the wordmark and the status bar stay over it
    body.classList.toggle("is-servers", serversPage);
    // the Tournaments page in that frame: the wordmark at the left of its own top band (tournaments.css)
    body.classList.toggle("is-tours", serversPage && mode === "tours");
    // the Profile sheet over the home screen: the queue stays, dimmed, the chip lit
    body.classList.toggle("is-profile", profile && !inGame);
    body.classList.toggle("is-game", inGame);
    body.classList.toggle("is-profile-game", profile && inGame);
    body.classList.toggle("is-menu-game", (menuOpen || authUp) && inGame);
    // the scoreboard in the left sheet's place: the chat's lines at rest make way
    body.classList.toggle("is-scores-game", scoresUp);
    // the Friends panel over the home screen: dimmed as behind the Profile, its cell lit
    body.classList.toggle("is-friends", friendsUp && !inGame);
    // the bell's panel: the menu steps back as behind the Friends panel, so one thing has the focus
    body.classList.toggle("is-news", newsUp && !inGame);
    // the Console over the home screen: the queue dims and goes out of reach
    body.classList.toggle("is-console", chatOpen && !inGame);
    // the Settings sheet over the home screen; on CAMERA and GRAPHICS the scene comes up to full
    body.classList.toggle("is-settings", settingsUp && !inGame);
    body.classList.toggle("is-settings-look", settingsUp && !inGame && (settingsTab === "camera" || settingsTab === "graphics"));
  }, [loading, launchHold, mode, profile, inGame, menuOpen, authUp, chatOpen, friendsUp, newsUp, settingsUp, settingsTab, serversPage, scoresUp]);

  // the page's view for session_end (analytics.ts): where a visitor was when they left
  const screen = loading
    ? "loading"
    : inGame
      ? profile
        ? "game_profile"
        : settingsUp
          ? "game_settings"
          : friendsUp
            ? "game_friends"
            : chatOpen
              ? "game_chat"
              : menuOpen || authUp
                ? "game_menu"
                : session === "local"
                  ? "local_game"
                  : "game"
      : profile
        ? "profile"
        : settingsUp
          ? "settings"
          : friendsUp
            ? "friends"
            : chatOpen
              ? "console"
              : ban
                ? "ban"
                : serversPage
                  ? "servers"
                  : mode
                    ? "connecting_" + mode
                    : "home";
  useEffect(() => setScreen(screen), [screen]);
  // the bug report's screen changes, each with its reason (bugs/watch.ts)
  useEffect(() => noteScreen(screen), [screen]);

  useEffect(() => {
    const html = document.documentElement;
    html.dataset.session = session;
    html.dataset.sceneState = scene ? String(scene.state) : "0";
    html.dataset.sceneTransitioning = scene && scene.transitioning ? "1" : "0";
  }, [session, scene]);

  // Quick Play for checks: the finding step's phase and the room the platform chose
  useEffect(() => {
    const html = document.documentElement;
    html.dataset.quickplay = finding ? finding.phase : "";
    html.dataset.quickplayRoom = quickRoom;
  }, [finding, quickRoom]);

  // the platform for checks: data-platform loading/community/platform, the signed-in gid
  useEffect(() => {
    const html = document.documentElement;
    html.dataset.platform = platform.mode;
    html.dataset.platformUser = platform.mode === "platform" && platform.user ? platform.user.gid : "";
    html.dataset.platformAccount = platform.mode === "platform" && platform.user && !platform.user.isGuest ? "1" : "0";
  }, [platform]);

  // what a round and a match earned: the platform's numbers after each round
  const rewards = useRewards({ platform, active: real === "playing" && rewardGame, roundsEnded: rounds.ended, roundsStarted: rounds.started });
  const xpLine = rewards.line;
  const offer = rewards.offer;
  // an offer of a closer server takes the rewards' place (the XP line stays)
  const summary = offer ? null : rewards.summary;
  // the match summary's LEADERBOARD row: today's place, read when a summary comes up
  const [summaryPlace, setSummaryPlace] = useState<MyPlace | null>(null);
  useEffect(() => {
    setSummaryPlace(null);
    if (!summary || !boardsLive) return;
    let gone = false;
    void readMyPlaces(placesBoard, placesSort).then((p) => !gone && setSummaryPlace(p?.today ?? null));
    return () => {
      gone = true;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [summary?.key]);

  // for checks: the level the page last saw (GET /v1/me progression), "" without one
  const progression = useProgression();
  // a guest with progress to lose, where an account could keep it: the chip's "not saved"
  const unsaved =
    platform.mode === "platform" &&
    platform.config.features.accounts &&
    !!platform.user?.isGuest &&
    !!progression &&
    progressionOwner() === platform.user.id &&
    (progression.xp > 0 || progression.stats.matches > 0);
  useEffect(() => {
    document.documentElement.dataset.progressionLevel = progression ? String(progression.level) : "";
  }, [progression]);
  // the chip's level: read once for whoever plays now (a guest on arrival, a sign-in, New
  // player), not only when a game or the Profile asks
  const platformUserId = platform.mode === "platform" && platform.user ? platform.user.id : null;
  useEffect(() => {
    if (platformUserId && progressionOn(platform)) void refreshProgression();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [platformUserId]);
  // the level the platform has for whoever plays now (the chip, the player card)
  const myLevel = progression && platform.mode === "platform" && platform.user && progressionOwner() === platform.user.id ? progression.level : null;
  // a player who has played: an account, or a guest over level 1. The desktop client has no guests: one who is not signed in, with games on the device
  const yearUser = platform.mode === "platform" ? platform.user : null, yearHandle = yearUser && !yearUser.isGuest ? yearUser.handle ?? null : null;
  const yearHere = useMemo(() => isDesktop() && platform.mode === "platform" && playedOnDevice(), [platform]);
  const yearKnown = yearUser ? !yearUser.isGuest || (myLevel ?? 0) > 1 : yearHere;
  const yearApi = platform.mode === "platform" ? platform.apiUrl : null;
  useEffect(() => setYearWho(yearKnown ? { handle: yearHandle, api: yearApi } : null), [yearKnown, yearHandle, yearApi]);

  // for checks: the line and the summary on screen now, and how many of each came so far
  const seen = useRef({ lineKey: 0, lines: 0, total: 0, summaryKey: 0, summaries: 0 });
  useEffect(() => {
    const html = document.documentElement;
    const c = seen.current;
    if (xpLine && xpLine.key !== c.lineKey) {
      c.lineKey = xpLine.key;
      c.lines++;
      c.total += xpLine.amount;
    }
    if (summary && summary.key !== c.summaryKey) {
      c.summaryKey = summary.key;
      c.summaries++;
    }
    html.dataset.xpLine = xpLine ? [xpLine.amount !== 0 ? xpText(xpLine.amount) : "", xpLine.levelUp ? "level " + xpLine.level : ""].filter(Boolean).join(" ") : "";
    html.dataset.xpLines = String(c.lines);
    html.dataset.xpTotal = String(c.total);
    html.dataset.matchSummary = summary ? summary.match.id : "";
    html.dataset.matchSummaries = String(c.summaries);
    html.dataset.savePrompt = summary?.save ?? "";
  }, [xpLine, summary]);

  // for checks: the offer of a closer server on screen now (its phase: open / accepted / moving) and its id
  useEffect(() => {
    document.documentElement.dataset.moveOffer = offer ? offer.phase : "";
    document.documentElement.dataset.moveOfferId = offer ? offer.offer.id : "";
  }, [offer]);

  // for checks: the chat overlay's line open now, and on which view
  useEffect(() => {
    document.documentElement.dataset.chatOpen = chatOpen ? "1" : "";
    document.documentElement.dataset.chatView = chatOpen ? chatView : "";
  }, [chatOpen, chatView]);

  // for checks: the conduct line on screen now
  useEffect(() => {
    document.documentElement.dataset.conductLine = conductLine ? "1" : "";
  }, [conductLine]);

  // a press outside the open sheet (Profile, Friends, Settings) closes it, as Esc does; the
  // dimmed home screen behind it takes no pointer, so this is the press players reach for. The
  // press does nothing else (it neither starts a lane nor reaches the game, nor reopens the
  // sheet from its own cell). The Esc menu in a game is one too: a press on
  // the game behind it resumes, and the game never gets that press. Two holds: a Settings key capture only cancels, and words typed
  // into a Profile or Friends form stay up (its close cell flashes instead), since the sheet
  // opens at home again and they would be gone. Other dialogs and the chat keep their presses.
  const typedIn = useRef<string | null>(null);
  useEffect(() => {
    const sheet = profile ? "profile" : friendsUp ? "friends" : settingsUp ? "settings" : menuOpen && inGame ? "game-menu" : null;
    if (!sheet || authUp) {
      typedIn.current = null;
      return;
    }
    const swallow = (e: Event) => {
      e.preventDefault();
      e.stopImmediatePropagation();
    };
    const typed = (e: Event) => {
      const t = e.target as HTMLElement;
      const el = t.closest<HTMLElement>("#profile, #friends, #game-menu");
      if (el && t.id !== "profile-name") typedIn.current = el.id + ":" + (el.dataset.view ?? "");
    };
    const kept = (el: HTMLElement) =>
      typedIn.current === el.id + ":" + (el.dataset.view ?? "") &&
      [...el.querySelectorAll<HTMLInputElement | HTMLTextAreaElement>("input:not([type=checkbox]):not([type=radio]):not([type=hidden]), textarea")].some(
        (f) => f.id !== "profile-name" && f.value.trim() !== ""
      );
    let nudged = 0;
    const down = (e: PointerEvent) => {
      const el = document.getElementById(sheet);
      const t = e.target as Element | null;
      if (!el || el.hidden || !t || el.contains(t) || t.closest('[role="dialog"], [role="alertdialog"], .chat, #dm-dock')) return;
      swallow(e);
      // the click and mousedown this press makes go nowhere either
      const once = (ev: Event) => swallow(ev);
      window.addEventListener("mousedown", once, { capture: true, once: true });
      window.addEventListener("click", once, { capture: true, once: true });
      window.setTimeout(() => {
        window.removeEventListener("mousedown", once, { capture: true });
        window.removeEventListener("click", once, { capture: true });
      }, 600);
      if (sheet === "settings") {
        if (settingsRef.current?.capturing()) settingsRef.current.back();
        else closeSettings();
        return;
      }
      if (kept(el)) {
        el.dataset.nudge = "1";
        window.clearTimeout(nudged);
        nudged = window.setTimeout(() => delete el.dataset.nudge, 700);
        return;
      }
      // the name commits on blur, which the swallowed press no longer gives it
      (document.activeElement as HTMLElement | null)?.blur();
      if (sheet === "profile") closeProfile();
      else if (sheet === "game-menu") setMenuOpen(false);
      else closeFriends();
    };
    window.addEventListener("pointerdown", down, { capture: true });
    document.addEventListener("input", typed, { capture: true });
    return () => {
      window.removeEventListener("pointerdown", down, { capture: true });
      document.removeEventListener("input", typed, { capture: true });
      window.clearTimeout(nudged);
    };
  }, [authUp, closeFriends, closeProfile, closeSettings, friendsUp, inGame, menuOpen, profile, settingsUp]);

  // first_turn, once per page load, from a turn key (keys below) or a touch turn button (TouchControls); in the desktop
  // client from the game (its firstTurn event: the page is hidden while the game runs and never sees the key)
  const noteFirstTurn = useRef<(input: "key" | "touch" | "game") => void>(() => {});
  noteFirstTurn.current = (input) => {
    if (firstTurnSent.current || (!playingNow && input !== "game")) return;
    firstTurnSent.current = true;
    track("first_turn", {
      ms: sinceNavigation(),
      sincePlay: firstPlayAt.current === null ? undefined : performance.now() - firstPlayAt.current,
      mode: playMode.current ?? undefined,
      input
    });
  };

  useEffect(() => (aa && isDesktop() ? aa.on("firstTurn", () => noteFirstTurn.current("game")) : undefined), [aa]);

  // keyboard: arrows/Enter/Esc as the prototype, Tab by hand (keyboard.ts)
  const closeQuitAsk = useCallback(() => setQuitAsk(false), []);
  // a dialog, a question or a duel shown over the home screen (the sheets stay in the page, hidden, while closed)
  const openOverMenu = () =>
    [...document.querySelectorAll("[role=dialog], [role=alertdialog], #crash-notice, #move-ask, #duel-home-slot .duel, #app-choice")].some((el) => el.getClientRects().length > 0);
  // anything else that opens takes the question away (it does not come back with the home screen)
  useEffect(() => {
    if (inGame || mode || settingsUp || friendsUp || profile) setQuitAsk(false);
  }, [inGame, mode, settingsUp, friendsUp, profile]);
  const keys = useRef<(e: KeyboardEvent) => void>(() => {});
  keys.current = (e: KeyboardEvent) => {
    // the first turn of this page load (the game reads the key itself; this only notes it)
    if (!firstTurnSent.current && playingNow && !e.repeat && !isTextField(e.target) && isTurnKey(aa, e.code)) {
      noteFirstTurn.current("key");
    }

    // the chat dock (ChatDock.tsx): Tab runs through it and, past either end, on into the sheet
    // that is up (else the home screen's menu); Esc puts the window into its tab; Enter or Space
    // on one of its buttons is clicked here (the client takes the keys); the well keeps its own
    // (Enter sends there)
    const dock = document.getElementById("dm-dock");
    const sheetEl = profile ? document.getElementById("profile") : friendsUp ? document.getElementById("friends") : settingsUp ? document.getElementById("settings") : null;
    if (dock && e.target instanceof Node && dock.contains(e.target)) {
      if (e.key === "Tab") {
        e.preventDefault();
        const next = sheetEl ?? (serversPage ? null : frameRef.current);
        if (wouldWrap(e.shiftKey, dock) && (next === null || focusableIn(next))) moveFocus(e.shiftKey, next);
        else moveFocus(e.shiftKey, dock);
      } else if (e.key === "Escape") {
        e.preventDefault();
        if (!dockRef.current?.back()) chipRef.current?.focus({ preventScroll: true });
      } else if ((e.key === "Enter" || e.key === " ") && !isTextField(e.target)) {
        const el = e.target as HTMLElement;
        if (el.tagName === "BUTTON") {
          e.preventDefault();
          if (!(el as HTMLButtonElement).disabled) el.click();
        }
      }
      return;
    }

    // the Settings sheet handles its own keys (data-aa-keys="page", Settings.tsx); Esc with the
    // focus outside it (a click on the scene) closes it
    if (settingsUp) {
      const el = document.getElementById("settings");
      if (!inGame && e.key === "Escape" && el && !el.contains(e.target as Node)) {
        e.preventDefault();
        closeSettings();
      }
      return;
    }

    // the Profile sheet: its fields keep their keys (typing, Space on the checkbox,
    // Enter submits), but Tab stays inside it and Esc steps back even from a field; the
    // arrows move between its lanes and buttons as in the in-game menu (not from a field,
    // whose caret they move); Enter or Space on one of its buttons is clicked here (the
    // client takes the keys)
    // (the Friends panel the same way)
    const sheet = profile
      ? { el: document.getElementById("profile"), back: () => profileRef.current?.back() ?? false, close: closeProfile }
      : friendsUp
        ? { el: document.getElementById("friends"), back: () => friendsRef.current?.back() ?? false, close: closeFriends }
        : null;
    if (sheet) {
      if (e.key === "Tab") {
        e.preventDefault();
        // past either end into the chat dock when it shows (its own Tab hands the focus back)
        moveFocus(e.shiftKey, wouldWrap(e.shiftKey, sheet.el) && focusableIn(dock) ? dock : sheet.el);
      } else if ((e.key === "ArrowDown" || e.key === "ArrowUp") && !isTextField(e.target)) {
        e.preventDefault();
        moveFocus(e.key === "ArrowUp", sheet.el);
      } else if (e.key === "Escape") {
        e.preventDefault();
        profileEscAt.current = performance.now();
        if (!sheet.back()) sheet.close();
      } else if ((e.key === "Enter" || e.key === " ") && !isTextField(e.target)) {
        const el = e.target as HTMLElement | null;
        if (el && el.tagName === "BUTTON") {
          e.preventDefault();
          if (!(el as HTMLButtonElement).disabled) el.click();
        } else if (el && el.tagName === "A" && e.key === "Enter") {
          e.preventDefault();
          el.click(); // a document link (the consent line): a new tab
        }
      }
      return;
    }

    // a tournament sheet's fields: Esc closes the sheet from them too (it opens with the focus in one)
    if (isTextField(e.target) && !(e.key === "Escape" && !inGame && mode === "tours" && toursRef.current?.region())) return;

    // the Console over the home screen: the game's CONSOLE_INPUT key (` by default) when no
    // text field has the focus (in a game the client raises consoleOpen itself)
    if (!inGame && !mode && !e.repeat && !e.ctrlKey && !e.altKey && !e.metaKey && consoleKey(e.code)) {
      e.preventDefault();
      openConsole();
      return;
    }

    // the game's TOGGLE_FULLSCREEN key (p) outside a game: the client raises its fullscreen
    // event only in one, so the page toggles it here (the press is the user gesture it needs);
    // never a key the page itself uses
    if (!inGame && !e.repeat && !e.ctrlKey && !e.altKey && !e.metaKey && !PAGE_KEYS.has(e.key) && boundKey("TOGGLE_FULLSCREEN", e.code, [])) {
      e.preventDefault();
      // the desktop client: the game's window, as Settings' switch does (the Fullscreen API only fills the window with
      // the page; in a game the client toggles it itself)
      if (isDesktop() && aa) aa.setConfig("FULLSCREEN", aa.getConfig("FULLSCREEN")?.value === "1" ? "0" : "1");
      else toggleFullscreen();
      return;
    }

    // a link of the documents line: Enter follows it (the client takes Enter too)
    if (!inGame && e.key === "Enter" && (e.target as HTMLElement | null)?.tagName === "A") {
      e.preventDefault();
      (e.target as HTMLElement).click();
      return;
    }

    // the chip: Enter or Space opens the Profile stage; the friends cell its panel
    if (!inGame && (!mode || serversPage) && e.target === chipRef.current && (e.key === "Enter" || e.key === " ")) {
      e.preventDefault();
      openProfile();
      return;
    }
    if (!inGame && (!mode || serversPage) && e.target === friendsCellRef.current && (e.key === "Enter" || e.key === " ")) {
      e.preventDefault();
      openFriends();
      return;
    }
    // the bell: Enter or Space opens its panel (and closes it again)
    if (!inGame && e.target === newsCellRef.current && (e.key === "Enter" || e.key === " ")) {
      e.preventDefault();
      if (newsUp) closeNews(false);
      else openNews();
      return;
    }
    // the home screen's duel panel: Enter or Space on ACCEPT, DECLINE or CANCEL
    // and the invite's choice of the app or the browser (AppChoice); the year review's "Not now" and its cell (yearReady)
    const duelAct = (e.target as HTMLElement | null)?.closest?.("#duel-home-slot button, #app-choice-slot button, #app-choice-slot a, .year-show button, button.status-year") as HTMLButtonElement | null;
    if (!inGame && duelAct && (e.key === "Enter" || e.key === " ")) {
      e.preventDefault();
      if (!duelAct.disabled) duelAct.click();
      return;
    }
    // the highlights' line: Enter or Space on "Hide highlights"
    if (!inGame && (e.target as HTMLElement | null)?.classList?.contains("home-reel-hide") && (e.key === "Enter" || e.key === " ")) {
      e.preventDefault();
      (e.target as HTMLElement).click();
      return;
    }

    if (e.key === "Tab") {
      if (inGame) return; // the game's SCORE key
      e.preventDefault();
      // the Server Browser's Tab runs through the page and the status bar over it (the chat dock
      // too); on the home screen past either end of the menu into the dock when it shows
      const region = serversPage ? (mode === "tours" ? toursRef.current?.region() ?? null : null) : mode ? document.getElementById("stage") : frameRef.current;
      moveFocus(e.shiftKey, !serversPage && !mode && wouldWrap(e.shiftKey, region) && focusableIn(dock) ? dock : region);
      return;
    }

    if (inGame) {
      // the room's ready check: R says ready, outside the chat line
      if (readyUp && readyState.phase === "check" && !readyState.mine && e.code === "KeyR" && !e.repeat && !e.ctrlKey && !e.altKey && !e.metaKey && !isTextField(e.target)) {
        pressReady();
        return;
      }

      // Escape is the game's INGAME_MENU key: the menuOpen event opens the menu; inside
      // it the keys are the page's (data-aa-keys) and GameMenu handles them
      return;
    }

    if (mode) {
      // the Server Browser's page takes its keys first (ServerBrowser.tsx); Esc it leaves goes home
      if (serversPage && (mode === "boards" ? boardsRef : mode === "tours" ? toursRef : mode === "games" ? gamesRef : browserRef).current?.key(e)) return;
      const onStage = e.target as HTMLElement | null;
      if ((e.key === "Enter" || e.key === " ") && onStage?.tagName === "BUTTON" && onStage.closest("#stage")) {
        e.preventDefault();
        onStage.click();
        return;
      }
      if (e.key === "Escape") {
        e.preventDefault();
        collapse("home: Esc on the " + mode + " screen" + (e.repeat ? " (key held)" : ""));
      }
      return;
    }

    if (e.key === "ArrowDown" || e.key === "ArrowRight") {
      e.preventDefault();
      focusTile(focused + 1, true);
    } else if (e.key === "ArrowUp" || e.key === "ArrowLeft") {
      e.preventDefault();
      focusTile(focused - 1, true);
    } else if (e.key === "Enter") {
      e.preventDefault();
      select(MODES[focused].mode);
    } else if (e.key === "Escape") {
      e.preventDefault();
      // a note goes first; then on the desktop game Esc asks to quit, only with nothing else open over the menu
      if (note) setNote(null);
      else if (isDesktop() && !e.repeat && !loading && !newsUp && !chatOpenRef.current && !openOverMenu()) setQuitAsk(true);
    }
  };

  // the keys bound to an action (the key map's codes; the fallback when it says none)
  const boundKey = (action: string, code: string, fallback: string[]): boolean => {
    if (!code) return false;
    let codes = fallback;
    try {
      const bound = aa?.getBindings().filter((b) => b.action === action && b.code).map((b) => b.code as string) ?? [];
      if (bound.length) codes = bound;
    } catch {
      // the key map unreadable: the fallback
    }
    return codes.includes(code);
  };
  // the keys bound to CONSOLE_INPUT (` when it says none)
  const consoleKey = (code: string): boolean => boundKey("CONSOLE_INPUT", code, ["Backquote"]);

  useEffect(() => {
    const handler = (e: KeyboardEvent) => keys.current(e);
    document.addEventListener("keydown", handler);
    return () => document.removeEventListener("keydown", handler);
  }, []);

  // the room's invite link and a watched match's event page, for the menu here and the desktop client's own
  const menuInvite =
    privateCode && session === "playing"
      ? privateRoomLink(privateCode)
      : gameCode && session === "playing"
        ? inviteLink(gameCode, myInvite, roomFrom?.entry.direct?.key ?? null)
        : null;
  const menuEventPage =
    tourWatch && session === "playing"
      ? () => {
          const v: TourView = { kind: "event", slug: tourWatch.slug, tab: "overview" };
          leaveGame("home: game menu EVENT PAGE");
          openTourView(v);
        }
      : null;

  // the desktop client draws its Esc menu in a game itself (src/tron/gHudMenu.h: a page over a full screen game flashes
  // black as it comes and goes). It gets this menu's lanes and words (host_menu); what only this menu shows (a
  // challenge, a server's move, the team choice) keeps the Esc key's menu here
  // the next round's lineup: a room with LINEUP 1, in a network game
  const lineupShown = inGame && session === "playing" && lineup.on ? lineup : null;
  const hostMenuText =
    isDesktop() && inGame
      ? JSON.stringify({
          own: !!menuDuel || askLine?.kind === "ask" || askLine?.kind === "invite" || !!teamShown,
          teams: !!teamSwitchShown && !teamShown,
          lineup: !!lineupShown,
          eventPage: !!menuEventPage,
          friends: !!friendsAccount(platform),
          // CLIPS: the game shows it while the player has no live cycle, and opens the clip viewer itself
          clips: hostHasClipViewer(),
          invite: menuInvite ?? "",
          words: {
            resume: t("game.menu.resume"),
            clips: t("game.menu.clips"),
            teams: t("game.menu.teams"),
            lineup: t("game.menu.lineup"),
            eventPage: t("game.menu.eventPage"),
            invite: t("game.menu.invite"),
            friends: t("game.menu.friends"),
            settings: t("game.menu.settings"),
            leave: t("game.menu.leave"),
            players: t("game.players.title"),
            training: t("game.players.training"),
            you: t("game.players.you"),
            bot: t("game.players.bot"),
            esc: t("common.esc"),
            yours: t("game.teams.yours"),
            noTeam: t("game.players.noTeam"),
            inviteCopied: t("game.menu.inviteCopied"),
            inviteShown: t("game.menu.inviteShown")
          }
        })
      : null;
  useEffect(() => {
    if (hostMenuText) hostMenu(hostMenuText);
  }, [hostMenuText]);
  // a lane of that menu that is the page's (the menuAct event): LEAVE THE GAME and EVENT PAGE as here; SETTINGS, FRIENDS,
  // TEAMS and a player's card open that part of the page, and Esc there goes back to the game's menu
  const menuActNow = useRef<(act: string, id: number | null) => void>(() => {});
  menuActNow.current = (act, id) => {
    if (!inGame) return;
    if (act === "leave") return leaveGame("home: the desktop client's game menu Leave");
    if (act === "eventPage") return menuEventPage?.();
    if (act === "settings") return openSettings();
    const view: MenuDirect | null =
      act === "player" && id !== null ? { kind: "card", id } : act === "friends" ? { kind: "friends" } : act === "teams" ? { kind: "teams" } : act === "lineup" ? { kind: "lineup" } : null;
    if (!view) return;
    if (view.kind === "friends") void refreshFriends().catch(() => {});
    menuDirect.current = view;
    menuBackTo.current = { act, id: id ?? 0 };
    screenWhy("menu: " + act + " from the desktop client's menu");
    setMenuOpen(true);
  };
  useEffect(() => {
    if (menuAct) menuActNow.current(menuAct.act, menuAct.id);
  }, [menuAct]);

  // ---- the page --------------------------------------------------------------------

  return (
    <>
      {/* the fade between the home menu's segments: black over the picture, under the page */}
      <div className="reel-veil" aria-hidden="true" style={{ opacity: reel.veil.on ? 1 : 0, transitionDuration: reel.veil.ms + "ms" }} />
      <main className="frame" id="frame" ref={frameRef}>
        {/* the page's one h1: the wordmark, or on the Tournaments page its event (the hero's title) */}
        {stageOpen && mode === "tours" ? (
          <div className="mark">
            Retrocycles
            <i className="mark-load" id="mark-load" aria-hidden="true" style={{ "--load": loadFraction } as React.CSSProperties} />
          </div>
        ) : (
          <h1 className="mark">
            Retrocycles
            <i className="mark-load" id="mark-load" aria-hidden="true" style={{ "--load": loadFraction } as React.CSSProperties} />
          </h1>
        )}

        <div className="status" id="status">
        <Chip
          ref={chipRef}
          name={player.name}
          raw={player.raw}
          handle={platform.mode === "platform" && platform.user && !platform.user.isGuest ? platform.user.handle : null}
          unsaved={unsaved}
          level={myLevel}
          disabled={!aa}
          onOpen={() => {
            // the sheet hangs from the chip: a second press puts it away
            if (profile) return closeProfile();
            claimOpened("chip");
            openProfile();
          }}
        />
        {!inGame && <YearCell year={year} />}
        {friendsLive && (
          <FriendsCell
            ref={friendsCellRef}
            requests={friendsList?.incoming.length ?? 0}
            disabled={!aa}
            onOpen={() => (friendsUp ? closeFriends() : openFriends())}
          />
        )}
        {friendsLive && hasConversations && (
          <MessagesCell unread={dockUnread} disabled={!aa || inGame} onOpen={() => dockRef.current?.toggle()} />
        )}
        {news.status !== "off" && (
          <NewsCell
            ref={newsCellRef}
            unread={news.status === "ready" ? news.unread : null}
            open={newsUp}
            disabled={!aa}
            onToggle={() => (newsUp ? closeNews(false) : openNews())}
          />
        )}
        <SettingsCell ref={settingsCellRef} pressed={settingsUp} disabled={!aa} onOpen={() => (settingsUp ? closeSettings() : openSettings())} />
        {newsUp && news.status !== "off" && !inGame && <NewsPanel news={news} cell={newsCellRef.current} onClose={closeNews} />}
        </div>

        <Strip ref={stripRef} focused={focused} note={note} offline={offline} onUnavailable={checkConnection} live={live} says={laneEvent ? { tours: laneLine(laneEvent) } : undefined} onFocusTile={focusTile} onSelect={(m) => select(m)} />

        <YearShow year={year} name={yearName(player.name, yearHandle)} />

        {/* what the game is, in words a reader (and a search engine) sees on the home screen; the desktop client's
            players have the game already, so there is no line */}
        {!isDesktop() && <p className="home-say" id="home-say">{t("home.say")}</p>}
        {reel.line && reelHeld && (
          <HomeReelLine
            line={reel.line}
            onOpen={(link) => {
              const url = new URL(link, location.href);
              const v = url.origin === location.origin ? tourViewOfPath(url.pathname, url.hash) : null;
              if (v) openTourView(v);
              else if (url.origin === location.origin) location.assign(url.href);
              else window.open(url.href, "_blank", "noopener");
            }}
            onHide={() => {
              setMenuBackground("scene");
              setReelHidNote(true);
            }}
          />
        )}
        {reelHidNote && !(reel.line && reelHeld) && (
          <p className="home-say home-reel-note" role="status">
            {t("home.reel.hidden")}
          </p>
        )}
        <DocsLine />

        {cookieBanner && !loading && !mode && !inGame && <CookieBanner />}
        {homeBarEvent && homeFeatured && !profile && !settingsUp && !friendsUp && (
          <HomeScoreBar
            event={homeBarEvent}
            featured={homeFeatured}
            onOpen={() => openTourView({ kind: "event", slug: homeBarEvent.slug, tab: homeFeatured.match.stageId })}
            // a press watches the match, not the visitor's own match: "Your match" calls them to that one
            onWatch={
              platform.mode === "platform" && watchable(homeFeatured.match) && homeFeatured.match.id !== matchPanel?.match?.id
                ? () =>
                    watchLive(homeBarEvent.slug, homeFeatured.match.id, t("tour.watch.sub", { event: homeBarEvent.name, a: homeFeatured.match.a?.name ?? "?", b: homeFeatured.match.b?.name ?? "?" }))
                : null
            }
          />
        )}
        {((matchHomeProps && !matchOverStage && !matchTake) || noticeEl) && !stageOpen && (
          // a tournament match: the duel's corner, before any duel; the organiser's notice under it
          <div className="rewards-duel-home is-match" id="match-home-slot">
            {matchHomeProps && floatingMatch(quietLine(matchHomeProps))}
            {noticeEl}
          </div>
        )}
        {homeWinners && (
          // the winners of an event that just ended: the "Your match" corner
          <div className="rewards-duel-home is-match is-winners" id="winners-home-slot">
            <WinnersPanel
              w={homeWinners}
              // the final's recording (recordId) has no player on the page yet: the final's tab
              onWatch={() => openTourView({ kind: "event", slug: homeWinners.slug, tab: homeWinners.finalTab })}
              onBracket={() => openTourView({ kind: "event", slug: homeWinners.slug, tab: homeWinners.bracketTab })}
              onClose={winnersState.close}
            />
          </div>
        )}
        {homeDuel && !duelOverStage && !matchAtHome && (
          // a friend's challenge, or mine to one, on the home screen: the lower left, clear of the
          // sheets at the right edge; its acts take the focus here (no game holds the keys)
          <div className="rewards-duel-home" id="duel-home-slot">
            {homeDuel}
          </div>
        )}
        {appOffer && !mode && !inGame && (
          // an invite link in a desktop computer's browser: the app or the browser, at the duel panel's corner
          <div className="rewards-duel-home" id="app-choice-slot">
            <AppChoice link={appOffer} download={desktopDownloadUrl()} onBrowser={() => playInBrowser(false)} onAlways={() => playInBrowser(true)} />
          </div>
        )}
        {homeHint && !cookieBanner && !loading && !mode && !inGame && <HomeScreenHint onClose={() => setHomeHint(false)} />}

        {DISCORD && !loading && !mode && !inGame && discord.participants.length > 1 && (
          <DiscordTogether names={discord.participants.filter((p) => p.id !== discord.self).map((p) => p.name)} />
        )}
        {EMBED && !DISCORD && !(CLIP_EMBED && sharedClip) && (
          <EmbedPlay
            ready={!loading}
            waiting={playNow}
            note={note}
            href={fullPageLink()}
            onPlay={() => {
              fullscreenOnPlay();
              if (loading || !serversLoaded) setPlayNow(true);
              else select("quick");
            }}
          />
        )}
        {EMBED && fullscreenOffered() && !inGame && !mode && !profile && !authUp && !sheetUp && <FullscreenCell />}
      </main>

      <Stage
        mode={shown}
        open={stageOpen}
        box={box}
        sub={sub}
        session={session}
        resource={resource}
        finding={finding}
        ban={ban}
        keys={stageKeys}
        loggingIn={joinHold}
        servers={discordJoinable(withoutLeft(boardList ?? servers, leftRoom.current, Date.now()))}
        serversLoaded={serversLoaded}
        serversOk={boardList ? true : serversOk}
        serversAt={serversAt}
        friends={friendsList}
        browserRef={browserRef}
        connectLink={mode === "browser" ? connectLink : null}
        onConnectLink={clearConnectLink}
        directGateway={platform.mode === "platform" && platform.config.features.directConnect === true}
        boardsRef={boardsRef}
        gamesRef={gamesRef}
        gamesShared={sharedReplay}
        gamesClip={sharedClip}
        gamesMatch={sharedMatch}
        onGamesMatch={matchPlays}
        onGamesMatchLeft={ownAddress}
        onGamesLeave={leaveShared}
        onGamesSettings={() => {
          setSettingsStart("replays");
          openSettings();
        }}
        onGamesSignIn={() => openProfile()}
        youColor={aa ? playerColor(aa) : null}
        boardsStart={lastBoard}
        onBoardsBoard={keepBoard}
        toursRef={toursRef}
        tourSource={pageTourSource}
        tourTop={matchInTours && matchHomeProps ? <YourMatch {...matchHomeProps} inline /> : null}
        tourStart={tourStart}
        tourPlayer={{
          name: player.name,
          guest: platform.mode !== "platform" || !platform.user || platform.user.isGuest,
          providers: platform.mode === "platform" ? platform.config.providers ?? [] : [],
          onSignInWith: (provider) => {
            signInReturns.current = true;
            if (!provider || !onDesktop()) openProfile("signin");
            // in the press itself: a popup opens only there
            if (provider && !onDesktop()) profileRef.current?.signInWith(provider);
            else if (provider) {
              // the desktop client signs in in the player's browser; home shows its wait
              openProfile();
              window.setTimeout(() => profileRef.current?.signInWith(provider), 80);
            }
          },
          organizer: platform.mode === "platform" && !!platform.user && !platform.user.isGuest && platform.user.canOrganise === true
        }}
        onTourGo={(m) => {
          setTourLink(null);
          collapse();
          setQuickNext(m);
        }}
        onToursBack={() => {
          setTourLink(null);
          collapse();
        }}
        onTourSave={() => openProfile("signup")}
        onTourSignIn={() => openProfile("signin")}
        onTourView={(v) => syncTourPath(v)}
        onTourWatch={watchLive}
        tourEngine={reelHeld ? null : tourEngine}
        tourGraphics={tourGraphics}
        onSaveProgress={() => {
          claimOpened("leaderboard");
          openProfile("signup");
        }}
        onQuickPlay={(board) => {
          collapse();
          setQuickNext(modeForBoard(board));
        }}
        onRefreshServers={refreshServers}
        onJoinServer={joinServer}
        onBack={collapse}
        onCopyDuel={async () => {
          if (finding?.phase !== "duel") return false;
          const link = finding.link;
          const ok = await copyText(link);
          if (ok) setFinding((f) => (f?.phase === "duel" && f.link === link ? { ...f, copied: true } : f));
          return ok;
        }}
        onShareDuel={() => {
          // the system's share sheet, as the in-game INVITE
          if (finding?.phase !== "duel" || typeof navigator.share !== "function") return;
          navigator.share({ title: "Retrocycles", text: t("connect.duel.shareText"), url: finding.link }).catch(() => {});
        }}
        onPlayWhileWaiting={() => {
          // the link stays open (its arrival comes over the game); a Quick Play from the bare menu
          if (finding?.phase !== "duel") return;
          keepLinkOpen(finding.code);
          setOpenInvite({ code: finding.code, link: finding.link, until: finding.until });
          collapse();
          setPendingJoin({ quick: true });
        }}
      />
      {matchTake && matchHomeProps && <MatchReady {...quietLine(matchHomeProps)} onNotNow={() => foldMatch(true)} />}
      {((matchOverStage && matchHomeProps && !matchTake) || (noticeOverStage && noticeEl)) && (
        <div className="rewards-duel-home is-match is-over-stage" id="match-stage-slot">
          {matchOverStage && matchHomeProps && floatingMatch(quietLine(matchHomeProps))}
          {noticeOverStage && noticeEl}
        </div>
      )}
      {duelOverStage && !matchAtHome && (
        <div className="rewards-duel-home is-over-stage" id="duel-stage-slot">
          {homeDuel}
        </div>
      )}

      {joinFail && !inGame && (
        <JoinFailed
          text={joinFail.text}
          newer={joinFail.newer}
          onAgain={() => {
            const target = joinFail.target;
            setJoinFail(null);
            if (mode) collapse();
            setPendingJoin(target);
          }}
          onReload={() => {
            // the match's event page in the new build: WATCH and GO TO MATCH are there
            const slug = "watch" in joinFail.target ? joinFail.target.watch.slug : joinFail.target.match.slug;
            if (!EMBED && !DISCORD) history.replaceState(null, "", pageRoot() + "tournaments/" + slug);
            location.reload();
          }}
          onClose={() => setJoinFail(null)}
        />
      )}
      {isDesktop() && !inGame && tooOld && <DesktopTooOldNotice rejoin={tooOldRejoin.current} onClose={() => setTooOld(false)} />}
      {/* one notice at a time: the room's demand wins over "Retrocycles 0.9.0 is ready" */}
      {isDesktop() && !inGame && !tooOld && !settingsUp && !friendsUp && !profile && <DesktopUpdateNotice />}
      {isDesktop() && !inGame && !settingsUp && !friendsUp && !profile && <DesktopCrashNotice />}
      {DESKTOP_RETURN && <DesktopReturn ret={DESKTOP_RETURN} platform={platform} />}
      {isDesktop() && quitAsk && !inGame && !mode && !settingsUp && !friendsUp && !profile && <QuitAsk onCancel={closeQuitAsk} />}
      {staffNotice.notice && !inGame && !loading && <StaffNoticeView notice={staffNotice.notice} onConfirm={staffNotice.confirm} />}
      {DESKTOP_DEVICE_PAGE && <DesktopDevice platform={platform} />}

      <Profile
        ref={profileRef}
        shown={profileShown}
        open={profileOpen}
        platform={platform}
        inGame={inGame && !profile}
        name={player.name}
        rawName={player.raw}
        onName={player.setName}
        onTypedName={player.askName}
        nameRefused={player.refused}
        intent={accountLink}
        onIntentTaken={() => setAccountLink(null)}
        startView={profileStart}
        onSignedIn={() => signInReturns.current && closeProfile()}
        onWantOpen={() => openProfile()}
        onClose={closeProfile}
        colour={plateColour}
        communityLogin={{ value: settingsStore.page(COMMUNITY_LOGIN_KEY), set: (v) => settingsStore.setPage(COMMUNITY_LOGIN_KEY, v) }}
      />

      <Friends
        ref={friendsRef}
        shown={friendsShown}
        open={friendsOpen}
        platform={platform}
        onChat={openChat}
        me={player.name}
        onJoin={joinFriend}
        duel={friendDuel}
        onSignUp={() => {
          setFriendsOpen(false);
          setFriendsUp(false);
          claimOpened("chip");
          window.setTimeout(() => openProfile("signup"), 0);
        }}
        onClose={closeFriends}
      />

      {friendsLive && (
        <ChatDock
          ref={dockRef}
          platform={platform}
          friends={dockFriends}
          hidden={inGame || loading || (!!mode && !serversPage)}
          beside={friendsUp || profile || settingsUp}
          onJoin={(f) => joinFriend(f, false)}
        />
      )}

      <SettingsSheet
        ref={settingsRef}
        shown={settingsShown}
        open={settingsOpen}
        inGame={inGame}
        store={settingsStore}
        name={player.raw}
        onName={player.askName}
        nameRefused={player.refused}
        onColour={() => aa && document.documentElement.style.setProperty("--player", playerColor(aa))}
        audio={client.audio}
        onAudio={() => aa?.unlockAudio()}
        startTab={settingsStart}
        onTab={setSettingsTab}
        onPreview={setSettingsPreview}
        onAccount={() => {
          closeSettings();
          if (!inGame) window.setTimeout(() => openProfile(platform.mode === "platform" && platform.user && !platform.user.isGuest ? "account" : undefined), 0);
        }}
        onRecentGames={() => {
          closeSettings();
          if (mode === "games") return;
          if (setRecentGames(true) >= 0) setModesVersion((v) => v + 1);
          if (mode) collapse();
          window.setTimeout(() => selectNow("games"), mode ? 400 : 0);
        }}
        onPrivacy={() => {
          closeSettings();
          if (!inGame) window.setTimeout(() => (friendsLive ? openFriends() : openProfile()), 0);
        }}
        communityIds={communityLogin ? { account: communityLogin, linked: (linkedIds ?? []).map((l) => l.gid), choice: communityChoice() } : null}
        onForgetLogins={aa?.forgetLogins ? () => aa.forgetLogins?.() ?? false : undefined}
        onBugReport={() => openBugReport("settings")}
        onClose={() => closeSettings(inGame)}
      />
      {bugOpen && (
        <BugReport
          aa={aa}
          canvas={canvas}
          place={{ room: roomFrom?.entry.serverId ?? null, server: roomFrom ? serverOf(roomFrom.url) : state?.url ? serverOf(state.url) : null }}
          draft={bugDraft}
          onDraft={setBugDraft}
          onClose={() => {
            record("note", "bug report panel closed");
            setBugOpen(false);
          }}
        />
      )}

      {inGame && (
        <GameFrame
          ref={menuRef}
          local={session === "local"}
          serverName={sessionName}
          menuOpen={menuOpen}
          players={players.length ? players : state?.players ?? []}
          canReport={canReport}
          level={myLevel}
          invite={menuInvite}
          onInvite={DISCORD && session === "playing" && !privateCode ? () => void discordInvite(gameCode) : null}
          onLeave={leaveGame}
          // a tournament match watched (WATCH LIVE): its event page, one step away (the game is left; the page opens on the event)
          onEventPage={menuEventPage}
          // the clip viewer over the game: the desktop client that has it, the player with no live cycle
          onClips={
            hostHasClipViewer() && clipsOffered(players.length ? players : state?.players ?? [])
              ? () => {
                  setMenuOpen(false);
                  hostOpenClips();
                }
              : null
          }
          fullGame={EMBED ? fullPageLink("embed-menu") : null}
          onFullGame={leaveForFullGame}
          onCloseMenu={() => {
            screenWhy("game: game menu closed (Esc or RESUME)");
            setMenuOpen(false);
          }}
          onBackOut={() => {
            const to = menuBackTo.current;
            setMenuOpen(false);
            if (to) hostMenuBack(to.act, to.id);
          }}
          onSettings={openSettings}
          onBugReport={EMBED ? null : () => openBugReport("game menu")}
          onReport={report}
          social={cardSocial}
          friends={
            friendsAccount(platform)
              ? { list: friendsList, refresh: () => void refreshFriends().catch(() => {}), onJoin: joinFriend }
              : null
          }
          duel={menuDuel}
          moveAsk={
            askLine?.kind === "ask"
              ? { name: askLine.name, address: askLine.address, onMove: () => answerAsk(true), onStay: () => answerAsk(false) }
              : askLine?.kind === "invite"
                ? { name: "", address: "", say: askLine.text, foot: askLine.foot, go: askLine.go, onMove: () => answerAsk(true), onStay: () => answerAsk(false) }
                : null
          }
          teams={teamChoice}
          teamSwitch={teamSwitch}
          roomTeams={teamList}
          lineup={lineupShown}
          onLineupMove={(command) => !!aa && aa.chat(command)}
        >
          {pageMeters && aa && playingNow && !menuOpen && !profile && !authUp && !sheetUp && <CycleHud aa={aa} brakes={hudBrakes} players={playersNow} touch={touch} />}
          {gameFeed && aa && !menuOpen && !profile && !authUp && !sheetUp && <GameFeed aa={aa} chat={chat.store} mutes={chat.mutes} mutedIds={mutedIds} players={playersNow} compact={compact} touch={touch} />}
          {aa && playingNow && !menuOpen && !profile && !authUp && !sheetUp && <RespawnCountdown aa={aa} />}
          {clipNote && inGame && !menuOpen && <ClipNote key={clipNote.key} say={clipNote.say} clipKey={clipKey()} seconds={clipBefore()} />}
          {aa && boardsLive && real === "playing" && !!roomServerId && !menuOpen && !profile && !authUp && !sheetUp && <DeathNote aa={aa} board={placesBoard} sort={placesSort} />}

          {scoresUp && tourModel && boardWant && (
            <TourScoreboard
              model={tourModel}
              view={boardWant.view}
              tally={tally}
              roomName={stripColors(sessionName)}
            />
          )}
          {/* the spectators' score bug; the Tab window, which says the same, takes its place while up */}
          {tourModel && boardWant?.view === "spectator" && inGame && !scoresUp && !menuOpen && !profile && !authUp && !sheetUp && <TourScoreBug model={tourModel} />}
          {scoresUp && !tourModel && (
            <Scoreboard
              tab={scoreTab}
              onTab={setScoreTab}
              players={players.length ? players : state?.players ?? []}
              teams={scoreTeams}
              tally={tally}
              roomName={stripColors(sessionName)}
              unverified={foreignRoom}
              boards={scoreBoards}
              board={scoreBoardId}

              youColor={aa ? playerColor(aa) : null}
              onBoard={setScoreBoard}
              sort={scoreSort}
              onSort={(sort) => chooseSort(scoreBoardId, sort)}
              keyLabel={scoreKeyLabel}
              onSave={() => {
                claimOpened("leaderboard");
                openProfile("signup");
              }}
            />
          )}
          {DISCORD && playingNow && discord.layout !== "focused" && (
            // Discord shows the Activity small (picture in picture, the call grid): no steering there
            <p className="discord-small" id="discord-small" role="status">
              {t("home.discord.tapToReturn")}
            </p>
          )}
          {EMBED && aa && playingNow && !menuOpen && !profile && !authUp && !chatOpen && !sheetUp && (
            <FullGameCell aa={aa} href={fullPageLink("embed-dead")} onOpen={leaveForFullGame} />
          )}
          {EMBED && fullscreenOffered() && !touch && playingNow && !menuOpen && !profile && !authUp && !chatOpen && !sheetUp && <FullscreenCell />}
          {/* a mouse's way to the Esc menu, where the touch controls have their menu cell; not in the
              desktop client, where Esc is always at hand */}
          {/* not over Training's keys screen: the menu opened under it (the Esc key already waits for it, openMenu) */}
          {!touch && !isDesktop() && playingNow && !menuOpen && !profile && !authUp && !chatOpen && !sheetUp && !trainingUp && <MenuCell onOpen={() => setMenuOpen(true)} />}
          {touch && aa && playingNow && !menuOpen && !profile && !authUp && !chatOpen && !sheetUp && (
            <TouchControls aa={aa} layout={touchLayout} unread={chatUnread} onMenu={() => setMenuOpen(true)} onChat={() => chatRef.current?.open(null)}
              onTurn={() => noteFirstTurn.current("touch")} />
          )}
          {authUp && auth && (
            <AuthPrompt
              request={auth}
              asked={authAsked}
              serverName={sessionName}
              account={authAnswer === "ask" ? communityLogin : keptAnswer === "ask" ? auth.username : null}
              kept={authAnswer !== "ask" && keptAnswer === "ask"}
              rememberFirst={!!auth.canRemember && !ownRequest && (keptRefusedNow || chosenLinkedName() === auth.username.toLowerCase())}
              canRemember={!!auth.canRemember && !ownRequest}
              own={ownRequest && authAnswer !== "ask"}
              onAccount={() => (authAnswer === "ask" ? void answerWithAccount(auth) : answerKept(auth))}
              onAnswer={(user, password, remember) => {
                // a new kept password in place of a refused one: it is sent by itself again
                if (remember) keptRefused.current.delete(auth.username.toLowerCase());
                answerAuth(() => (auth.canRemember && !ownRequest && aa?.authRemember ? aa.authRemember(user, password, remember) : aa?.auth(user, password)));
              }}
              onCancel={() => {
                // NOT NOW to a linked ID's password the page asked for at a join to a server that lets anyone play
                if (!teamNeedsLogin && chosenLinkedName() === auth.username.toLowerCase()) openDeclined.current = true;
                answerAuth(() => aa?.authCancel());
              }}
            />
          )}
          {!profile && !menuOpen && !authUp && !summary && !offer && conductLine && <ConductLine />}
          {!profile && !menuOpen && !authUp && delayLine && <WatchDelayLine />}
          {!profile && !menuOpen && !authUp && !summary && !offer && !conductLine && !tourWatch && keysLine && (
            <KeysLine items={keysLine ?? (aa ? hintItems(aa) : HINT_ACTIONS.map((h) => ({ keys: ["?"], words: h.words })))} />
          )}
          {readyUp && !matchInGame && (
            <div className="rewards rewards-duel" id="ready-slot">
              <ReadyCheck state={readyState} touch={touchKeys} onReady={pressReady} />
            </div>
          )}
          {!profile && !menuOpen && matchInGame && (
            <div className="rewards rewards-duel" id="match-slot">
              <YourMatch {...matchProps(false)!} />
            </div>
          )}
          {!profile && !menuOpen && !duelLine && !matchInGame && askLine && (
            <div className="rewards rewards-duel" id="move-ask-slot">
              <MoveAsk line={askLine} onMove={() => answerAsk(true)} onStay={() => answerAsk(false)} />
            </div>
          )}
          {!profile && !menuOpen && !authUp && !duelLine && !matchInGame && !askLine && teamBarUp && teamChoice && (
            <div className="rewards rewards-duel" id="team-bar-slot">
              <TeamBar choice={teamChoice} />
            </div>
          )}
          {!profile && !menuOpen && duelLine && !matchInGame && (
            <div className="rewards rewards-duel" id="duel-slot">
              <DuelPanel
                line={duelLine}
                onAccept={() => (duelLine.kind === "arrived" ? void goArrival() : void acceptIncoming())}
                onDecline={() => (duelLine.kind === "arrived" ? notNowArrival() : declineIncoming())}
                onCancel={() => (duelLine.kind === "invite" ? cancelInvite() : void cancelChallenge())}
                onCopy={() => copyInvite()}
              />
            </div>
          )}
          {privateCode && real === "playing" && (
            // kept mounted while the menu or the Profile is up (hidden): its VS card and result are not replayed
            <div className="rewards rewards-duel-room" id="duel-room-slot" hidden={!!profile || menuOpen}>
              <DuelRoom
                key={privateCode}
                aa={aa}
                opponent={duelWith}
                players={playersNow}
                onQuickPlay={leaveToQuickPlay}
              />
            </div>
          )}
          {!profile && !menuOpen && !duelLine && !matchInGame && (xpLine || summary || offer) && (
            <div className="rewards" id="rewards">
              {xpLine && !summary && <XpLine line={xpLine} />}
              {offer && <OfferPanel
                  line={offer}
                  onAccept={() => rewards.acceptOffer()}
                  onDismiss={() => rewards.dismissOffer()}
                />}
              {summary && <MatchSummary
                  summary={summary}
                  board={summaryPlace}
                  onSave={(_from, trigger) => {
                    claimOpened("summary", trigger);
                    openProfile("signup");
                  }}
                  onClose={() => rewards.closeSummary()}
                  onHold={rewards.holdSummary}
                />}
            </div>
          )}
          {trainingUp && aa && session === "local" && <Training aa={aa} layout={touchLayout} onClose={() => setTrainingUp(false)} />}
        </GameFrame>
      )}

      {/* the chat overlay's own layer: over the game, and its Console over the home screen */}
      <div className="chatframe">
        <ChatOverlay
          ref={chatRef}
          chat={chat.store}
          mutes={chat.mutes}
          mutedIds={mutedIds}
          players={playersNow}
          tab={chatTab}
          inGame={inGame}
          settings={settings}
          restEvents={!feedUp}
          onlyWhenTyping={chatTypingOnly}
          compact={compact}
          touch={touchPrimary()}
          onTab={setChatTab}
          onSend={(text) => {
            noteLogin(text);
            return chat.send(text);
          }}
          onRun={runConsole}
          onOpenChange={onChatOpen}
        />
      </div>
    </>
  );
}
