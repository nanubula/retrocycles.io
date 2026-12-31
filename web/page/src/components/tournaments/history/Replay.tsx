// The replay viewer, the broadcast view: a match of the archive
// played in the game's own renderer (web/wasm/API.md "Replays") over the whole screen, the page's layers
// on top of it and none beside it (styles/replay.css). The play is the picture; every layer can go (the
// Settings menu, H hides them all, the dock folds away when nothing moves and when the pointer leaves).
// - Layers: the score bar at the top center (the saved teams, never the record's "Team gold", their
//   points in the game and the games won as lit bars), the feed of kills, bases and plays at the top
//   right, the team lists on the two edges, the chat at the lower left (a ticker, C opens it), the dock
//   at the bottom: the matches of the series and their rounds, the round's timeline with its events
//   marked, the transport, the cameras.
// - A match is several round files, often in more than one recording: the reel (platform/history.ts
//   reelOf) plays them in order, each next round queued while one plays (replayLoad), and the round
//   strip jumps to any of them. Rounds an admin stopped (KILL_ALL, end "reset") are not in the reel:
//   they are not played, not shown and not counted. A recording's rounds and chat come in one file
//   (its pack, packUrl): every pack of the match is fetched when the viewer opens.
// - Each round's facts (its deaths with their killers, its bases and when they fell, the scores, the
//   cycles' paths) are read from its file without playing it (replayInfo, replay/model.ts), with the
//   plays tronstats found (cuts, holes, centers) when the pack has them: the feed, the timeline's marks,
//   the series score and the auto camera's plan (replay/director.ts) come from them. An older client
//   without replayInfo: the recording's console lines give the kills and bases instead.
// - Names: the archive's merged players by default (the pack's name links, else the roster name
//   without the clan tag), or as recorded (Settings); each in its cycle's colour in the team.
// - Cameras (1-6): AUTO goes to what is about to happen, FOLLOW is the game's own cameras on a cycle
//   (V the next, Z or X the next cycle, Shift+Z the one before), ORBIT circles a base or the center (O the next), FREE flies (W A S
//   D, E up, Q down, drag to look), WIDE circles the arena. The scripted ones need the client's
//   replayView; without it AUTO follows the cycle.
// - Glance (replay/glance.ts): the player's own glance keys look to the side or back as in a game while the game's
//   camera is on a cycle (FOLLOW, AUTO's chase shots, a clip's FOLLOW); in the scripted views they do nothing. The
//   viewer's own keys come first. The desktop client has no full screen button or F: its window is set in its settings.
// - Recent games plays a session recorded on this device here: `local` names it,
//   BACK goes to its list, and there is no share link, no series and no saved teams.
// - Clips: where the host gives `local.clip` (Replays: the player's games, pickup
//   matches), the clip key (F8 unless the player chose another) or the CLIP button opens the CLIP panel (replay/ClipPanel.tsx): the window on the
//   timeline (the last seconds up to now at first, as many as the clip key keeps; two handles, 1 to 60 s), the camera as it is now, a title, SAVE, then the link; the preview loops the
//   window while the panel is open, and a new round closes it. `local.play` is a clip's link: its
//   window loops with its camera, its title and maker over the play, WATCH THE REST OF THE ROUND. A
//   clip's file is its whole round. `local.draft` (the clip key in a game, platform/liveClips.ts): the CLIP panel opens on the round
//   with the window up to the press. DOWNLOAD VIDEO (both) records the game's canvas while the window plays once at
//   real time (platform/clipVideo.ts).
// - The viewer keeps the keyboard focus (data-aa-keys="page" on the whole screen), so the game reads
//   none of its own keys while a replay plays; a press on the play gives the focus back.
import { useCallback, useEffect, useMemo, useRef, useState, type CSSProperties, type PointerEvent as ReactPointerEvent } from "react";
import type { ReplayState, ReplayViewSpec } from "../../../aa/types";
import type { ChatLine, TeamRef, TournamentDetail } from "../../../platform/tournamentTypes";
import type { TourSource } from "../../../platform/tournaments";
import { tourErrorOf } from "../../../platform/tournaments";
import { PlatformError, getAuthNicknames } from "../../../platform/client";
import { nicksOfRound } from "../../../platform/nicknames";
import { platformState } from "../../../platform/session";
import { cycleColour, type ArenaTeam, type GraphicsSettings, type ReplayEngine } from "../../../platform/replay";
import { packName, type ReplayPack } from "../../../platform/replayPack";
import { chatUpTo, clockText, gameName, nameKey, nextPlayable, reelOf, speedStep, startItem, SPEEDS, type ReelItem } from "../../../platform/history";
import { replayLink } from "../../../platform/tournaments";
import { num, t, type PlainKey } from "../../../i18n";
import type { TourView } from "../../../platform/tournaments";
import { gameText, matchOf, useReplays } from "./MatchView";
import { roundWord } from "./Knockout";
import { PLAIN_COLOUR, archiveLook } from "./marks";
import { eventsOfChat, foldHoles, leadingTeams, withConsole, withKillPoints, eventsOfPack, factsOfInfo, liveScore, manyTeams, posAt, recordTeamColour, seriesOf, shownName, sideMap, sidesOf, teamColumns, teamTint, type RoundFacts, type Side, type Who } from "./replay/model";
import { GLIDE, ORBIT_SPIN, gameKind, pathBounds, planShots, shotAt, splitSpec, wideSpec, zoneBack, zoneOrbit, type Shot } from "./replay/director";
import { ChatBox, Feed, Glyph, Roster, ScoreBug, Settings, TeamRosters, TeamsBug, Timeline, type Look } from "./replay/parts";
import { loadPrefs, onPrefs, openingCam, savePrefs, type Cam, type Layer, type Prefs } from "./replay/prefs";
import { cannotBuild, escapeStep } from "./replay/pure";
import { ClipEmbed } from "../../ClipEmbed";

import { ClipCopy, ClipTitle, ClipVideo } from "./replay/ClipTools";
import { ClipPanel, type ClipSave, type ClipTeam, type VideoState } from "./replay/ClipPanel";
import { CLIP_CAMS, VIDEO_FPS, clipCameraOf, isOwnPov, clipTrack, defaultWindow, recordLead, draftWindow, fileStem, loopSeek, VIDEO_RES, type VideoChoice, type VideoRes, type ClipCam, type ClipCamera, type ClipMatch, type ClipOrigin, type ClipView, type ClipWindow, viewSetting } from "../../../platform/clipsModel";
import { stripColors } from "../../Colored";
import { NoVideoHere, VideoCancelled, canRenderVideo, recordCanvas, renderVideo, videoFormat, videoSupport as videoSupport_, type CanvasRecorder } from "../../../platform/clipVideo";
import { DesktopVideoCancelled, DesktopVideoFailed, cancelDesktopVideo, desktopVideo, renderDesktopVideo, saveDesktopVideo } from "../../../platform/desktopVideo";
import { clipLink, saveFile } from "../../../platform/clips";
import { comboLabel, isCombo } from "../../../platform/clipKey";
import { clipVideo, setOwnCamera, useClipPrefs } from "../../../platform/clipPrefs";
import { isDesktop } from "../../../aa/host/interface";
import { touchPrimary } from "../../../compact";
import { useHudStyle } from "../../../settings/hudStyle";
import { CycleHud } from "../../CycleHud";
import { Ask } from "../../QuitAsk";
import { clipCopied, linkCopied, replayWatched, watchKindOf } from "../../../platform/shareEvents";
import { keyLabel } from "../../../keys";
import { RoundPanel, RoundStrip } from "./replay/RoundBar";
import { cutGroup, matchStarts, type ReelGroup } from "./replay/rounds";
import { HeldGlances, glanceKeys, replayTakes } from "./replay/glance";
import { OwnViewCue } from "./replay/OwnViewCue";

export interface ReplayHandle {
  key(e: KeyboardEvent): boolean;
}

interface ReplayProps {
  e: TournamentDetail;
  matchId: string;
  rec: number; // the recording to start with; -1: the match's first game, in whichever recording holds it
  at?: { round: number; t: number; follow?: string }; // a shared moment: that round of recording rec, from t seconds (follow: FOLLOW on that player)
  source: TourSource;
  engine: ReplayEngine | null; // null: the client is not ready (or has no player)
  graphics?: GraphicsSettings | null; // the game's graphics settings (Settings: Graphics)
  go(v: TourView): void;
  onBack?(): void; // where BACK goes (the bracket it was opened from); else the match's page
  handle: { current: ReplayHandle | null };
  // Recent games: a session recorded on this device, not a match. Its title names it, BACK
  // calls back(), there is no share link and no series, and the score bar shows the record's two teams
  // (none in a round of more or fewer teams)
  local?: LocalReplay;
  clip?: ClipHost | null; // CLIP in a match's replay: the host saves clips of these rounds (tourClips.ts)
}

export interface LocalReplay {
  title: string;
  back(): void;
  shades?: boolean; // each team's cycles in shades of its colour (REPLAY_SHADES): records whose teammates share one
  match?: ClipMatch | null; // a tournament clip's teams: the two sides have their names, marks, colours and rosters
  clip?: ClipHost | null; // CLIP: the host saves clips of these rounds
  play?: ClipPlay | null; // a clip: its window loops with its camera
  self?: string | null; // the recording player's name (a device's session): the opening FOLLOW is on them
  // the clip card's player (with play; components/ClipEmbed.tsx): no layer of the viewer, the embed's own marks over
  // the play; out: the way to the clip on the whole page
  embed?: { out: string } | null;
  // a draft from the clip key in a game (Clips v2): the CLIP panel opens on its round's window up to the press
  draft?: { gameTime: number; seconds: number; self: string | null; onSaved(): void } | null;
  // a link's own retrocycles:// address (a clip's, a share's): one quiet link beside BACK opens it in the desktop
  // client (src/tron/gDesktopLink.h). Not in the desktop client itself, not on a touch device
  app?: string;
  // the share button's link to this moment (a pickup match's: /pickup/<id>?round=<n>&t=<s>); none: no share button.
  // round: the reel item's round
  link?: ((round: number, t: number) => string) | null;
  // a round's view file: the players' own views this viewer may see; null: none. Absent: no PLAYER'S VIEW
  views?: ((fileUrl: string) => Promise<ArrayBuffer | null>) | null;
}

// what the CLIP panel needs from the page around the viewer
export interface ClipHost {
  signedIn: boolean;
  signIn(): void;
  // the round a reel item's file is, as POST /v1/clips takes it; null: this round cannot be clipped
  origin(fileUrl: string): Promise<ClipOrigin | null>;
  // null: the platform has no clips (the panel then makes videos only)
  save: ((origin: ClipOrigin, w: ClipWindow, camera: ClipCamera, title: string) => Promise<{ link: string }>) | null;
}

// a clip as its link plays it
export interface ClipPlay {
  win: ClipWindow;
  camera: ClipCamera;
  title: string;
  by: string | null;
  token?: string; // the clip link's token: COPY LINK (replay/ClipTools.tsx)
  id?: string | null; // the clip's number, for its link's campaign (clips.ts clipLink); null: the platform did not say it
  noRest?: boolean; // the clip's whole round is gone: no WATCH THE REST OF THE ROUND
}

// VIEW (7): a player's own view, only offered where the round has a view this viewer may see
const CAMS: Cam[] = ["auto", "follow", "orbit", "free", "wide", "split", "view"];
const CRASH_EASE = 1.1; // seconds the auto camera takes to settle on a crash from the chase
const STAY_OUT = 2.5; // seconds a clip's player may be out before the rest of the round leaves them
const CRASH_LEAD = 0.1; // and how long before the death it starts (the game's camera jolts at a crash)
const CAM_KEY: Record<Cam, PlainKey> = {
  auto: "hist.rp.cam.auto",
  follow: "hist.rp.cam.follow",
  orbit: "hist.rp.cam.orbit",
  free: "hist.rp.cam.free",
  wide: "hist.rp.cam.wide",
  split: "hist.rp.cam.split",
  view: "hist.rp.cam.view"
};

const FRAME = 1 / 60; // a frame of the replay: the arrow keys step this far while paused

const KEYS_BASE: [string, PlainKey][] = [
  ["Space", "hist.rp.k.play"],
  ["←  →", "hist.rp.k.seek"],
  ["[  ]", "hist.rp.k.round"],
  [",  .", "hist.rp.k.step"],
  ["-  =", "hist.rp.k.speed"],
  ["Home  End", "hist.rp.k.ends"],
  ["1 2 3 4 5 6", "hist.rp.k.cams"],
  ["7", "hist.rp.k.view"],
  ["O", "hist.rp.k.orbit"],
  ["Z  X  Shift Z", "hist.rp.k.cycle"],
  ["V", "hist.rp.k.gameCam"],
  ["W A S D  E  Q", "hist.rp.k.fly"],
  ["H", "hist.rp.k.hide"],
  ["C", "hist.rp.k.chat"],
  ["B", "hist.rp.k.lists"],
  ["F", "hist.rp.k.full"],
  ["?", "hist.rp.k.keys"],
  ["Esc", "hist.rp.k.back"]
];

// the keys list with the player's glance keys after V and the clip key (its own setting) before F; the desktop client
// has no F (its window is its own setting)
function keysWith(clipKey: string | null, glance: string | null, desktop: boolean): [string, PlainKey][] {
  const out: [string, PlainKey][] = [];
  for (const row of KEYS_BASE) {
    if (row[1] === "hist.rp.k.full") {
      if (clipKey) out.push([comboLabel(clipKey), "hist.rp.k.clip"]);
      if (desktop) continue;
    }
    out.push(row);
    if (row[1] === "hist.rp.k.gameCam" && glance) out.push([glance, "hist.rp.k.glance"]);
  }
  return out;
}

// a round as the client plays it: its serial and start, and its length (a clip's file is its round cut short, with the same serial)
const roundKey = (s: ReplayState) => s.serial + ":" + s.unixTime + ":" + Math.round(s.length * 10);
const DOCK_REST = 2600; // ms without a move before the dock folds away
const FLY_KEYS = new Set(["w", "a", "s", "d", "q", "e", "shift"]);

function fullscreenNow(): boolean {
  return !!(document.fullscreenElement || (document as Document & { webkitFullscreenElement?: Element | null }).webkitFullscreenElement);
}

export function Replay({ e: event, matchId, rec, at, source, engine, graphics = null, go, onBack, handle, local, clip = null }: ReplayProps) {
  // the teams in the game's colours, not their own (archiveLook)
  const e = useMemo(() => archiveLook(event), [event]);
  const m = matchOf(e, matchId);
  const { index, failed } = useReplays(source, e.slug, matchId, true);
  // replay_watched once per watch: the viewer is keyed by it
  useEffect(() => replayWatched(watchKindOf(local)), []); // eslint-disable-line react-hooks/exhaustive-deps
  // the rounds an admin stopped are not part of the viewer's match
  const reel = useMemo(() => (index ? reelOf(index).filter((x) => x.end !== "reset") : []), [index]);
  const [cur, setCur] = useState<number | null>(null); // the reel item playing
  const [rs, setRs] = useState<ReplayState | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [note, setNote] = useState<string | null>(null); // the next round cannot play
  const [fetching, setFetching] = useState(false);
  const [chats, setChats] = useState<Record<number, ChatLine[] | "failed">>({});
  const [chatOpen, setChatOpen] = useState(false);
  const [drag, setDrag] = useState<number | null>(null); // the timeline's thumb while dragged (seconds)
  const [prefs, setPrefs] = useState<Prefs>(loadPrefs);
  const [clean, setClean] = useState(false); // H: every layer hidden
  const [menu, setMenu] = useState<"view" | "keys" | "rounds" | null>(null);
  const [awake, setAwake] = useState(true); // the dock is out
  const [full, setFull] = useState(fullscreenNow);
  const [shared, setShared] = useState<string | null>(null); // what the share button says, a moment
  // sumo, fortress or another game (its mode, else its server's name): the auto camera's sumo orbit, the opening camera
  const kind = gameKind(e.mode, e.name);
  const [cam, setCam] = useState<Cam>(() => openingCam(prefs, e.series !== "local", kind));
  // FOLLOW as the opening camera (openingCam): each round on the recording player, else the first cycle alive, until
  // the viewer chooses a camera or a cycle
  const openFollow = useRef(cam === "follow" && !prefs.camSet);
  const followPicked = useRef<string | null>(null); // the round the opening FOLLOW chose its cycle in
  const [orbitAt, setOrbitAt] = useState(0); // the orbit's target: the bases, then the center
  const [packInfo, setPackInfo] = useState<Record<number, Pick<ReplayPack, "sides" | "names" | "nicks" | "roundNicks">>>({});
  const [facts, setFacts] = useState<Map<number, RoundFacts>>(() => new Map());
  const want = useRef<number | null>(null); // a reel item asked for, until its round shows
  const queued = useRef<number | null>(null); // the reel item queued after the one playing
  const seekOnShow = useRef<{ i: number; t: number; pause?: boolean } | null>(null); // where a round asked for starts (a shared moment; below 0: from its end)
  const lastKey = useRef<string | null>(null);
  const refusal = useRef<string | null>(null); // the client's last refusal of a file (`replayLoad: ...`)
  const refusedKey = useRef<string | null>(null); // the round the client built but cannot play, once said
  const rootRef = useRef<HTMLDivElement>(null);
  // CLIP: the panel, its window, camera, title, the save and the video
  const host = local?.clip ?? clip;
  const play = local?.play ?? null;
  const [clipOpen, setClipOpen] = useState(false);
  const [clipWin, setClipWin] = useState<ClipWindow>({ from: 0, to: 12 });
  const [clipCamera, setClipCamera] = useState<ClipCamera>({ cam: "follow" });
  // PLAYER'S VIEW: the player whose own view the viewer chose (null: the cycle on camera, else the first with a view)
  const [viewOf, setViewOf] = useState<number | null>(null);
  const [clipTitle, setClipTitle] = useState("");
  const [clipSave, setClipSave] = useState<ClipSave>({ state: "draft" });
  const [clipOrigin, setClipOrigin] = useState<ClipOrigin | null | undefined>(undefined); // undefined: not known yet
  const [whole, setWhole] = useState(false); // a clip: the rest of its round plays, out of its window
  const [framed, setFramed] = useState(false); // a clip: its first picture is up
  const [inClip, setInClip] = useState(false); // and the round that plays is the clip's own
  const clipAt = useRef<{ i: number } | null>(null); // the clip's place in the reel
  const restAt = useRef<number | null>(null); // the clock the whole round of a clip is asked at, until it shows there
  const clipBack = useRef(false); // BACK TO THE CLIP from another round, until the clip's shows
  const [videoOpen, setVideoOpen] = useState(false); // a clip's DOWNLOAD VIDEO, its choices
  const [video, setVideo] = useState<VideoState>(null);
  const [videoChoice, setVideoChoice] = useState<VideoChoice>(clipVideo); // DOWNLOAD VIDEO's resolution and size limit (Settings: the first choice)
  const [videoSupport, setVideoSupport] = useState<Record<VideoRes, boolean> | null>(null);
  useEffect(() => {
    let gone = false;
    void videoSupport_().then((x) => !gone && setVideoSupport(x));
    return () => {
      gone = true;
    };
  }, []);
  // a resolution this browser cannot encode: the highest it can below it
  const videoNow: VideoChoice = videoSupport && !videoSupport[videoChoice.res] ? { ...videoChoice, res: [...VIDEO_RES].reverse().find((r) => videoSupport[r] && VIDEO_RES.indexOf(r) < VIDEO_RES.indexOf(videoChoice.res)) ?? VIDEO_RES.find((r) => videoSupport[r]) ?? videoChoice.res } : videoChoice;
  const clipRound = useRef<string | null>(null); // the round the panel opened on
  const clipPrefs = useClipPrefs();
  const clipKey: string | null = host ? clipPrefs.key : null; // the clip key (Settings; CLIP opens and closes)
  // "Use my own camera" (Settings, REPLAYS; the viewer's camera menu): the viewer's own camera settings, read again at
  // each render (the Settings sheet can change them over the replay); null while it is off or the client cannot
  const canOwnCam = !!engine?.cameraView && !!engine.ownView;
  // (the camera's mode too: START_CAM_1 alone changes no field of the view)
  const ownNow = clipPrefs.ownCam && canOwnCam ? engine!.ownView!() : null;
  const ownText = ownNow ? ownNow.mode + "|" + viewSetting(ownNow) : "";
  const ownView = useMemo<ClipView | null>(() => (ownText && engine?.ownView ? engine.ownView() : null), [ownText, engine]);
  const desktop = isDesktop();
  // the glance keys that glance here (the player's own, less the viewer's keys), read again when the keys list opens
  const glanceText = useMemo(() => {
    if (!engine?.glance || !engine.bindings) return null;
    const names = [...new Set(glanceKeys(engine.bindings(), desktop).map((k) => keyLabel(k.binding).toUpperCase()))];
    return names.length ? names.join("  ") : null;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, desktop, menu]);
  const keys = useMemo(() => keysWith(clipKey, glanceText, desktop), [clipKey, glanceText, desktop]);
  // BACK during a video stops the video first (the job would go on behind the closed viewer, the page's clock and the
  // canvas still taken over)
  const backTo = () => {
    cancelVideo();
    if (local) local.back();
    else if (onBack) onBack();
    else go({ kind: "match", slug: e.slug, matchId });
  };
  // Esc with nothing else open asks first (as the game's quit question, QuitAsk.tsx); Esc again or
  // STAY closes the question, LEAVE (or Enter on it) goes back. BACK leaves at once
  const [leaveAsk, setLeaveAsk] = useState(false);
  const stayHere = useCallback(() => {
    setLeaveAsk(false);
    rootRef.current?.focus({ preventScroll: true });
  }, []);
  const viewerGone = useRef(false);

  // the canvas takes the whole screen while the viewer is up
  useEffect(() => {
    document.body.classList.add("is-replay");
    return () => document.body.classList.remove("is-replay");
  }, []);

  // ---- the files ----

  // the packs of the match's recordings, each fetched once (the first need starts it); a pack that
  // fails leaves the round files
  const packs = useRef<Map<number, Promise<ReplayPack | null>>>(new Map());
  const packOf = useCallback(
    (r: number): Promise<ReplayPack | null> => {
      const url = index?.recordings[r]?.packUrl;
      if (!url) return Promise.resolve(null);
      let p = packs.current.get(r);
      if (!p) {
        // a pack that did not come is asked again next time (a clip's whole round after a network error)
        const asked: Promise<ReplayPack | null> = source.pack(url).catch(() => {
          if (packs.current.get(r) === asked) packs.current.delete(r);
          return null;
        });
        p = asked;
        packs.current.set(r, p);
        p.then((pack) => pack && setPackInfo((x) => ({ ...x, [r]: { sides: pack.sides, names: pack.names, nicks: pack.nicks, roundNicks: pack.roundNicks } })));
      }
      return p;
    },
    [index, source]
  );
  useEffect(() => {
    packs.current = new Map();
    index?.recordings.forEach((x, r) => !x.later && void packOf(r));
  }, [index, packOf]);

  // the round file of a reel item, as bytes: from its recording's pack, else its own file
  const fetchItem = useCallback(
    async (i: number): Promise<ArrayBuffer | null> => {
      const item = reel[i];
      if (!item?.fileUrl) return null;
      const pack = await packOf(item.rec);
      return pack?.rounds.get(packName(item.fileUrl)) ?? source.file(item.fileUrl);
    },
    [reel, source, packOf]
  );

  // a round of a later recording (a clip's whole round): read and queued only once it is asked for
  const isLater = useCallback((i: number) => !!index?.recordings[reel[i]?.rec ?? -1]?.later, [index, reel]);
  const laterOn = cur !== null && isLater(cur);
  // every round's facts, read from its file once the first round plays (replayInfo), with the pack's
  // tronstats plays of the round
  const started = cur !== null;
  useEffect(() => {
    if (!engine || !reel.length || !m || !started) return;
    let gone = false;
    void (async () => {
      const out = new Map<number, RoundFacts>();
      for (let i = 0; i < reel.length && !gone; i++) {
        const url = reel[i].fileUrl;
        if (!url || (isLater(i) && !laterOn)) continue;
        try {
          const bytes = await fetchItem(i);
          if (!bytes || gone) continue;
          const info = await engine.info(bytes);
          if (!info) {
            if (i === 0 || out.size === 0) break; // the client cannot read rounds: the chat stands in
            continue;
          }
          const pack = await packOf(reel[i].rec);
          const teamSides = sideMap(pack?.sides, info.teams, m.a, m.b);
          const f = factsOfInfo(info, teamSides);
          f.sumo = kind === "sumo";
          const plays = pack?.events?.[packName(url)];
          if (plays?.length) {
            f.plays = true;
            f.events = [...withKillPoints(f.events, plays, info, teamSides), ...eventsOfPack(plays, info, teamSides)].sort((p, q) => p.t - q.t);
          }
          out.set(i, f);
          if (out.size % 4 === 1) setFacts(new Map(out));
        } catch {
          // a round that does not read: no facts for it
        }
        await new Promise((r) => window.setTimeout(r, 0));
      }
      if (!gone) setFacts(new Map(out));
    })();
    return () => {
      gone = true;
    };
  }, [engine, reel, m, started, fetchItem, packOf, laterOn]);

  // queue the round after `i` (it plays when this one ends)
  const queueAfter = useCallback(
    (i: number) => {
      if (!engine) return;
      const n = nextPlayable(reel, i);
      if (n === null || queued.current === n || isLater(n)) return;
      queued.current = n;
      fetchItem(n).then(
        (bytes) => {
          if (bytes && queued.current === n && want.current === null && !engine.load(bytes)) {
            queued.current = null;
            setNote(t("hist.rv.nextCannotPlay"));
          }
        },
        () => {
          if (queued.current === n) queued.current = null;
        }
      );
    },
    [engine, reel, fetchItem]
  );

  // play reel item i: the first one starts the replay, a later one is queued and the clock runs to
  // the round's end, so the player moves on to it at once
  const firstAt = useRef(0); // where the first round starts: a clip's window, a shared moment
  const playItem = useCallback(
    async (i: number, still: () => boolean = () => true) => {
      if (!engine || !reel[i]?.fileUrl) return;
      want.current = i;
      queued.current = null;
      setError(null);
      setNote(null);
      setFetching(true);
      try {
        const bytes = await fetchItem(i);
        if (!bytes || want.current !== i || !still()) return;
        const live = engine.state();
        // the client refuses a replay while it is still starting up: the first round tries again for up to 30 s
        for (let tries = 0; ; tries++) {
          refusal.current = null;
          if (engine.load(bytes, firstAt.current)) break;
          const busy = !live && (refusal.current ?? "").includes("refused") && tries < 60;
          if (!busy) {
            want.current = null;
            setError(t("hist.rv.cannotPlay"));
            return;
          }
          await new Promise((r) => window.setTimeout(r, 500));
          if (want.current !== i || !still()) return;
        }
        setError(null);
        if (live) {
          engine.seek(live.length);
          engine.play();
        }
      } catch (err) {
        if (want.current === i) {
          want.current = null;
          setError(tourErrorOf(err) === "network" ? t("hist.rv.network") : t("hist.rv.fileFailed"));
        }
      } finally {
        setFetching(false);
      }
    },
    [engine, reel, fetchItem]
  );

  // start with the asked recording's first round of the match that has a file, unless a replay plays; a shared
  // moment: its round, from its time
  const atRound = at?.round ?? -1;
  const atTime = at?.t ?? 0;
  const playFrom = play?.win.from ?? null;
  useEffect(() => {
    if (!engine || !reel.length || engine.state()) return;
    const shared = atRound >= 0 ? reel.findIndex((x) => x.rec === rec && x.round === atRound && x.fileUrl) : -1;
    const first = shared >= 0 ? shared : startItem(reel, rec);
    if (first === null) return;
    seekOnShow.current = shared >= 0 && atTime > 0 ? { i: shared, t: atTime } : null;
    firstAt.current = playFrom ?? Math.max(0, shared >= 0 ? atTime : 0);
    let still = true;
    lastKey.current = null;
    void playItem(first, () => still);
    return () => {
      still = false;
    };
  }, [engine, reel, rec, atRound, atTime, playFrom, playItem]);

  useEffect(() => engine?.onError((text) => void (refusal.current = text)), [engine]);

  // the clock, ten times a second; a new round is the one asked for or the one queued
  useEffect(() => {
    if (!engine) return;
    const timer = window.setInterval(() => {
      const s = engine.state();
      setRs(s);
      if (!s) return;
      const k = roundKey(s);
      // a round the client cannot build stands still with the reason, once
      if (cannotBuild(s) && refusedKey.current !== k) {
        refusedKey.current = k;
        engine.pause();
        setError(t("hist.rv.cannotPlay"));
      }
      if (k === lastKey.current) return;
      lastKey.current = k;
      const now = want.current ?? queued.current;
      want.current = null;
      queued.current = null;
      if (now !== null) {
        setCur(now);
        queueAfter(now);
        // a shared moment's round shows: on to its time
        const seek = seekOnShow.current;
        if (seek && seek.i === now) {
          // below 0: from the round's end. The first round began there (load)
          const to = seek.t < 0 ? Math.max(0, s.length + seek.t) : Math.min(seek.t, s.length);
          if (seek.pause || s.time < to - 0.05 || s.time > to + 1) engine.seek(to);
          if (seek.pause) engine.pause();
        }
        seekOnShow.current = null;
      }
    }, 100);
    return () => window.clearInterval(timer);
  }, [engine, queueAfter]);

  // the viewer closed: the replay ends (App starts the attract scene again)
  useEffect(() => () => engine?.close(), [engine]);

  // ---- what plays ----

  const item: ReelItem | null = cur !== null ? reel[cur] ?? null : null;
  // the players' own views of the round that plays: asked of the host once per round file; the client keeps
  // them for that round (replayState().views lists the players)
  const viewsOf = local?.views ?? null;
  const viewsAsked = useRef(new Set<string>());
  const itemUrl = item?.fileUrl ?? null;
  useEffect(() => {
    if (!engine?.views || !viewsOf || !itemUrl || viewsAsked.current.has(itemUrl)) return;
    viewsAsked.current.add(itemUrl);
    void viewsOf(itemUrl).then(
      (bytes) => {
        if (bytes && bytes.byteLength) engine.views?.(bytes);
      },
      () => {}
    );
  }, [engine, viewsOf, itemUrl]);
  // PLAYER'S VIEW is offered while the round shown has a view this viewer may see
  const canOwnView = !!engine?.views && !!engine.canView && (rs?.views?.length ?? 0) > 0;

  // the window that loops: the CLIP panel's while it is open, else a clip link's (until the rest of its round)
  const loopWin: ClipWindow | null = clipOpen ? clipWin : play && !whole ? play.win : null;
  const videoJob = useRef<{ rec: CanvasRecorder | null; timer: number; speed: number; cancelled: boolean } | null>(null);
  const lastTime = useRef(0);
  useEffect(() => {
    if (!engine || !rs || rs.loading || !loopWin || drag !== null || videoJob.current) {
      if (rs) lastTime.current = rs.time;
      return;
    }
    // the clock left the window: a clip's link at once; the panel when the play ran past its end (a seek
    // outside it stays there, to look for another moment). A window to the round's end turns a little
    // before it, so the next round does not start
    const end = loopWin.to >= rs.length - 0.3 ? loopWin.to - 0.2 : loopWin.to;
    const ranPast = rs.playing && rs.time >= end && lastTime.current >= loopWin.from - 0.5 && lastTime.current <= end + 0.5;
    const to = play && !clipOpen ? loopSeek(rs.time, { from: loopWin.from, to: end }, rs.atEnd) : ranPast ? loopWin.from : null;
    lastTime.current = rs.time;
    if (to !== null) {
      engine.seek(to);
      lastTime.current = to;
      if (!rs.playing) engine.play();
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, rs, loopWin?.from, loopWin?.to, drag, !!play, clipOpen]);

  // share: the address of this round at this second; the system's share sheet on a touch screen, else the clipboard
  const sayTimer = useRef(0);
  const share = async () => {
    if (!item) return;
    const time = Math.floor(engine?.state()?.time ?? 0);
    // FOLLOW on a cycle: the link names its player, so it opens on the same camera
    const followed = cam === "follow" && rs ? rs.players.find((p) => p.id === (stay.current ?? rs.follow))?.name : undefined;
    const url = local?.link ? local.link(item.round, time) : replayLink(e.slug, matchId, item.rec, item.round, time, followed);
    const say = (text: string) => {
      setShared(text);
      window.clearTimeout(sayTimer.current);
      sayTimer.current = window.setTimeout(() => setShared(null), 2600);
    };
    if (navigator.share && window.matchMedia("(pointer: coarse)").matches) {
      try {
        await navigator.share({ url });
        linkCopied("moment");
      } catch {
        // closed without sharing
      }
      return;
    }
    try {
      await navigator.clipboard.writeText(url);
      linkCopied("moment");
      say(t("hist.rp.linkCopied", { time: clockText(time) }));
    } catch {
      say(t("hist.rp.linkFailed"));
    }
  };
  useEffect(() => () => window.clearTimeout(sayTimer.current), []);
  const recording = item && index ? index.recordings[item.rec] : null;
  useEffect(() => {
    // the lines come from the recording's pack when it carries them (a live event's recording has a pack and no chat
    // file of its own: its game lines give the kills' points, the bases and the round's win)
    if (!item || !recording || (!recording.chatUrl && !recording.packUrl) || chats[item.rec] !== undefined) return;
    const r = item.rec;
    const url = recording.chatUrl;
    packOf(r)
      .then((pack) => pack?.chat ?? (url ? source.chat(url) : []))
      .then(
        (lines) => setChats((x) => ({ ...x, [r]: lines })),
        () => setChats((x) => ({ ...x, [r]: "failed" }))
      );
  }, [item, recording, chats, source, packOf]);

  // the record's teams of this round as the match's sides
  const teamNamesKey = (rs?.teams ?? []).map((x) => x.id + "=" + x.name).join(";");
  // a local session's sides: the teams of its match (a tournament clip), else the record's two teams of the round,
  // by id (no match names them)
  const localMatch = local?.match ?? null;
  const localSides = useMemo(() => {
    if (!local) return null;
    if (localMatch) {
      const of = (side: Side): TeamRef => ({ id: "clip-" + side, name: localMatch[side].name, tag: localMatch[side].tag, colour: localMatch[side].colour });
      return { a: of("a"), b: of("b") };
    }
    const two = [...(rs?.teams ?? [])].sort((p, q) => p.id - q.id);
    const ref = (x: { id: number; name: string }): TeamRef => ({ id: "rec-" + x.id, name: x.name, tag: "", colour: PLAIN_COLOUR });
    return two.length === 2 ? { a: ref(two[0]), b: ref(two[1]) } : { a: null, b: null };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [local, localMatch, teamNamesKey]);
  const sideA = localSides ? localSides.a : m?.a;
  const sideB = localSides ? localSides.b : m?.b;
  const sideOf = useMemo(
    () => sideMap(item ? packInfo[item.rec]?.sides : undefined, rs?.teams ?? [], sideA, sideB),
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [teamNamesKey, item?.rec, packInfo, sideA, sideB]
  );
  // a team with no colour of its own takes its record team's colour in the game (the round file's,
  // else the word in its name: "Team gold")
  const factsColours = cur !== null ? facts.get(cur)?.colours : undefined;
  const gameColour = useMemo(() => {
    const out: Partial<Record<Side, string>> = {};
    for (const side of ["a", "b"] as Side[]) if (factsColours?.[side]) out[side] = factsColours[side] as string;
    for (const team of rs?.teams ?? []) {
      const side = sideOf.get(team.id);
      const colour = recordTeamColour(team.name);
      if (side && !out[side] && colour) out[side] = colour;
    }
    return out;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [sideOf, teamNamesKey, factsColours?.a, factsColours?.b]);
  const sides = useMemo(() => sidesOf(sideA, sideB, gameColour), [sideA, sideB, gameColour]);

  // the names the viewer shows: the players' tronstats nicknames, the merged players (the pack's links, the side's
  // roster), or as recorded
  const links = item ? packInfo[item.rec]?.names ?? null : null;
  // a device's recording pairs its players with their public logins: their nicknames from the platform (GET /v1/nicknames),
  // asked once for the logins of all the rounds read
  const [nickByAuth, setNickByAuth] = useState<ReadonlyMap<string, string>>(() => new Map());
  // (64 a call, as the platform takes them; a call that failed is asked again 30 s later)
  const askedAuths = useRef(new Set<string>());
  const [authsRetry, setAuthsRetry] = useState(0);
  const authsTimer = useRef(0);
  useEffect(() => () => window.clearTimeout(authsTimer.current), []);
  const authsKey = [...new Set([...facts.values()].flatMap((f) => f.auths?.map((a) => a.auth) ?? []))].sort().join("\n");
  useEffect(() => {
    const p = platformState();
    const fresh = authsKey ? authsKey.split("\n").filter((a) => !askedAuths.current.has(a)) : [];
    if (p.mode !== "platform" || !fresh.length) return;
    for (let i = 0; i < fresh.length; i += 64) {
      const part = fresh.slice(i, i + 64);
      for (const a of part) askedAuths.current.add(a);
      void getAuthNicknames(p.apiUrl, part)
        .then((list) => list.length && setNickByAuth((m) => new Map([...m, ...list.map((x) => [x.auth, x.nickname.trim()] as const).filter(([, n]) => n)])))
        .catch((err) => {
          console.info("recording nicknames not read: " + String(err));
          for (const a of part) askedAuths.current.delete(a);
          if (!authsTimer.current)
            authsTimer.current = window.setTimeout(() => {
              authsTimer.current = 0;
              setAuthsRetry((n) => n + 1);
            }, 30000);
        });
    }
  }, [authsKey, authsRetry]);
  const roundAuths = cur !== null ? facts.get(cur)?.auths : undefined;
  // the pack's nicknames of this round's players (a player replay's rounds can come from other servers), else the pack's own
  const roundNicks = item ? packInfo[item.rec]?.roundNicks : undefined;
  const packNicks = item ? (roundNicks && item.fileUrl ? roundNicks[packName(item.fileUrl)] ?? null : packInfo[item.rec]?.nicks ?? null) : null;
  const nicks = useMemo(() => {
    const own = roundAuths ? nicksOfRound(roundAuths, nickByAuth) : {};
    return Object.keys(own).length ? { ...own, ...packNicks } : packNicks;
  }, [roundAuths, nickByAuth, packNicks]);
  const rosters = useMemo(() => {
    if (localMatch) return { a: localMatch.a.roster, b: localMatch.b.roster };
    const of = (id: string | undefined) => (id ? e.teams.find((x) => x.id === id)?.roster.map((r) => r.name) ?? [] : []);
    return { a: of(m?.a?.id), b: of(m?.b?.id) };
  }, [e.teams, m, localMatch]);
  const ownColour = useMemo(() => new Map((rs?.players ?? []).map((p) => [p.id, p.color] as const)), [rs?.players]);
  // with shades (pickup records): each player's shade as the engine draws their cycle, kept for the round (a player
  // who left keeps theirs in the feed and the marks)
  const shadeMemo = useRef<{ serial: number; map: Map<number, string> }>({ serial: -1, map: new Map() });
  const shadeOf = useMemo(() => {
    if (!local?.shades || !rs) return null;
    if (shadeMemo.current.serial !== rs.serial) shadeMemo.current = { serial: rs.serial, map: new Map() };
    const map = shadeMemo.current.map;
    for (const p of rs.players) if (p.shade?.length === 3 && !map.has(p.id)) map.set(p.id, "rgb(" + p.shade.join(",") + ")");
    return new Map(map);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [local?.shades, rs?.players, rs?.serial]);
  const nameFor = useCallback(
    (name: string, side: Side | null) => shownName(name, prefs.names, links, side ? rosters[side] : [...rosters.a, ...rosters.b], nicks),
    [prefs.names, links, rosters, nicks]
  );
  const colourFor = useCallback(
    (id: number | null, side: Side | null, fallback: string) => (id !== null && shadeOf?.get(id)) || (side ? teamTint(id !== null ? ownColour.get(id) : undefined, sides[side].colour) : fallback),
    [ownColour, sides, shadeOf]
  );
  const look: Look = useCallback((w: Who) => ({ name: nameFor(w.name, w.side), colour: colourFor(w.id, w.side, w.colour) }), [nameFor, colourFor]);

  // the arena's team names (banners in the stands), the match's names on the record's teams
  useEffect(() => {
    if (!engine || !rs) return;
    const list: ArenaTeam[] = [];
    if (prefs.layers.arena)
      for (const team of rs.teams) {
        const side = sideOf.get(team.id);
        const l = side ? sides[side] : null;
        if (l?.team) list.push({ record: team.name, name: l.name, colour: l.team.colour !== PLAIN_COLOUR ? l.team.colour : undefined });
      }
    engine.teams(list);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, sideOf, sides, prefs.layers.arena, teamNamesKey]);

  // the cycles' name tags: the names the page shows (merged by default), else the record's
  const playerNamesKey = (rs?.players ?? []).map((p) => p.id + "=" + p.team + "=" + p.name).join(";");
  useEffect(() => {
    if (!engine || !rs) return;
    const map: Record<string, string> = {};
    if (prefs.names === "merged")
      for (const p of rs.players) {
        const side = p.team !== null ? sideOf.get(p.team) ?? null : null;
        map[p.name] = nameFor(p.name, side);
      }
    engine.names(map);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, sideOf, nameFor, prefs.names, playerNamesKey]);

  // a pickup match's teammates in shades of their team's colour (the record gives them one colour), set before the
  // first round loads; close() puts it back
  useEffect(() => {
    engine?.shades(!!local?.shades);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine]);

  // the name labels over the cycles, the broadcast explosion, no sparks
  useEffect(() => {
    if (engine && rs && !rs.loading) engine.look({ namePx: !prefs.layers.tags ? -1 : prefs.gameNames ? 0 : prefs.namePx, followed: !prefs.hideFollowed });
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, prefs.layers.tags, prefs.namePx, prefs.gameNames, prefs.hideFollowed, !!rs, rs?.loading, rs?.serial]);

  // the HUD layer changed on the Settings sheet (REPLAYS) while the viewer is open: taken here too
  useEffect(
    () =>
      onPrefs(() => {
        const hud = loadPrefs().layers.hud;
        setPrefs((p) => (p.layers.hud === hud ? p : { ...p, layers: { ...p.layers, hud } }));
      }),
    []
  );

  // the game's HUD and console over the replay: off (the page's layers say it), the HUD back when asked
  // for; set once the replay runs and again on each new round. MODERN in the browser is the page's own (CycleHud, below)
  const pageHud = useHudStyle() === "modern" && !!engine?.meters;
  // the meters stand over the dock, whose rows differ (a phone has three, a match with one round has fewer): its height
  // without the shade above the timeline, for replay.css
  const dockRef = useRef<HTMLDivElement | null>(null);
  useEffect(() => {
    const dock = dockRef.current;
    if (!dock || typeof ResizeObserver === "undefined") return;
    const say = () => rootRef.current?.style.setProperty("--rp-dock-rows", dock.offsetHeight - (parseFloat(getComputedStyle(dock).paddingTop) || 0) + "px");
    const seen = new ResizeObserver(say);
    seen.observe(dock);
    return () => seen.disconnect();
  }, []);
  useEffect(() => {
    if (engine && rs && !rs.loading) engine.hud(prefs.layers.hud && !pageHud);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, prefs.layers.hud, pageHud, !!rs, rs?.loading, rs?.serial]);

  const chatState = item ? chats[item.rec] : undefined;
  const allLines = item && chatState && chatState !== "failed" ? chatState : null;
  const factsNow = cur !== null ? facts.get(cur) ?? null : null;
  // a round the recording player joined late: nothing moves before they came, so the bar and the play begin there
  const lead = useMemo(() => recordLead(factsNow?.paths), [factsNow]);
  const skipsLead = !!rs && !rs.loading && lead > 0 && rs.time < lead - 0.25 && drag === null;
  useEffect(() => {
    // the engine's clock now: a seek asked for since this state (a shared moment, the rest of a clip) is not undone
    const now = engine?.state()?.time ?? 0;
    if (skipsLead && !videoJob.current && now < lead - 0.25) engine?.seek(lead);
  }, [skipsLead, lead, engine]);
  const events = useMemo(() => {
    const chat = allLines && rs ? eventsOfChat(allLines, rs.serial, rs.start, rs.players, sideOf, rs.teams) : [];
    if (factsNow) return withConsole(factsNow.events, chat, factsNow.winner, item?.end === "cut" ? null : factsNow.length);
    return chat;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [factsNow, allLines, rs?.serial, rs?.start, sideOf, rs?.players.length, item?.end]);
  const shownEvents = useMemo(() => foldHoles(events), [events]);
  const lines = useMemo(() => {
    if (!allLines || !item || !rs) return [];
    const up = chatUpTo(allLines, item.n, rs.gameTime);
    return up.filter((l) => l.kind === "chat").slice(-300);
  }, [allLines, item, rs]);
  // a recorded visit to a server: its matches, once their points are read (rounds.ts matchStarts)
  const isLocal = !!local;
  const starts = isLocal ? matchStarts(reel.length, facts).join() : "";
  const games = useMemo(() => {
    const list = groupReel(reel);
    if (!isLocal) return list;
    const cuts = starts && list.length === 1 ? starts.split(",").map(Number) : [];
    return list.flatMap((g) => cutGroup({ ...g, label: t("recent.watch.rounds") }, cuts, (n) => t("hist.rp.match", { n })));
  }, [reel, isLocal, starts]);
  const barRef = useRef<HTMLDivElement>(null);
  const openRounds = useCallback((open: boolean) => setMenu((x) => (open ? "rounds" : x === "rounds" ? null : x)), []);
  const playRound = (index: number) => {
    openRounds(false);
    void playItem(index);
  };
  const series = m && !local ? seriesOf(m.bestOf, reel, facts, cur, rs) : null;
  const score = liveScore(rs, sideOf);
  const time = drag ?? rs?.time ?? 0;
  const length = rs?.length ?? 0;
  const loading = !rs || rs.loading || fetching;
  const endKnown = !!item?.end && item.end !== "cut";
  const partialHere = !!item?.partial || !!rs?.partial || (!endKnown && !!rs && rs.atEnd && !rs.ended);
  const groupNow = cur !== null ? games.find((g) => g.items.some((x) => x.index === cur)) ?? null : null;
  const roundNo = groupNow ? groupNow.items.findIndex((x) => x.index === cur) + 1 : 0;

  // ---- the cameras ----

  const canView = !!engine?.canView;
  const wide = useMemo(() => wideSpec({ bounds: factsNow?.bounds ?? null, sumo: factsNow?.sumo, zones: factsNow?.zones, length: factsNow?.length }), [factsNow?.bounds, factsNow?.sumo, factsNow?.zones, factsNow?.length]);
  // the Wide camera stays wide (only the auto and orbit cameras close in on a sumo round)
  const wideFixed = useMemo(() => wideSpec({ bounds: factsNow?.bounds ?? null }), [factsNow?.bounds]);
  // the orbit's targets: the bases (side a first), then the arena's center
  const orbitTargets = useMemo(() => {
    const zones = (factsNow?.zones ?? []).filter((z) => z.side).sort((p, q) => (p.side === q.side ? p.id - q.id : p.side === "a" ? -1 : 1));
    // a base: the auto camera's view of it from behind, going round it (the same view at
    // different angles); the old circle where the arena's middle is not known
    const area = factsNow?.bounds ?? pathBounds(factsNow?.paths);
    const middle: [number, number] | null = area ? [(area.x0 + area.x1) / 2, (area.y0 + area.y1) / 2] : null;
    const everyone = [...(factsNow?.sides?.keys() ?? [])].sort((p, q) => p - q);
    const dying = events.filter((e) => e.target?.id != null && (e.kind === "kill" || e.kind === "suicide" || e.kind === "teamkill" || e.kind === "death")).flatMap((e) => [e.target?.id as number, Math.round(e.t * 100) / 100]);
    const out: { label: string; spec: ReplayViewSpec }[] = zones.map((z) => {
      const back = zoneBack(z, middle, everyone, dying);
      return { label: t("hist.rp.orbitBase", { team: sides[z.side as Side].name }), spec: back ? ({ ...back, spin: ORBIT_SPIN } as ReplayViewSpec) : zoneOrbit(z.x, z.y, z.radius) };
    });
    // the bases only; the middle where there are none (sumo: the auto camera's orbit that closes in)
    const b = factsNow?.bounds;
    if (!out.length) out.push({ label: t("hist.rp.orbitCenter"), spec: factsNow?.sumo ? wide : b ? zoneOrbit((b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, 30) : { mode: "orbit", radius: 90, speed: 2 } });
    return out;
  }, [factsNow, sides, events, wide]);
  const plan = useMemo<Shot[]>(() => {
    if (!rs) return [];
    const f: RoundFacts = factsNow ?? { length: rs.length, start: rs.start, winner: null, score: { a: null, b: null }, events, zones: [], bounds: null, colours: { a: null, b: null } };
    return planShots(f);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [factsNow, events, rs?.serial, rs?.length]);
  // the dev server shows the auto camera's plan and the round's facts to the console (window.rpPlan, rpFacts)
  useEffect(() => {
    if (import.meta.env.DEV) Object.assign(window as unknown as Record<string, unknown>, { rpPlan: plan, rpFacts: factsNow });
  }, [plan]);
  const split = useMemo(() => splitSpec({ zones: factsNow?.zones ?? [], paths: factsNow?.paths, sides: factsNow?.sides }), [factsNow]);

  // where a cycle crashed and the way it was going: its path at its death (the round's events), null without them. At
  // a time: the last death it had by then (from CRASH_LEAD before it), else its first (a respawning cycle dies again)
  const crashSpot = useCallback(
    (id: number, time?: number): { t: number; x: number; y: number; dx: number; dy: number } | null => {
      const path = factsNow?.paths?.get(id);
      const deaths = events.filter((e) => e.target?.id === id && (e.kind === "kill" || e.kind === "teamkill" || e.kind === "suicide" || e.kind === "death"));
      const death = (time !== undefined ? [...deaths].reverse().find((e) => e.t - CRASH_LEAD <= time) : undefined) ?? deaths[0];
      const at = path && death ? posAt(path, death.t) : null;
      if (!path || !death || !at) return null;
      let k = 0;
      for (let i = 0; i + 5 < path.length && path[i] <= death.t; i += 6) k = i;
      const n = Math.hypot(path[k + 3], path[k + 4]) || 1;
      return { t: death.t, x: at[0], y: at[1], dx: path[k + 3] / n, dy: path[k + 4] / n };
    },
    [factsNow, events]
  );

  // a clip's camera, while the CLIP panel is open or a clip's link plays its window: it holds the camera alone (the
  // viewer's cameras, their keys and the cycle lists leave it: one camera for the whole clip)
  // A FOLLOW being made keeps the viewer's own camera settings while they use their own camera (clipMade)
  const clipMade = (c: ClipCamera): ClipCamera => (c.cam === "follow" && ownView ? { ...c, view: ownView } : c);
  const clipMadeNow = useMemo(() => clipMade(clipCamera), [clipCamera, ownView]); // eslint-disable-line react-hooks/exhaustive-deps
  const clipView: ClipCamera | null = clipOpen ? clipMadeNow : play && !whole ? play.camera : null;
  // the game's camera on a cycle: a clip's FOLLOW with its saved view (none: the replay's stock camera, as before), a
  // clip's other cameras the stock one; out of a clip the viewer's own while they use it. The view's mode is the game
  // camera the follow takes (custom where the viewer's client does not allow that one)
  const cycleView: ClipView | null = clipView ? (clipView.cam === "follow" ? clipView.view ?? null : null) : ownView;
  const cycleMode = cycleView?.mode ?? "custom";
  const cycleText = viewSetting(cycleView);
  useEffect(() => {
    engine?.cameraView?.(cycleView);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engine, cycleText]);
  // FOLLOW's cycle: the clip's record id, else the round's player of the clip's name
  const clipFollowId = useMemo(() => {
    if ((clipView?.cam !== "follow" && clipView?.cam !== "view") || !rs) return null;
    if (clipView.player !== undefined) return clipView.player;
    const named = clipView.name ? nameKey(clipView.name) : null;
    return named ? rs.players.find((p) => nameKey(p.name) === named)?.id ?? null : null;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [clipView?.cam, clipView?.player, clipView?.name, playerNamesKey]);
  // the free camera flies: the viewer's FREE, or a clip's FREE (a spot) being chosen in the CLIP panel
  const flying = clipView ? clipOpen && clipView.cam === "spot" : cam === "free";

  // the operator: puts the camera the mode wants on the play, and the auto plan's shot as the clock
  // reaches it (a glide between related shots, else a cut)
  const applied = useRef<{ key: string; t: number } | null>(null);
  const stay = useRef<number | null>(null); // the rest of a clip's round: its player still followed, until another camera is chosen
  const followMode = useRef<string | null>(null); // the game camera's mode followGame last put
  const orbitFrom = useRef<{ k: string; t: number } | null>(null); // the orbit camera's start: its round and base, the time
  const roundNow = rs ? roundKey(rs) : "";
  useEffect(() => {
    // while a video is drawn the camera is the one it began with (the seek to the window's start places it again)
    // and while a clip's whole round comes, under the cover (it shows its start a moment before the clock it is asked at)
    if (!engine || !rs || rs.loading || videoJob.current || restAt.current !== null) return;
    const last = applied.current;
    const jumped = !!last && Math.abs(rs.time - last.t) > 1.5;
    const put = (key: string, spec: ReplayViewSpec, blend: number) => {
      if (last?.key === key && !jumped) {
        applied.current = { key, t: rs.time };
        return;
      }
      applied.current = { key, t: rs.time };
      engine.view({ ...spec, blend: jumped || !last ? 0 : blend } as ReplayViewSpec);
    };
    // the camera stays on a crash (from CRASH_LEAD before it) until the next shot: played on, it eases (CRASH_EASE) from
    // where the engine has it now to a little back from and over the eye last read, turning onto the crash; no jump back
    // to a stale eye, no snap of the view; reached by a seek: behind the crash, along the cycle's last heading
    const holdCrash = (key: string, crash: { x: number; y: number; dx: number; dy: number }) => {
      if (last?.key !== key + ":crash" || jumped) {
        const playedOn = last?.key === key && !jumped && rs.eye;
        let eye: [number, number, number] = [crash.x - crash.dx * 22, crash.y - crash.dy * 22, 12];
        if (playedOn && rs.eye) {
          const [ex, ey, ez] = rs.eye;
          const away = Math.hypot(ex - crash.x, ey - crash.y) || 1;
          eye = [ex + ((ex - crash.x) / away) * 4, ey + ((ey - crash.y) / away) * 4, ez + 3];
        }
        put(key + ":crash", { mode: "pose", eye, target: [crash.x, crash.y, 0.5] }, playedOn ? CRASH_EASE : 0);
      } else applied.current = { key: key + ":crash", t: rs.time };
    };
    // the game's camera on a cycle: the custom camera with the replay's one fixed place (eCamera.cpp, the same for
    // every viewer), or the view cycleView says (REPLAY_CAMERA_VIEW) in its mode. The mode is put again when the view
    // changes it, not each frame (V changes it, act.gameCam)
    const followGame = (key: string, id: number | null) => {
      if (last?.key !== key || jumped || followMode.current !== cycleMode || (id !== null && rs.follow !== id && rs.players.some((p) => p.id === id && p.alive))) {
        applied.current = { key, t: rs.time };
        followMode.current = cycleMode;
        if (canView) engine.view({ mode: "game" });
        if (id !== null) engine.follow(id);
        if (rs.camera !== cycleMode && !engine.camera(cycleMode) && rs.camera !== "custom") engine.camera("custom");
      } else applied.current = { key, t: rs.time };
    };
    // a player's own view: the game's camera as the player had it, where this round has the player's view
    // (state.views); a round without it follows the player with the game camera
    const ownGame = (key: string, id: number) => {
      if (!rs.views?.includes(id)) return followGame(key + ":follow", id);
      if (last?.key !== key || jumped) {
        applied.current = { key, t: rs.time };
        followMode.current = null;
        engine.follow(id);
        engine.view({ mode: "player", player: id });
      } else applied.current = { key, t: rs.time };
    };
    if (clipView?.cam === "view" && clipFollowId !== null) {
      // a clip's VIEW: the player's own view, held on the crash to the window's end as FOLLOW does
      const id = clipFollowId;
      const key = roundNow + ":clip-view:" + id;
      const crashed = canView ? crashSpot(id, rs.time) : null;
      const alive = rs.players.some((p) => p.id === id && p.alive);
      const crash = crashed && rs.time >= crashed.t - CRASH_LEAD && !(alive && rs.time > crashed.t + 0.5) ? crashed : null;
      if (crash) holdCrash(key, crash);
      else ownGame(key, id);
      return;
    }
    const stays = !clipView && cam === "follow" ? stay.current : null;
    if (stays !== null || (clipView?.cam === "follow" && clipFollowId !== null)) {
      // FOLLOW: the game's follow camera on the one cycle, from the window's start again at each loop; where the cycle
      // dies the camera holds on the crash to the window's end (the game's would go to another cycle), and a respawned
      // cycle is followed again
      const id = stays ?? clipFollowId;
      if (id === null) return;
      const key = roundNow + ":clip-follow:" + id;
      const crashed = canView ? crashSpot(id, rs.time) : null;
      const alive = rs.players.some((p) => p.id === id && p.alive);
      const crash = crashed && rs.time >= crashed.t - CRASH_LEAD && !(alive && rs.time > crashed.t + 0.5) ? crashed : null;
      // past the clip's end: a followed player who stays out leaves the play to the AUTO camera
      if (stays !== null && !alive && (!crash || rs.time > crash.t + STAY_OUT)) {
        stay.current = null;
        setCam("auto");
      } else if (crash) holdCrash(key, crash);
      else followGame(key, id);
      return;
    }
    if (clipView?.cam === "spot") {
      // FREE: being chosen, the free camera from where the view stands; a clip's link, its place
      if (canView && clipOpen) put("clip-fly", { mode: "fly" }, 0);
      else if (canView && clipView.eye && clipView.target) put("clip-spot", { mode: "pose", eye: clipView.eye, target: clipView.target, ...(clipView.fov ? { fov: clipView.fov } : {}) }, 0);
      return;
    }
    // a clip's AUTO (or FOLLOW with its player not in the round): the viewer's auto camera
    const mode: Cam = clipView ? "auto" : cam;
    if (mode !== "orbit") orbitFrom.current = null;
    if (mode === "auto") {
      const shot = shotAt(plan, rs.time);
      if (!shot) return;
      // a scripted view's spec is in its key: the round's facts may come after the shot began (a sumo zone's radius
      // track, the round opened on the arena-wide view until the camera was chosen again)
      const key = roundNow + ":" + shot.subject + ":" + shot.from + (shot.spec.mode !== "chase" ? ":" + JSON.stringify(shot.spec) : "");
      // a chase whose cycle has crashed: the camera stays where it is, on the crash, until the next shot (the
      // game's camera goes to another cycle a second after a death: a cut of a moment)
      // (reached by a seek, not by playing on from the chase: behind the crash, along the cycle's last heading). From
      // CRASH_LEAD before the death the round's events give: the game's camera jolts as its cycle stops
      const chased = canView && shot.spec.mode === "chase" && shot.player !== null ? crashSpot(shot.player) : null;
      const crash = chased && (rs.time >= chased.t - CRASH_LEAD || rs.players.some((p) => p.id === shot.player && !p.alive)) ? chased : null;
      if (crash) holdCrash(key, crash);
      // a cycle: the game's custom camera on it (as FOLLOW); the bases and the arena: the scripted views
      else if (canView && shot.spec.mode !== "chase") put(key, shot.spec, shot.glide ? shot.blend ?? GLIDE : 0);
      else followGame(key, shot.player);
    } else if (mode === "follow") {
      if (canView) put("follow", { mode: "game" }, 0);
      if (openFollow.current && followPicked.current !== roundNow) {
        const self = local?.self ?? local?.draft?.self ?? null;
        const alive = rs.players.filter((p) => p.alive).sort((p, q) => p.id - q.id);
        const own = self ? alive.find((p) => stripColors(p.name) === stripColors(self)) : undefined;
        const pick = own ?? alive[0];
        if (pick) {
          followPicked.current = roundNow;
          engine.follow(pick.id);
        }
      }
      // the view's mode once each time it changes ("Use my own camera" turned on or off); V changes it between
      if (followMode.current !== cycleMode) {
        followMode.current = cycleMode;
        if (rs.camera !== cycleMode && !engine.camera(cycleMode) && rs.camera !== "custom") engine.camera("custom");
      }
    } else if (mode === "orbit") {
      const target = orbitTargets[orbitAt % Math.max(1, orbitTargets.length)];
      // the turn goes with the round's clock from when the orbit began, one clock for both bases (their views
      // mirror each other, so a cut between them matches): a jump lands on that moment's angle
      const k = roundNow;
      if (orbitFrom.current?.k !== k) orbitFrom.current = { k, t: Math.round(rs.time * 100) / 100 };
      const spec = target && "spin" in target.spec && target.spec.spin ? ({ ...target.spec, spinAt: orbitFrom.current.t } as ReplayViewSpec) : target?.spec;
      if (target && spec && canView) put(roundNow + ":orbit:" + JSON.stringify(spec), spec, GLIDE);
    } else if (mode === "wide") {
      if (canView) put(roundNow + ":wide:" + JSON.stringify(wideFixed), wideFixed, GLIDE);
    } else if (mode === "split") {
      // the round's bases may come after the round: the key changes with the view, so it is put again
      if (canView) put(roundNow + ":split:" + JSON.stringify(split ?? wideFixed), split ?? wideFixed, 0);
    } else if (mode === "view") {
      // the chosen player while the round has their view, else the cycle on camera, else the first with a view
      const ids = rs.views ?? [];
      const id = viewOf !== null && (ids.includes(viewOf) || !ids.length) ? viewOf : rs.follow !== null && ids.includes(rs.follow) ? rs.follow : ids[0] ?? rs.follow;
      if (id !== null && id !== undefined) ownGame(roundNow + ":view:" + id, id);
    } else if (mode === "free") {
      if (canView) put("free", { mode: "fly" }, 0);
      else if (rs.camera !== "free" && last?.key !== "free-game") {
        applied.current = { key: "free-game", t: rs.time };
        engine.camera("free");
      }
    }
  }, [engine, rs, cam, plan, canView, orbitTargets, orbitAt, roundNow, wide, split, crashSpot, clipView, clipFollowId, clipOpen, cycleMode, viewOf]);

  // a shared moment that names a player: FOLLOW on them once their round is on, for the rest of that round (as a
  // clip's player is followed after its window); a name the round does not have leaves the camera as it was
  const followAsked = useRef(false);
  const atFollow = at?.follow;
  useEffect(() => {
    if (followAsked.current || !atFollow || !rs || rs.loading || !item || item.rec !== rec || item.round !== atRound) return;
    // the record's name, or the name the page shows for them (their tronstats nickname, else the merged roster name)
    const want = nameKey(atFollow);
    const shown = (p: { name: string; team: number | null }) => {
      const side = p.team !== null ? sideOf.get(p.team) ?? null : null;
      return shownName(p.name, "merged", links, side ? rosters[side] : [...rosters.a, ...rosters.b], nicks);
    };
    const id = (rs.players.find((p) => nameKey(p.name) === want) ?? rs.players.find((p) => nameKey(shown(p)) === want))?.id;
    if (id === undefined) return;
    followAsked.current = true;
    applied.current = null;
    stay.current = id;
    setCam("follow");
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [atFollow, rs, item, rec, atRound, sideOf, links, rosters, nicks]);

  const chooseCam = (c: Cam) => {
    openFollow.current = false;
    applied.current = null;
    stay.current = null;
    if (c === "orbit" && cam === "orbit") setOrbitAt((x) => x + 1);
    // PLAYER'S VIEW opens on the cycle on camera when it has a view
    if (c === "view" && cam !== "view") setViewOf(rs && rs.follow !== null && rs.views?.includes(rs.follow) ? rs.follow : null);
    setCam(c);
    if (c === "follow" && engine && rs) {
      engine.view({ mode: "game" });
      if (!engine.camera(cycleMode)) engine.camera("custom");
      followMode.current = cycleMode;
      if (rs.follow === null) engine.camera("next");
    }
  };

  // the free camera's keys, held; the drag on the play turns it
  const flyHeld = useRef(new Set<string>());
  const sendFly = useCallback(() => {
    const k = flyHeld.current;
    const axis = (p: string, n: string) => (k.has(p) ? 1 : 0) - (k.has(n) ? 1 : 0);
    engine?.fly({ move: [axis("w", "s"), axis("d", "a"), axis("e", "q")], fast: k.has("shift") });
  }, [engine]);
  useEffect(() => {
    const up = (ev: KeyboardEvent) => {
      const k = ev.key.toLowerCase();
      if (flyHeld.current.delete(k)) sendFly();
    };
    const blur = () => {
      if (!flyHeld.current.size) return;
      flyHeld.current.clear();
      sendFly();
    };
    window.addEventListener("keyup", up);
    window.addEventListener("blur", blur);
    return () => {
      window.removeEventListener("keyup", up);
      window.removeEventListener("blur", blur);
    };
  }, [sendFly]);
  useEffect(() => {
    if (!flying && flyHeld.current.size) {
      flyHeld.current.clear();
      sendFly();
    }
  }, [flying, sendFly]);
  // the glance keys held: a key up ends its glance, and so does the window losing the focus or the viewer closing
  const engineRef = useRef(engine);
  engineRef.current = engine;
  const glances = useRef<HeldGlances | null>(null);
  if (!glances.current) glances.current = new HeldGlances((way, down) => engineRef.current?.glance?.(way, down));
  useEffect(() => {
    const held = glances.current!;
    const up = (ev: KeyboardEvent) => {
      if (held.up(ev.code)) ev.preventDefault();
    };
    const blur = () => held.clear();
    window.addEventListener("keyup", up);
    window.addEventListener("blur", blur);
    return () => {
      window.removeEventListener("keyup", up);
      window.removeEventListener("blur", blur);
      held.clear();
    };
  }, []);
  const lookAt = useRef<{ x: number; y: number } | null>(null);
  const onStageDown = (ev: ReactPointerEvent<HTMLDivElement>) => {
    rootRef.current?.focus({ preventScroll: true });
    setMenu(null);
    if (!flying || !canView || ev.button !== 0) return;
    ev.currentTarget.setPointerCapture(ev.pointerId);
    lookAt.current = { x: ev.clientX, y: ev.clientY };
  };
  const onStageMove = (ev: ReactPointerEvent<HTMLDivElement>) => {
    if (!lookAt.current) return;
    const dx = ev.clientX - lookAt.current.x;
    const dy = ev.clientY - lookAt.current.y;
    lookAt.current = { x: ev.clientX, y: ev.clientY };
    if (dx || dy) engine?.fly({ look: [-dx * 0.0035, -dy * 0.0035] });
  };
  const onStageUp = () => void (lookAt.current = null);

  // ---- the acts ----

  const act = {
    toggle: () => (rs?.playing ? engine?.pause() : engine?.play()),
    seekBy: (d: number) => rs && engine?.seek(Math.max(lead, Math.min(rs.length, rs.time + d))),
    step: (d: number) => engine?.step(d),
    speed: (up: boolean) => engine?.speed(speedStep(rs?.speed ?? 1, up)),
    start: () => engine?.seek(lead),
    end: () => rs && engine?.seek(rs.length),
    round: (d: number, at?: number, pause = false) => {
      if (cur === null) return;
      for (let i = cur + d; i >= 0 && i < reel.length; i += d)
        if (reel[i].fileUrl) {
          seekOnShow.current = at !== undefined ? { i, t: at, pause } : null;
          void playItem(i);
          return;
        }
    },
    cycle: (d: number) => {
      if (clipView) return;
      if (cam === "view" && rs?.views?.length) {
        const ids = [...rs.views].sort((p, q) => p - q);
        const at = ids.indexOf(rs.ownView ?? -1);
        setViewOf(ids[at < 0 ? 0 : (at + (d > 0 ? 1 : -1) + ids.length) % ids.length]);
        return;
      }
      openFollow.current = false;
      if (cam !== "follow") chooseCam("follow");
      stay.current = null;
      engine?.camera(d > 0 ? "next" : "prev");
    },
    follow: (id: number) => {
      if (clipView) return;
      if (cam === "view" && rs?.views?.includes(id)) {
        setViewOf(id);
        return;
      }
      openFollow.current = false;
      if (cam !== "follow") chooseCam("follow");
      stay.current = null;
      engine?.follow(id);
    },
    gameCam: () => {
      if (clipView) return;
      if (cam !== "follow") chooseCam("follow");
      stay.current = null;
      engine?.camera("mode");
    }
  };
  const changePrefs = (next: Prefs) => {
    setPrefs(next);
    savePrefs(next);
  };
  const setLayer = (layer: Layer, on: boolean) =>
    setPrefs((p) => {
      const next = { ...p, layers: { ...p.layers, [layer]: on } };
      savePrefs(next);
      return next;
    });
  const toggleFull = () => {
    if (fullscreenNow()) void (document.exitFullscreen?.() ?? Promise.resolve()).catch(() => {});
    else void document.documentElement.requestFullscreen?.({ navigationUI: "hide" }).catch(() => {});
  };
  useEffect(() => {
    const on = () => setFull(fullscreenNow());
    document.addEventListener("fullscreenchange", on);
    return () => document.removeEventListener("fullscreenchange", on);
  }, []);

  // the dock folds away when nothing moves, playing or paused, and at once when the pointer leaves the view or the
  // window (as a video player does); it stays while Settings is open or the timeline is dragged
  const restTimer = useRef(0);
  const overDock = useRef(false);
  const wake = useCallback(() => {
    setAwake(true);
    window.clearTimeout(restTimer.current);
    restTimer.current = window.setTimeout(() => {
      if (!overDock.current) setAwake(false);
    }, DOCK_REST);
  }, []);
  const rest = useCallback(() => {
    window.clearTimeout(restTimer.current);
    overDock.current = false;
    setAwake(false);
  }, []);
  useEffect(() => {
    wake();
    const out = (ev: MouseEvent) => {
      if (!ev.relatedTarget) rest();
    };
    window.addEventListener("mouseout", out);
    return () => {
      window.clearTimeout(restTimer.current);
      window.removeEventListener("mouseout", out);
    };
  }, [wake, rest]);
  // ---- CLIP and the video ----

  // the cycle on camera: the auto plan's chase (scripted), else the game camera's
  const camPlayerNow = (): number | null =>
    !rs ? null : cam === "view" && (rs.ownView ?? -1) >= 0 ? rs.ownView ?? null : cam === "auto" && canView ? shotAt(plan, rs.time)?.player ?? null : cam === "auto" || cam === "follow" || cam === "view" ? rs.follow : null;
  const openClip = (at?: ClipWindow, follow?: number | null) => {
    if (!host || !engine || !rs || rs.loading || !item?.fileUrl) return;
    const w = at ?? defaultWindow(rs.time, rs.length, clipPrefs.before);
    setMenu(null);
    setVideoOpen(false);
    setClipWin(w);
    // FOLLOW the cycle on camera now, else the first player
    setClipCamera(followOf(follow ?? camPlayerNow() ?? playersInOrder(rs)[0]?.id ?? null));
    setClipSave({ state: "draft" });
    setClipOrigin(undefined);
    setVideo(null);
    clipRound.current = roundKey(rs);
    setClipOpen(true);
    host.origin(item.fileUrl).then(setClipOrigin, () => setClipOrigin(null));
    // the preview: the window from its start
    engine.seek(w.from);
    lastTime.current = w.from;
    engine.play();
  };
  // the viewer closed by any way (a route, the game): a video being made stops
  useEffect(() => {
    viewerGone.current = false; // (a development double mount runs the cleanup once first)
    return () => {
      viewerGone.current = true;
      cancelVideo();
    };
  },
    // eslint-disable-next-line react-hooks/exhaustive-deps
    []
  );
  const cancelVideo = () => {
    const job = videoJob.current;
    if (!job) return;
    job.cancelled = true;
    job.rec?.cancel();
    if (desktopVideo()) cancelDesktopVideo();
    setVideo(null);
  };
  const closeClip = () => {
    cancelVideo();
    setClipOpen(false);
  };
  // a new round closes the panel: its window was of the round before
  const roundShown = rs ? roundKey(rs) : null;
  useEffect(() => {
    if (clipOpen && roundShown && clipRound.current && roundShown !== clipRound.current) closeClip();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [roundShown, clipOpen]);
  const fromStart = (w: ClipWindow) => {
    engine?.seek(w.from);
    lastTime.current = w.from;
    engine?.play();
  };
  // FOLLOW with its cycle (the record id and the name, for a round where the id is not known)
  const followOf = (id: number | null): ClipCamera => {
    const p = id !== null ? rs?.players.find((x) => x.id === id) : undefined;
    return p ? clipCameraOf("follow", { player: p.id, name: stripColors(p.name) }) : { cam: "auto" };
  };
  const lastFollow = useRef<number | null>(null); // FOLLOW's cycle, kept while another camera is chosen
  if (clipCamera.cam === "follow" && clipCamera.player !== undefined) lastFollow.current = clipCamera.player;
  // VIEW with its player: one whose view this round has (the cycle on camera, else the first)
  const viewCamOf = (id: number | null): ClipCamera => {
    const ids = rs?.views ?? [];
    const pick = id !== null && ids.includes(id) ? id : ids[0] ?? null;
    const p = pick !== null ? rs?.players.find((x) => x.id === pick) : undefined;
    return p ? clipCameraOf("view", { player: p.id, name: stripColors(p.name) }) : followOf(id);
  };
  const chooseClipCam = (c: ClipCam) => {
    if (c === clipCamera.cam) return;
    if (c === "follow") setClipCamera(followOf(lastFollow.current ?? camPlayerNow() ?? (rs ? playersInOrder(rs)[0]?.id ?? null : null)));
    else if (c === "view") setClipCamera(viewCamOf(clipFollowId ?? camPlayerNow()));
    else setClipCamera({ cam: c });
  };
  // the camera as it is saved: a SPOT is where the free camera stands now and the point it looks at
  const clipCameraNow = (): ClipCamera => {
    if (clipCamera.cam !== "spot") return clipMade(clipCamera);
    const s = engine?.state();
    return clipCameraOf("spot", { eye: s?.eye, target: s?.look });
  };
  const saveClip = async () => {
    if (!host || !host.save || !host.signedIn || clipSave.state === "saving") return;
    setClipSave({ state: "saving" });
    let origin = clipOrigin;
    if (origin === undefined && item?.fileUrl) origin = await host.origin(item.fileUrl).catch(() => null);
    if (!origin) {
      setClipSave({ state: "failed", why: "gone" });
      return;
    }
    const camera = clipCameraNow();
    try {
      const made = await host.save(origin, clipWin, camera, clipTitle);
      setClipSave({ state: "saved", link: made.link });
      if (draftRound.current && draftRound.current === clipRound.current) local?.draft?.onSaved();
    } catch (err) {
      const status = err instanceof PlatformError ? err.status : 0;
      setClipSave({ state: "failed", why: status === 401 || status === 403 ? "signIn" : status === 410 ? "gone" : status === 413 ? "tooLarge" : "failed" });
    }
  };
  const copyClip = async () => {
    if (clipSave.state !== "saved") return false;
    try {
      await navigator.clipboard.writeText(clipSave.link);
      clipCopied();
      return true;
    } catch {
      return false;
    }
  };
  // DOWNLOAD VIDEO: frame by frame (clipVideo.ts renderVideo) where the browser has WebCodecs, else the window played
  // once at real time while the canvas records
  const frameByFrame = canRenderVideo();
  const canVideo = !!engine && (frameByFrame || videoFormat() !== null);
  const runVideo = async (w: ClipWindow, title: string) => {
    if (!engine || videoJob.current) return;
    // the desktop client: the game draws and writes the file (desktopVideo.ts), then the Save dialog
    if (desktopVideo()) {
      const job: { rec: CanvasRecorder | null; timer: number; speed: number; cancelled: boolean } = { rec: null, timer: 0, speed: engine.state()?.speed ?? 1, cancelled: false };
      videoJob.current = job;
      const total = w.to - w.from;
      setVideo({ phase: "recording", done: 0, total });
      engine.pause();
      engine.speed(1);
      engine.render?.(true);
      try {
        // (the game's last progress lines can come after a cancel)
        const bytes = await renderDesktopVideo({ video: videoNow, from: w.from, seconds: total, onFrame: (done) => !job.cancelled && setVideo({ phase: "recording", done: done / VIDEO_FPS, total }) });
        engine.render?.(false);
        setVideo({ phase: "saving" });
        const saved = await saveDesktopVideo(fileStem(title, "retrocycles-clip") + ".mp4");
        setVideo(saved === "saved" ? { phase: "done", bytes } : saved === "cancelled" ? null : { phase: "failed", why: "failed" });
      } catch (err) {
        if (err instanceof DesktopVideoCancelled || job.cancelled) setVideo(null);
        else setVideo({ phase: "failed", why: err instanceof DesktopVideoFailed && /no video writer/.test(err.message) ? "browser" : "failed" });
        if (err instanceof DesktopVideoFailed) console.info("desktop video: " + err.message);
      } finally {
        engine.render?.(false);
        if (videoJob.current === job) videoJob.current = null;
        applied.current = null;
        // the viewer closed while the video was made (BACK): the engine is not taken back to the window
        if (!viewerGone.current) {
          engine.speed(job.speed);
          engine.seek(w.from);
          lastTime.current = w.from;
          engine.play();
        }
      }
      return;
    }
    if (frameByFrame) {
      const canvas = document.getElementById("canvas");
      if (!(canvas instanceof HTMLCanvasElement)) return;
      const job: { rec: CanvasRecorder | null; timer: number; speed: number; cancelled: boolean } = { rec: null, timer: 0, speed: engine.state()?.speed ?? 1, cancelled: false };
      videoJob.current = job;
      const total = w.to - w.from;
      setVideo({ phase: "recording", done: 0, total });
      engine.pause();
      engine.speed(1);
      engine.render?.(true);
      try {
        const made = await renderVideo({
          canvas,
          video: videoNow,
          seconds: total,
          seek: () => {
            engine.pause();
            engine.seek(w.from);
          },
          play: () => engine.play(),
          onFrame: (done) => setVideo({ phase: "recording", done: done / VIDEO_FPS, total }),
          cancelled: () => job.cancelled
        });
        setVideo({ phase: "saving" });
        saveFile(made.blob, fileStem(title, "retrocycles-clip") + "." + made.ext);
        setVideo({ phase: "done", bytes: made.blob.size });
      } catch (err) {
        if (!(err instanceof VideoCancelled) && !job.cancelled) setVideo({ phase: "failed", why: err instanceof NoVideoHere ? "browser" : "failed" });
        if (!(err instanceof VideoCancelled) && !(err instanceof NoVideoHere)) console.error(err);
      } finally {
        engine.render?.(false);
        if (videoJob.current === job) videoJob.current = null;
        applied.current = null;
        // the viewer closed while the video was made (BACK): the engine is not taken back to the window
        if (!viewerGone.current) {
          engine.speed(job.speed);
          engine.seek(w.from);
          lastTime.current = w.from;
          engine.play();
        }
      }
      return;
    }
    const format = videoFormat();
    const canvas = document.getElementById("canvas");
    if (!format || !(canvas instanceof HTMLCanvasElement)) {
      setVideo({ phase: "failed", why: "browser" });
      return;
    }
    const job: { rec: CanvasRecorder | null; timer: number; speed: number; cancelled: boolean } = { rec: null, timer: 0, speed: engine.state()?.speed ?? 1, cancelled: false };
    videoJob.current = job;
    const total = w.to - w.from;
    setVideo({ phase: "recording", done: 0, total });
    engine.pause();
    engine.speed(1);
    engine.seek(w.from);
    try {
      // the picture at the window's start first
      await new Promise((r) => window.setTimeout(r, 400));
      if (job.cancelled) return;
      const rec = recordCanvas(canvas, format);
      job.rec = rec;
      await rec.ready;
      if (job.cancelled) return;
      engine.seek(w.from);
      engine.play();
      const began = performance.now();
      const len = engine.state()?.length ?? w.to;
      const end = w.to >= len - 0.3 ? w.to - 0.2 : w.to;
      await new Promise<void>((resolve) => {
        job.timer = window.setInterval(() => {
          const s = engine.state();
          const late = performance.now() - began > 800;
          if (job.cancelled || !s || s.time >= end || (late && !s.playing)) {
            window.clearInterval(job.timer);
            resolve();
            return;
          }
          setVideo({ phase: "recording", done: Math.max(0, s.time - w.from), total });
        }, 100);
      });
      if (job.cancelled) return;
      engine.pause();
      setVideo({ phase: "saving" });
      const blob = await rec.stop();
      if (job.cancelled) return;
      saveFile(blob, fileStem(title, "retrocycles-clip") + "." + format.ext);
      setVideo({ phase: "done" });
    } catch {
      job.rec?.cancel();
      if (!job.cancelled) setVideo({ phase: "failed", why: "failed" });
    } finally {
      window.clearInterval(job.timer);
      if (videoJob.current === job) videoJob.current = null;
      // the viewer closed while the video was made (BACK): the engine is not taken back to the window
      if (!viewerGone.current) {
        engine.speed(job.speed);
        engine.seek(w.from);
        lastTime.current = w.from;
        engine.play();
      }
    }
  };
  const recordingVideo = video?.phase === "recording" || video?.phase === "saving";

  // a draft: once its round shows, the CLIP panel on the window up to the press (once)
  const draftRound = useRef<string | null>(null);
  useEffect(() => {
    const d = local?.draft;
    if (!d || draftRound.current || !host || !engine || !rs || rs.loading || cur === null || !item?.fileUrl) return;
    draftRound.current = roundKey(rs);
    // FOLLOW the player who pressed the key (the one they watched, RecentGames), where the round has them
    const self = d.self ? nameKey(d.self) : null;
    openClip(draftWindow(d, rs.start, rs.length), self ? rs.players.find((p) => nameKey(p.name) === self)?.id ?? null : null);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [local?.draft, rs, cur]);

  // a clip: its round begins at the window's start (load), or goes there once it shows; another round shown later plays
  // whole, with no window, until BACK TO THE CLIP
  useEffect(() => {
    if (!play || !engine || !rs || rs.loading || cur === null) return;
    if (!clipAt.current) {
      clipAt.current = { i: cur };
      setInClip(true);
      if (rs.time < play.win.from - 0.05 || rs.time > play.win.to) engine.seek(play.win.from);
      lastTime.current = play.win.from;
      return;
    }
    const here = cur === clipAt.current.i || isLater(cur);
    setInClip(here);
    if (!here) {
      stay.current = null; // the next round's players may have other ids
      setWhole(true);
    }
    if (here && clipBack.current) {
      clipBack.current = false;
      setWhole(false);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [play, engine, rs, cur]);

  // a clip opens under a dark cover until its camera is on its player (the game's camera starts on the round's first
  // cycle, and the poll needs a moment to put the clip's): then the clip from its start
  const opened = useRef(0);
  useEffect(() => {
    if (!play || framed || !engine || !rs || rs.loading || !clipAt.current) return;
    if (!opened.current) opened.current = performance.now();
    const on = !!applied.current && (clipFollowId === null || rs.follow === clipFollowId);
    // the clip's whole round asked for: once it shows at the clock asked
    const swapped = restAt.current === null || (cur !== null && isLater(cur) && Math.abs(rs.time - restAt.current) < 1);
    if ((!on || !swapped) && performance.now() - opened.current < 1500) return;
    restAt.current = null;
    if (rs.time > play.win.from + 0.05 && cur === clipAt.current.i && !whole) engine.seek(play.win.from);
    lastTime.current = play.win.from;
    setFramed(true);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [play, engine, rs, framed, clipFollowId]);

  // WATCH THE REST OF THE ROUND: the play goes on from where it is, out of the window, with the viewer's cameras (a
  // followed player stays followed through their deaths, so nothing cuts); and back: the clip from its start
  const watchRest = () => {
    setVideoOpen(false);
    if (clipView?.cam === "follow" && clipFollowId !== null) {
      stay.current = clipFollowId;
      setCam("follow");
    }
    setWhole(true);
    engine?.play();
    // the clip's own file ends with its window: the whole round, at the clock it is at
    const rest = reel.findIndex((_, i) => isLater(i));
    if (rest >= 0 && rs && cur !== rest) {
      setFramed(false);
      opened.current = 0;
      restAt.current = rs.time;
      seekOnShow.current = { i: rest, t: rs.time };
      void playItem(rest);
    }
  };
  const watchClip = () => {
    if (!play || !engine) return;
    applied.current = null;
    stay.current = null;
    if (inClip) {
      setWhole(false);
      engine.seek(play.win.from);
      lastTime.current = play.win.from;
      engine.play();
    } else if (clipAt.current) {
      clipBack.current = true;
      seekOnShow.current = { i: clipAt.current.i, t: play.win.from };
      void playItem(clipAt.current.i);
    }
  };

  const docked = awake || !!menu || drag !== null || clipOpen || videoOpen || recordingVideo;

  handle.current = {
    key(ev: KeyboardEvent) {
      // the clip card's player takes no keys (it has no BACK, no transport)
      if (local?.embed) return false;
      const el = document.activeElement as HTMLElement | null;
      const tag = el?.tagName;
      // Esc with the leave question up (the focus outside it) closes it
      if (ev.key === "Escape" && leaveAsk) {
        stayHere();
        ev.preventDefault();
        return true;
      }
      // Esc while a video is made stops it
      if (ev.key === "Escape" && videoJob.current) {
        cancelVideo();
        ev.preventDefault();
        return true;
      }
      // Esc in the CLIP panel's title closes the panel, not the viewer
      if (ev.key === "Escape" && clipOpen && !videoJob.current) {
        closeClip();
        rootRef.current?.focus({ preventScroll: true });
        ev.preventDefault();
        return true;
      }
      if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT") return false;
      // the clip key (its setting; modifiers allowed): opens or closes the CLIP panel
      if (host && isCombo(ev, clipKey)) {
        if (!videoJob.current) {
          wake();
          if (clipOpen) closeClip();
          else openClip();
        }
        ev.preventDefault();
        return true;
      }
      if (ev.ctrlKey || ev.metaKey || ev.altKey) return false;
      const k = ev.key.length === 1 ? ev.key.toLowerCase() : ev.key;
      // the free camera's keys, held while they are down
      if (flying && canView && (FLY_KEYS.has(k) || ev.key === "Shift")) {
        const name = ev.key === "Shift" ? "shift" : k;
        if (!flyHeld.current.has(name)) {
          flyHeld.current.add(name);
          sendFly();
        }
        ev.preventDefault();
        return true;
      }
      // the player's glance keys, held while they are down (not while a video records: the camera is the clip's)
      if (!videoJob.current && engine?.glance && engine.bindings && !replayTakes(k, desktop) && glances.current!.down(ev.code, () => glanceKeys(engine.bindings!(), desktop))) {
        ev.preventDefault();
        return true;
      }
      if (k !== "Shift") wake();
      // while the video records the clock is its: Esc stops it, other keys do nothing
      if (videoJob.current) {
        if (k === "Escape") cancelVideo();
        ev.preventDefault();
        return true;
      }
      let done = true;
      switch (k) {
        case "Escape": {
          const step = escapeStep({ clipOpen, videoOpen, menu: !!menu, chatOpen, clean, repeat: ev.repeat });
          if (step === "clip") closeClip();
          else if (step === "video") setVideoOpen(false);
          else if (step === "menu") setMenu(null);
          else if (step === "chat") setChatOpen(false);
          else if (step === "clean") setClean(false);
          else if (step === "ask") setLeaveAsk(true);
          break;
        }
        case " ":
        case "k":
          if (tag === "BUTTON" && !el?.dataset.rpPlay) done = false;
          else act.toggle();
          break;
        case "ArrowLeft":
        case "ArrowRight": {
          // paused: a frame back or on (Shift: 5 s); playing: 5 s (Shift: 15 s). At a round's start, back goes to
          // the round before (that far before its end; a frame: its last); at its end, on goes to the next round
          const way = k === "ArrowLeft" ? -1 : 1;
          const paused = !!rs && !rs.playing;
          const by = paused && !ev.shiftKey ? FRAME : paused ? 5 : ev.shiftKey ? 15 : 5;
          if (rs && way < 0 && rs.time <= (by === FRAME ? FRAME / 2 : 1)) act.round(-1, by === FRAME ? -FRAME / 2 : -by, paused);
          else if (rs && way > 0 && rs.time >= rs.length - (by === FRAME ? FRAME / 2 : 0.25)) act.round(1, 0, paused);
          else if (by === FRAME) act.step(way * FRAME);
          else act.seekBy(way * by);
          break;
        }
        case "[":
          act.round(-1);
          break;
        case "]":
          act.round(1);
          break;
        case ",":
          act.step(-0.1);
          break;
        case ".":
          act.step(0.1);
          break;
        case "-":
          act.speed(false);
          break;
        case "=":
        case "+":
          act.speed(true);
          break;
        case "Home":
          act.start();
          break;
        case "End":
          act.end();
          break;
        case "1":
        case "2":
        case "3":
        case "4":
        case "5":
        case "6":
          if (!clipView) chooseCam(CAMS[Number(k) - 1]);
          break;
        case "7":
          if (!clipView && canOwnView) chooseCam("view");
          break;
        case "o":
          if (!clipView) chooseCam("orbit");
          break;
        case "z":
        case "x":
          act.cycle(ev.shiftKey && k === "z" ? -1 : 1);
          break;
        case "v":
          act.gameCam();
          break;
        case "h":
          setClean((x) => !x);
          setMenu(null);
          break;
        case "c":
          if (!prefs.layers.chat) setLayer("chat", true);
          setChatOpen((x) => !x);
          break;
        case "b":
          setLayer("lists", !prefs.layers.lists);
          break;
        case "f":
          if (desktop) done = false;
          else toggleFull();
          break;
        case "?":
        case "/":
          setMenu((x) => (x === "keys" ? null : "keys"));
          break;
        default:
          done = false;
      }
      if (done) ev.preventDefault();
      return done;
    }
  };

  // the focus starts on the viewer, so the keys are the page's from the start
  useEffect(() => {
    const timer = window.setTimeout(() => rootRef.current?.focus({ preventScroll: true }), 50);
    return () => window.clearTimeout(timer);
  }, []);

  if (!m) return null;
  // the cycle on camera: the auto plan's chase (scripted), else the game camera's
  const splitOn = !!rs && canView && !!split && ((!clipView && cam === "split") || ((clipView ? clipView.cam === "auto" : cam === "auto") && shotAt(plan, rs.time)?.spec.mode === "split"));
  // the cycle on camera: a clip's FOLLOW, else the auto plan's chase (a clip's AUTO too), else the game camera's
  const onCam = !rs || clipView?.cam === "spot" ? null : clipView?.cam === "follow" && clipFollowId !== null ? clipFollowId : (clipView || cam === "auto") && canView ? shotAt(plan, rs.time)?.player ?? null : cam === "auto" || cam === "follow" ? rs.follow : null;
  const show = (layer: Layer) => !clean && prefs.layers[layer];
  const playersOf = (side: Side) => (rs?.players ?? []).filter((p) => p.team !== null && sideOf.get(p.team) === side).sort((p, q) => p.id - q.id);
  // the team lists: each player's own cycle colour, as they set it (not the team's tint of it); a pickup match's shade
  const playerLook = (p: ReplayState["players"][number]) => {
    const side = p.team !== null ? sideOf.get(p.team) ?? null : null;
    // with shades: the shade the cycle is drawn in, as the feed and the marks show it
    return { name: nameFor(p.name, side), colour: shadeOf?.get(p.id) ?? (p.color?.length >= 3 ? cycleColour(p.color) : "var(--ink-quiet)") };
  };
  const chatSpeakerLook = (l: ChatLine, name: string) => {
    const p = l.player !== undefined ? rs?.players.find((x) => x.id === l.player) : undefined;
    const side = p && p.team !== null ? sideOf.get(p.team) ?? null : null;
    // a side's or a shade's colour; without (a player's own game) the name's own codes, else its cycle's colour
    const colour = p ? shadeOf?.get(p.id) || (side ? colourFor(p.id, side, "#fff") : null) : null;
    return { name: nameFor(name, side), colour, cycle: p && p.color?.length >= 3 ? cycleColour(p.color) : null };
  };
  // three teams or more (team sumo, sumobar): every team, no two sides
  const many = manyTeams(rs, sideOf, factsNow?.teamColours, cycleColour);
  const manyCols = many ? teamColumns(many) : [[], []];
  // a player's or a pickup match's replay has no line under the score bar: the rounds are in the dock
  const label = (local ? [] : [e.name + " " + roundWord(m.label), groupNow ? groupNow.label : "", roundNo ? t("hist.rp.round", { n: roundNo }) : ""]).filter(Boolean).join("   ");
  const waitSay = failed ? t("hist.match.recordingsFailed") : error ? error : !engine ? t("hist.rv.noClient") : index && !reel.some((x) => x.fileUrl) ? t("hist.match.noRecording") : rs?.loading ? t("hist.rv.map") : t("hist.rv.loading");
  // FOLLOW's choice in the CLIP panel: the round's players by team (side a first), each in their cycle's colour
  const clipTeams: ClipTeam[] = !clipOpen || !rs
    ? []
    : [...rs.teams]
        .sort((p, q) => (sideRank(sideOf.get(p.id)) - sideRank(sideOf.get(q.id))) || p.id - q.id)
        .map((team) => {
          const side = sideOf.get(team.id) ?? null;
          return {
            key: String(team.id),
            name: side ? sides[side].name : stripColors(team.name),
            colour: side ? sides[side].colour : recordTeamColour(team.name) ?? "var(--ink-quiet)",
            players: rs.players.filter((p) => p.team === team.id).sort((p, q) => p.id - q.id).map((p) => ({ id: p.id, ...playerLook(p) }))
          };
        })
        .filter((g) => g.players.length);
  // the clip card's player: the play, the wait line, the embed's marks
  if (local?.embed && play)
    return (
      <div className="rp is-clip-embed is-resting" ref={rootRef} tabIndex={-1} data-aa-keys="page" aria-label={play.title || t("clip.untitled")} role="region">
        <div className="rp-stage" aria-hidden="true" />
        <div className={"rp-opening" + (framed ? " is-off" : "")} aria-hidden="true" />
        {(loading || error || failed) && (
          <div className="rp-wait" role="status">
            {waitSay}
          </div>
        )}
        <ClipEmbed title={play.title || local.title} by={play.by} href={local.embed.out} />
      </div>
    );
  // a clip's own file holds its one round: no round steps, no rounds
  const oneRound = !!play && reel.filter((_, i) => !isLater(i)).length < 2;
  // a clip alone in the dock (its own length and clock), until the rest of its round or a new clip of it is chosen
  const track = !!play && !whole && !clipOpen;
  const barWin: ClipWindow | null = track && play ? play.win : lead > 0 && length > lead ? { from: lead, to: length } : null;
  const bar = barWin ? clipTrack(barWin, time, shownEvents) : { length, time, events: shownEvents };
  const barFrom = barWin?.from ?? 0;
  const onBar = (w: ClipWindow): ClipWindow => ({ from: Math.max(0, w.from - barFrom), to: w.to - barFrom });
  // a clip of a room or a device has no chat in its record: no chat to open
  const noChat = !!play && !allLines?.length;
  const camWords = CAMS.filter((c) => (c === "view" ? canOwnView || cam === "view" : canView || c === "auto" || c === "follow" || c === "free")).map((c) => ({ v: c, word: CAMS.indexOf(c) + 1 + "  " + t(CAM_KEY[c]), say: c === "free" ? t("hist.rp.freeHint") : undefined }));

  return (
    <div
      className={"rp" + (docked ? " is-awake" : " is-resting") + (clean ? " is-clean" : "") + (flying ? " is-fly" : "") + (recordingVideo ? " is-rendering" : "") + (chatOpen && show("chat") ? " is-chatting" : "")}
      ref={rootRef}
      tabIndex={-1}
      data-aa-keys="page"
      aria-label={t("hist.rv.title", { name: e.name })}
      role="region"
      style={{ "--rp-scale": String(prefs.scale) } as CSSProperties}
      onPointerMove={wake}
      // a tap on a touch screen moves no pointer: the press brings the dock out too
      onPointerDown={wake}
      onPointerLeave={(ev) => {
        if (ev.pointerType === "mouse") rest();
      }}
    >
      {recordingVideo && <div className="rp-render-veil" aria-hidden="true" />}
      <div className="rp-stage" onPointerDown={onStageDown} onPointerMove={onStageMove} onPointerUp={onStageUp} onPointerCancel={onStageUp} onDoubleClick={desktop ? undefined : toggleFull} aria-hidden="true" />
      {play && <div className={"rp-opening" + (framed ? " is-off" : "")} aria-hidden="true" />}

      {(loading || error || failed) && (
        <div className="rp-wait" role="status">
          {waitSay}
        </div>
      )}

      {leaveAsk && <Ask id="rp-leave-ask" say={t("hist.rv.leaveAsk")} yes={t("hist.rv.leave")} no={t("hist.rv.stay")} onYes={backTo} onNo={stayHere} escape="no" />}
      <header className="rp-top">
        <button type="button" className="rp-back" onClick={backTo} aria-keyshortcuts="Escape">
          <Glyph name="back-arrow" />
          <span className="rp-back-word">{t("hist.rv.back")}</span>
        </button>
        {local?.app && !isDesktop() && !touchPrimary() && (
          <a className="rp-app" href={local.app}>
            <Glyph name="app" />
            <span>{t("recent.openApp")}</span>
          </a>
        )}
      </header>

      {/* the split view: a line between the halves (the stands name each base) */}
      {splitOn && <div className="rp-split" aria-hidden="true" />}
      {show("bug") && many && <TeamsBug teams={leadingTeams(many)} label={label} nameOf={playerLook} />}
      {show("bug") && !many && (!local || !!localSides?.a) && <ScoreBug sides={sides} score={score} series={series} label={label} />}

      {/* the cycle on camera: its rubber, brakes and speed; none from a camera that is on no cycle */}
      {show("hud") && pageHud && engine?.meters && rs && !rs.loading && !splitOn && (onCam !== null || (rs.ownView ?? -1) >= 0) && <CycleHud aa={engine.meters} glow={false} />}

      {show("feed") && <Feed events={shownEvents} now={time} sides={sides} look={look} />}

      {show("lists") && rs && many && (
        <>
          <TeamRosters side="a" teams={manyCols[0]} follow={onCam} onFollow={act.follow} nameOf={playerLook} />
          <TeamRosters side="b" teams={manyCols[1]} follow={onCam} onFollow={act.follow} nameOf={playerLook} />
        </>
      )}
      {show("lists") && rs && !many && (
        <>
          <Roster look={sides.a} players={playersOf("a")} follow={onCam} onFollow={act.follow} nameOf={playerLook} />
          <Roster look={sides.b} players={playersOf("b")} follow={onCam} onFollow={act.follow} nameOf={playerLook} />
        </>
      )}

      {show("chat") && !noChat && (
        <ChatBox
          lines={lines}
          speaker={chatSpeakerLook}
          state={recording && !recording.chatUrl && !recording.packUrl ? "none" : chatState === "failed" ? "failed" : chatState === undefined ? "loading" : "ready"}
          open={chatOpen}
          serial={rs?.serial ?? -1}
          gameTime={rs?.gameTime ?? 0}
          roundLabel={(serial) => roundName(games, item?.rec ?? 0, serial)}
          onOpen={setChatOpen}
        />
      )}

      {play && !clean && <ClipTitle title={play.title} by={play.by} />}

      {/* PLAYER'S VIEW: whose view it is and the glance they hold */}
      {!clean && rs && (rs.ownView ?? -1) >= 0 && (cam === "view" || clipView?.cam === "view") && (() => {
        const p = rs.players.find((x) => x.id === rs.ownView);
        return p ? <OwnViewCue name={playerLook(p).name} colour={playerLook(p).colour} glance={rs.glance ?? -1} /> : null;
      })()}

      {clean && <p className="rp-clean-say">{t("hist.rp.hiddenSay")}</p>}
      {!clean && note && <p className="rp-clean-say is-note">{note}</p>}

      <div
        className="rp-dock"
        ref={dockRef}
        onPointerEnter={() => void (overDock.current = true)}
        onPointerLeave={() => {
          overDock.current = false;
          wake();
        }}
        onFocus={wake}
      >
        <Timeline
          length={bar.length}
          time={bar.time}
          events={bar.events}
          marks={!clean && prefs.layers.marks}
          sides={sides}
          partial={!track && partialHere}
          look={look}
          onDrag={(to) => setDrag(to === null ? null : to + barFrom)}
          onSeek={(to) => engine?.seek(to + barFrom)}
          clip={
            clipOpen
              ? {
                  win: onBar(clipWin),
                  // a handle moved: the picture at it, paused (the range in the panel plays the window again)
                  onWindow: (b, edge) => {
                    const w = { from: b.from + barFrom, to: b.to + barFrom };
                    setClipWin(w);
                    engine?.pause();
                    engine?.seek(w[edge]);
                    lastTime.current = w[edge];
                  }
                }
              : play && whole && inClip
                ? { win: onBar(play.win) }
                : null
          }
        />

        {/* one row: the transport and the clock, the matches and their rounds, the tools; each group on its own
            plate, nothing across the picture (a video player's bar) */}
        <div className="rp-bar" ref={barRef}>
          <span className="rp-plate rp-transport">
            <button type="button" className="rp-icon-btn is-play" data-rp-play="1" onClick={act.toggle} disabled={!rs} aria-label={rs?.playing ? t("hist.rv.pause") : t("hist.rv.play")} aria-keyshortcuts="Space" data-tip={(rs?.playing ? t("hist.rv.pause") : t("hist.rv.play")) + "  Space"}>
              {rs?.playing ? (
                <Glyph name="pause" />
              ) : (
                <svg className="rp-glyph" viewBox="0 0 24 24" aria-hidden="true">
                  <path d="M7 4l13 8-13 8z" fill="currentColor" />
                </svg>
              )}
            </button>
            {!track && !oneRound && (
              <button type="button" className="rp-icon-btn" onClick={() => act.round(-1)} disabled={!rs} aria-label={t("hist.rp.prevRound")} aria-keyshortcuts="[" data-tip={t("hist.rp.prevRound") + "  ["}>
                <Glyph name="prev" />
              </button>
            )}
            <button type="button" className="rp-icon-btn" onClick={() => act.seekBy(-5)} disabled={!rs} aria-label={t("hist.rv.back5")} aria-keyshortcuts="ArrowLeft" data-tip={t("hist.rv.back5") + "  ←"}>
              <Glyph name="back" />
            </button>
            <button type="button" className="rp-icon-btn" onClick={() => act.seekBy(5)} disabled={!rs} aria-label={t("hist.rv.on5")} aria-keyshortcuts="ArrowRight" data-tip={t("hist.rv.on5") + "  →"}>
              <Glyph name="on" />
            </button>
            {!track && !oneRound && (
              <button type="button" className="rp-icon-btn" onClick={() => act.round(1)} disabled={!rs} aria-label={t("hist.rp.nextRound")} aria-keyshortcuts="]" data-tip={t("hist.rp.nextRound") + "  ]"}>
                <Glyph name="next" />
              </button>
            )}
            <span className="rp-clock" aria-hidden="true">
              <span className="rp-clock-now">{clockText(bar.time)}</span>
              <span className="rp-clock-len">{clockText(bar.length)}</span>
            </span>
            {(rs?.speed ?? 1) !== 1 && (
              <button type="button" className="rp-speed-tag" onClick={() => setMenu("view")} aria-label={t("hist.rv.speed") + " " + speedText(rs?.speed ?? 1)} data-tip={t("hist.rv.speed")}>
                {speedText(rs?.speed ?? 1)}
              </button>
            )}
          </span>

          {/* a clip: the rest of its round in the rounds' place, and there the way back to the clip */}
          <div className="rp-mid">
            {play && !clipOpen && (!play.noRest || whole) && (
              <button type="button" className="rp-clip-open rp-whole" onClick={whole ? watchClip : watchRest} disabled={recordingVideo || !rs || rs.loading}>
                {whole ? t("clip.toClip") : t("clip.rest")}
              </button>
            )}
            {!track && !oneRound && (
              <RoundStrip bar={barRef} games={games} cur={cur} facts={facts} sides={sides} onPlay={playRound} open={menu === "rounds"} onOpen={openRounds} />
            )}
          </div>

          <span className="rp-plate rp-tools">
            {play?.token && <ClipCopy link={clipLink(play.token, play.id)} />}
            {track && canVideo && (
              <button
                type="button"
                className={"rp-clip-open" + (videoOpen || recordingVideo ? " is-on" : "")}
                onClick={() => (setMenu(null), setVideoOpen((x) => !x))}
                disabled={recordingVideo}
                aria-expanded={videoOpen || recordingVideo}
                aria-label={t("clip.v.download")}
                data-tip={t("clip.v.download")}
              >
                <Glyph name="download" />
                <span className="rp-clip-open-word">{t("clip.v.head")}</span>
              </button>
            )}
            {host && (
              <button
                type="button"
                className={"rp-clip-open" + (clipOpen ? " is-on" : "")}
                onClick={() => (clipOpen ? closeClip() : openClip())}
                disabled={!rs || rs.loading || !item?.fileUrl}
                aria-pressed={clipOpen}
                aria-label={clipOpen ? t("clip.close") : t("clip.open")}
                aria-keyshortcuts={clipKey ?? undefined}
                data-tip={clipOpen ? t("clip.close") : t("clip.open")}
              >
                <Glyph name="clip" />
                <span className="rp-clip-open-word">{t("clip.button")}</span>
                {clipKey && <span className="rp-kc">{comboLabel(clipKey)}</span>}
              </button>
            )}
            {!noChat && <button type="button" className={"rp-icon-btn" + (show("chat") && chatOpen ? " is-on" : "")} onClick={() => (prefs.layers.chat ? setChatOpen((x) => !x) : (setLayer("chat", true), setChatOpen(true)))} aria-pressed={prefs.layers.chat && chatOpen} aria-label={chatOpen ? t("hist.rp.chatClose") : t("hist.rp.chatOpen")} aria-keyshortcuts="C" data-tip={t("hist.rv.chat") + "  C"}>
              <Glyph name="chat" />
            </button>}
            {(!local || local.link) && (
              <span className="rp-share">
                <button type="button" className="rp-icon-btn" onClick={() => void share()} aria-label={t("hist.rp.share")} data-tip={t("hist.rp.share")}>
                  <Glyph name="share" />
                </button>
                {shared && (
                  <span className="rp-share-say" role="status">
                    {shared}
                  </span>
                )}
              </span>
            )}
            <button type="button" className={"rp-icon-btn" + (menu && menu !== "rounds" ? " is-on" : "")} onClick={() => (setMenu((x) => (x && x !== "rounds" ? null : "view")), setVideoOpen(false), clipOpen && closeClip())} aria-expanded={!!menu && menu !== "rounds"} aria-label={t("hist.rp.settings")} data-tip={t("hist.rp.settings")}>
              <Glyph name="gear" />
            </button>
            <button type="button" className={"rp-icon-btn" + (clean ? " is-on" : "")} onClick={() => setClean((x) => !x)} aria-pressed={clean} aria-label={clean ? t("hist.rp.show") : t("hist.rp.hide")} aria-keyshortcuts="H" data-tip={(clean ? t("hist.rp.show") : t("hist.rp.hide")) + "  H"}>
              <Glyph name="hide" />
            </button>
            {!desktop && (
              <button type="button" className="rp-icon-btn" onClick={toggleFull} aria-label={full ? t("hist.rp.leaveFull") : t("hist.rp.full")} aria-keyshortcuts="F" data-tip={(full ? t("hist.rp.leaveFull") : t("hist.rp.full")) + "  F"}>
                <Glyph name={full ? "unfull" : "full"} />
              </button>
            )}
          </span>
        </div>

        {clipOpen && host && (
          <ClipPanel
            win={clipWin}
            cam={clipCamera.cam}
            cams={(canView ? CLIP_CAMS : (["follow", "auto"] as const)).filter((c) => c !== "view" || canOwnView || clipCamera.cam === "view")}
            onCam={chooseClipCam}
            teams={clipTeams}
            follow={clipCamera.cam === "follow" || clipCamera.cam === "view" ? clipFollowId : null}
            viewIds={rs?.views ?? []}
            ownCam={clipCamera.cam === "follow" && !!ownView}
            ownPov={isOwnPov(clipCamera.cam, clipFollowId, clipOrigin)}
            onFollow={(id) => setClipCamera(clipCamera.cam === "view" ? viewCamOf(id) : followOf(id))}
            title={clipTitle}
            onTitle={setClipTitle}
            save={clipSave}
            canSave={!!host.save}
            signedIn={host.signedIn}
            names={clipOrigin?.kind !== "pickup" && clipOrigin?.kind !== "tournament"}
            onSave={() => void saveClip()}
            onSignIn={host.signIn}
            onCopy={copyClip}
            onStart={() => fromStart(clipWin)}
            video={video}
            canVideo={canVideo}
            videoChoice={frameByFrame ? videoNow : null}
            videoSupport={videoSupport}
            onVideoChoice={setVideoChoice}
            onVideo={() => void runVideo(clipWin, clipTitle)}
            onCancelVideo={cancelVideo}
            onNew={() => {
              setClipSave({ state: "draft" });
              setClipTitle("");
              setVideo(null);
            }}
            onClose={closeClip}
            clipKey={clipKey}
          />
        )}
        {play && track && (videoOpen || recordingVideo) && (
          <ClipVideo
            onClose={() => setVideoOpen(false)}
            video={video}
            choice={frameByFrame ? videoNow : null}
            support={videoSupport}
            onChoice={setVideoChoice}
            onVideo={() => void runVideo(play.win, play.title)}
            onCancel={cancelVideo}
            seconds={play.win.to - play.win.from}
          />
        )}
        {menu === "rounds" && <RoundPanel games={games} cur={cur} facts={facts} sides={sides} onPlay={playRound} />}
        {menu && menu !== "rounds" && (
          <Settings
            key={menu}
            start={menu === "keys" ? "keys" : "main"}
            prefs={prefs}
            onChange={changePrefs}
            graphics={graphics}
            cam={cam}
            cams={camWords}
            onCam={chooseCam}
            speed={rs?.speed ?? 1}
            speeds={SPEEDS}
            onSpeed={(x) => engine?.speed(x)}
            keys={keys}
            ownCam={canOwnCam ? clipPrefs.ownCam : undefined}
            onOwnCam={setOwnCamera}
          />
        )}
      </div>
    </div>
  );
}

// the round's players by team, then id: FOLLOW's first choice
function playersInOrder(s: ReplayState): ReplayState["players"] {
  return [...s.players].sort((p, q) => (p.team ?? Infinity) - (q.team ?? Infinity) || p.id - q.id);
}

const sideRank = (s: Side | undefined) => (s === "a" ? 0 : s === "b" ? 1 : 2);

function speedText(x: number): string {
  return num(Math.round(x * 100) / 100) + "×";
}

// the strip's groups: a game of the match is one group over all its recordings ("Match 2"), another
// game one group of its recording
function groupReel(reel: ReelItem[]): ReelGroup[] {
  const out: ReelGroup[] = [];
  const at = new Map<string, ReelGroup>();
  reel.forEach((item, index) => {
    const key = item.role === "match" && item.matchGame ? "m" + item.matchGame : "r" + item.rec + "-" + item.game;
    let g = at.get(key);
    if (!g) {
      const label = item.role === "match" && item.matchGame ? t("hist.rp.match", { n: item.matchGame }) : gameText(gameName(item.role, item.matchGame, item.game));
      g = { key, role: item.role, label, items: [] };
      at.set(key, g);
      out.push(g);
    }
    g.items.push({ index, item });
  });
  return out;
}

// a round of a recording by its serial, as the strip names it ("Match 2, round 3")
function roundName(games: ReelGroup[], rec: number, serial: number): string {
  let first = Infinity;
  let last = -Infinity;
  for (const g of games) {
    const k = g.items.findIndex((x) => x.item.rec === rec && x.item.n === serial);
    if (k >= 0) return t("hist.rv.roundSay", { game: g.label, n: k + 1 });
    for (const x of g.items) {
      if (x.item.rec !== rec) continue;
      first = Math.min(first, x.item.n);
      last = Math.max(last, x.item.n);
    }
  }
  if (serial < first) return t("hist.rv.beforeMatch");
  if (serial > last) return t("hist.rv.afterMatch");
  return t("hist.rv.roundSerial", { n: serial });
}
