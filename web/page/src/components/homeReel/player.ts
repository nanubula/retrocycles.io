// The home menu's list of segments, played by the client's replay player behind the menu: each
// segment's round from the pack, from 1 s before its t0 to its t1, the camera from the replay viewer's auto director
// (camera.ts), a short fade between segments, the end line for 4 s after the last, then again from the first.
// One of scene, replay and game holds the client: App starts the list on the bare home screen, and stop() gives the
// client back at once (a game, the replay viewer, the Tournaments page, a sheet). The attract scene comes back after it
// (App, at the replay's `disconnected`). No sound from the list, the music plays on (REPLAY_SOUND 0 while it plays).
// The picture's middle sits right of the menu (BROWSER_LENS_SHIFT), and no name label goes over the page's words
// (REPLAY_NAME_AVOID; a client without it shows none).
import type { Aa, ReplayState } from "../../aa/types";
import type { ReplayEngine } from "../../platform/replay";
import type { ReplayPack } from "../../platform/replayPack";
import type { SegmentsBackground } from "../../platform/homeModel";
import { END_LINE_MS, endLineMs, nextPlayable, windowOf } from "../../platform/homeModel";
import { isDesktop } from "../../aa/host/interface";
import { nameKey } from "../../platform/history";
import { factsOfInfo, sideMap, withKillPoints, eventsOfPack, shownName } from "../tournaments/history/replay/model";
import { isSumo, planShots, type Shot } from "../tournaments/history/replay/director";
import type { RoundFacts } from "../tournaments/history/replay/model";
import { focusPlayer, momentsOf, reelShot, type Moment } from "./camera";
import { joinTracks, lookDir, planTrack, poseAt, trackPath, trackSpec, type Pose, type Track } from "./track";

const JOIN_GAP = 4; // seconds between two windows of one round: played straight through
import { pathBounds } from "../tournaments/history/replay/director";

export interface ReelLine {
  title: string;
  text: string;
  link: string;
  segment: string; // the segment's id, "end" for the end line (data-segment, for the page's checks)
  focus?: "found" | "missing" | "none"; // the segment's player in its round (data-focus)
}

export interface ReelHooks {
  line(line: ReelLine | null): void; // the words at the lower left, null: none
  veil(on: boolean, ms: number): void; // black over the picture (a fade of ms; 0: a cut)
  failed(): void; // no segment of the list could play: the scene again for this page load
  // where the page's menu leaves the picture free: BROWSER_LENS_SHIFT and REPLAY_NAME_AVOID (camera.ts)
  frame(): { shift: string; avoid: string; free: number; aspect: number; top: number; bottom: number };
}

interface Round {
  plan: Shot[];
  facts: RoundFacts | null;
  players: { id: number; name: string }[];
}

interface Now {
  i: number;
  round: string;
  key: string; // the round as replayState gives it (serial, start time)
  from: number;
  to: number;
  plan: Shot[];
  focus: number | null;
  moments: Moment[];
  track: Track | null; // the camera from the segment's beats (amendment 11), set every frame (track.ts); none: the moments and the director
}

const FADE_MS = 450;
// REPLAY_CAMERA_VIEW for the custom camera (eCamera.cpp ReplayViewNow): 8 units back and 5 up, more of both with speed,
// looking down a little more than stock, turning at half the stock speed
const REEL_CUSTOM_VIEW = "back=8;rise=5;back_speed=0.35;rise_speed=0.25;pitch=-0.6;turn=2;turn_180=2;fov=60";
const NAME_PX = 15; // small: the cycles and their walls are what the picture is about
const LOAD_WAIT_MS = 20000; // a round's map may come from the resource repository
const SEEK_WAIT_MS = 4000;
const LEAVE_WAIT_MS = 3000; // the desktop client's state comes a little after the call

const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));
const roundKey = (s: ReplayState) => s.serial + ":" + s.unixTime;

export class ReelPlayer {
  private bg: SegmentsBackground | null = null;
  private pack: ReplayPack | null = null;
  private at = 0; // the segment that plays, or plays next after a stop
  private running = false;
  private paused = false;
  private busy = false; // a segment is being put on
  private gen = 0;
  private timer = 0;
  private now: Now | null = null;
  private ending = 0; // the end line's timer
  private applied: { key: string; t: number } | null = null;
  private rounds = new Map<string, Round>();
  private own = new Map<string, string>();
  private framedAt = 0;
  private dressed = false;
  private misses = 0;
  private held = false; // the list's replay holds the client (a round was taken since the last stop)
  private switching = false;
  private leaving: Promise<void> | null = null; // a stop waiting for the replay to leave the client

  constructor(
    private aa: Aa,
    private engine: ReplayEngine,
    private hooks: ReelHooks,
    private still: () => boolean // reduced motion: cuts only
  ) {
    window.addEventListener("pagehide", () => this.undress());
  }

  // the client holds the list's replay
  holds(): boolean {
    return this.held;
  }

  start(bg: SegmentsBackground, pack: ReplayPack) {
    if (this.running) {
      // another list (a new answer): this one ends first
      if (this.bg?.id !== bg.id && !this.switching) {
        this.switching = true;
        void this.stop().then(() => {
          this.switching = false;
          this.start(bg, pack);
        });
      }
      return;
    }
    if (this.bg?.id !== bg.id) {
      this.at = 0;
      this.rounds.clear();
      // the clips play in a random order, a new one for each list (each visit)
      this.bg = { ...bg, segments: shuffled(bg.segments) };
    }
    const list = this.bg!;
    this.pack = pack;
    this.running = true;
    this.misses = 0;
    this.gen++;
    window.clearInterval(this.timer);
    this.timer = window.setInterval(() => this.tick(), 100);
    this.followTrack();
    const first = nextPlayable(list.segments, (r) => pack.rounds.has(r), this.at - 1 + list.segments.length);
    if (first === null) return this.fail();
    void this.put(first, this.gen);
  }

  pause(on: boolean) {
    this.paused = on;
    if (!this.running || this.busy) return;
    if (on) this.engine.pause();
    else this.engine.play();
  }

  // the client given back: resolves once the replay has left it (a second call while one waits waits for the same)
  stop(): Promise<void> {
    const had = this.held;
    this.held = false;
    this.gen++;
    this.running = false;
    this.busy = false;
    this.now = null;
    this.applied = null;
    window.clearInterval(this.timer);
    window.cancelAnimationFrame(this.frameLoop);
    this.sent = "";
    this.pathSent = null;
    window.clearTimeout(this.ending);
    this.ending = 0;
    this.hooks.line(null);
    this.hooks.veil(false, 0);
    this.undress();
    if (!had) return this.leaving ?? Promise.resolve();
    // the desktop client may not have said yet that the replay runs: then its `disconnected` says it ended
    const seen = this.engine.state() !== null;
    let ended = false;
    const off = this.aa.on("state", ((s: { state?: string }) => {
      if (s?.state && s.state !== "replay") ended = true;
    }) as never);
    this.engine.close();
    const left = (async () => {
      const since = performance.now();
      while (performance.now() - since < LEAVE_WAIT_MS && (this.aa.getState().state === "replay" || (!seen && !ended))) await sleep(20);
      off();
    })();
    const p: Promise<void> = left.finally(() => {
      if (this.leaving === p) this.leaving = null;
    });
    this.leaving = p;
    return p;
  }

  // ---- a segment ----

  private async put(i: number, gen: number) {
    const bg = this.bg!;
    const pack = this.pack!;
    const seg = bg.segments[i];
    const bytes = pack.rounds.get(seg.round);
    const live = () => gen === this.gen && this.running;
    this.busy = true;
    this.at = i;
    try {
      const fade = this.still() ? 0 : FADE_MS;
      this.hooks.veil(true, fade);
      if (fade) await sleep(fade);
      if (!live()) return;
      if (!bytes) throw new Error("no round " + seg.round);
      const round = await this.roundOf(seg.round, bytes);
      if (!live()) return;
      let rs = this.engine.state();
      if (!rs) {
        if (!this.engine.load(bytes)) throw new Error("refused");
        this.held = true;
        rs = await this.until((s) => !!s && !s.loading, LOAD_WAIT_MS);
      } else if (this.now?.round !== seg.round) {
        // the next round: queued, then the clock to the end of this one, so the player goes on to it at once
        const was = roundKey(rs);
        if (!this.engine.load(bytes)) throw new Error("refused");
        this.held = true;
        this.engine.seek(rs.length);
        this.engine.play();
        rs = await this.until((s) => !!s && !s.loading && roundKey(s) !== was, LOAD_WAIT_MS);
      }
      if (!live()) return;
      if (!rs) throw new Error("the round did not come");
      this.dress(rs, round);
      const w = windowOf(seg, rs.length);
      this.engine.speed(1);
      // play first: at the round's end play() starts it again from 0, which would undo the seek
      this.engine.play();
      this.engine.seek(w.from);
      rs = await this.until((s) => !!s && !s.loading && Math.abs(s.time - w.from) < 1.5, SEEK_WAIT_MS);
      if (!live()) return;
      if (this.paused) this.engine.pause();
      const focus = focusPlayer(round.players, seg.focus, nameKey);
      this.now = { i, round: seg.round, key: rs ? roundKey(rs) : "", from: w.from, to: w.to, plan: round.plan, focus, moments: round.facts ? momentsOf(round.facts.events, round.facts.zones, focus, w.from, w.to) : [], track: this.beatTrack(seg, round, w) };
      if (import.meta.env.DEV) console.info("home background: segment " + seg.id + ": " + this.now.moments.length + " moments (its player's kills, else a base that falls)");
      this.applied = null;
      this.misses = 0;
      this.camera();
      if (seg.focus && focus === null) console.info("home background: segment " + seg.id + ": no player " + seg.focus + " in its round");
      this.hooks.line({ title: bg.title, text: seg.line, link: bg.link, segment: seg.id, focus: !seg.focus ? "none" : focus === null ? "missing" : "found" });
      this.hooks.veil(false, this.still() ? 0 : FADE_MS);
    } catch (e) {
      if (!live()) return;
      console.info("home background: segment " + seg.id + " skipped (" + String(e instanceof Error ? e.message : e) + ")");
      this.busy = false;
      if (++this.misses >= bg.segments.length) return this.fail();
      const n = nextPlayable(bg.segments, (r) => pack.rounds.has(r), i);
      if (n === null) return this.fail();
      return void this.put(n, gen);
    } finally {
      if (live()) this.busy = false;
    }
  }

  // a round's shots, planned once from its facts (replayInfo), as the viewer's auto camera
  private async roundOf(name: string, bytes: ArrayBuffer): Promise<Round> {
    const known = this.rounds.get(name);
    if (known) return known;
    const info = await this.engine.info(bytes);
    if (!info) {
      const none: Round = { plan: [], facts: null, players: [] };
      return none;
    }
    const sides = sideMap(this.pack?.sides, info.teams, null, null);
    const f = factsOfInfo(info, sides);
    f.sumo = isSumo(info.map);
    const plays = this.pack?.events?.[name];
    if (plays?.length) {
      f.plays = true;
      f.events = [...withKillPoints(f.events, plays, info, sides), ...eventsOfPack(plays, info, sides)].sort((p, q) => p.t - q.t);
    }
    const round: Round = { plan: planShots(f), facts: f, players: info.players.map((p) => ({ id: p.id, name: p.name })) };
    this.rounds.set(name, round);
    return round;
  }

  // the replay's look for the list: the name labels, the broadcast explosion, no HUD, no sound; the names the pack links
  private dress(rs: ReplayState, round: Round) {
    if (!this.dressed) {
      this.dressed = true;
      // a client that cannot keep the labels off the menu (no REPLAY_NAME_AVOID) shows none
      this.engine.look({ namePx: this.aa.getConfig("REPLAY_NAME_AVOID") ? NAME_PX : -1 });
      this.engine.hud(false);
      // the game's custom camera, where a segment uses it (track.ts planCustom): farther back and higher than the
      // replay's stock one, turning slowly (REPLAY_CAMERA_VIEW; keys left out keep the stock values)
      if (this.aa.getConfig("REPLAY_CAMERA_VIEW")) this.setOwn("REPLAY_CAMERA_VIEW", REEL_CUSTOM_VIEW);
      // no sound from the replay, the music plays on (REPLAY_SOUND); an older browser client: the sound off while it
      // plays (the desktop client's music shares the device: its sound stays on there)
      if (this.aa.getConfig("REPLAY_SOUND")) this.setOwn("REPLAY_SOUND", "0");
      else if (!isDesktop() && this.aa.getConfig("SOUND_QUALITY")?.value !== "0") this.setOwn("SOUND_QUALITY", "0");
    }
    this.frame();
    const map: Record<string, string> = {};
    for (const p of rs.players.length ? rs.players : round.players) map[p.name] = shownName(p.name, "merged", this.pack?.names ?? null, []);
    this.engine.names(map);
  }

  private undress() {
    // the holds end with their values back (platform/replay.ts putBack)
    for (const [name, value] of this.own) {
      if (this.aa.restoreConfig) this.aa.restoreConfig(name, value);
      else {
        this.aa.setConfig(name, value);
        this.aa.releaseConfig?.(name);
      }
    }
    this.own.clear();
    this.dressed = false;
  }

  // a setting the list changes while it plays, and its value before (put back by undress)
  private setOwn(name: string, value: string) {
    const item = this.aa.getConfig(name);
    if (!item) return;
    if (!this.own.has(name)) {
      this.own.set(name, item.value);
      // saved as it was: a quit while the list plays keeps the player's value (platform/replay.ts holdConfig)
      this.aa.holdConfig?.(name);
    }
    if (item.value !== value) this.aa.setConfig(name, value);
  }

  // the picture's middle in the free part right of the menu, no labels over the menu (again as the window changes)
  private frame() {
    if (!this.dressed) return;
    const f = this.hooks.frame();
    if (Number(this.aa.getConfig("BROWSER_LENS_SHIFT")?.value ?? 0) !== Number(f.shift)) this.setOwn("BROWSER_LENS_SHIFT", f.shift);
    if (this.aa.getConfig("REPLAY_NAME_AVOID") && this.aa.getConfig("REPLAY_NAME_AVOID")?.value !== f.avoid) this.setOwn("REPLAY_NAME_AVOID", f.avoid);
  }

  // the segment's beats as still cameras (beats.ts), placed for the picture as it is now
  private beatRound(round: Round) {
    const f = round.facts!;
    const deaths = new Map<number, number[]>();
    for (const e of f.events)
      if (e.target?.id != null && (e.kind === "kill" || e.kind === "death" || e.kind === "suicide" || e.kind === "teamkill")) deaths.set(e.target.id, [...(deaths.get(e.target.id) ?? []), e.t]);
    const area = f.bounds ?? pathBounds(f.paths);
    return {
      id: (name: string | null) => focusPlayer(round.players, name, nameKey),
      paths: f.paths ?? new Map(),
      deaths,
      zones: f.zones,
      middle: area ? ([(area.x0 + area.x1) / 2, (area.y0 + area.y1) / 2] as [number, number]) : null,
      bounds: area ?? null
    };
  }

  private beatTrack(seg: SegmentsBackground["segments"][number], round: Round, w: { from: number; to: number }): Track | null {
    if (!seg.beats.length || !round.facts) return null;
    const t = planTrack(seg.beats, seg.view, w.from, w.to, this.beatRound(round), this.hooks.frame(), seg.kind, null, 0, focusPlayer(round.players, seg.focus, nameKey));
    if (import.meta.env.DEV && t) console.info("home background: segment " + seg.id + " camera " + t.kind + (t.wide ? " (wide: no room for a slow move)" : "") + (t.move ? " " + t.move.seconds.toFixed(1) + " s from " + t.from.toFixed(2) + " to " + t.to.toFixed(2) : "") + (t.custom ? ": " + t.custom.parts.map((p) => p.from.toFixed(1) + (p.pose ? " still" : " custom")).join(", ") : "") + (t.entry ? ", in on the entry from " + t.entry.start.toFixed(2) + " (" + t.entry.seconds.toFixed(1) + " s)" : ""));
    return t;
  }

  // the next segment of the same round, its window starting within JOIN_GAP of this one's end: played straight on, the
  // camera moving from this view to its first one (track.ts joinTracks); false: not possible (the fade, as always)
  private joinNext(n: number, rs: ReplayState): boolean {
    const now = this.now;
    // a chase or a custom camera moves with its cycle: no still view to move on from (the fade)
    if (!now?.track || now.track.kind === "chase" || now.track.kind === "custom") return false;
    const seg = this.bg!.segments[n];
    if (seg.round !== now.round) return false;
    const round = this.rounds.get(seg.round);
    if (!round?.facts) return false;
    const w = windowOf(seg, rs.length);
    if (w.from < rs.time - 0.05 || w.from - rs.time > JOIN_GAP) return false;
    const fromPose: Pose = poseAt(now.track, rs.time);
    const focus = focusPlayer(round.players, seg.focus, nameKey);
    // the same compass direction as the view it comes from
    const next = seg.beats.length ? planTrack(seg.beats, seg.view, w.from, w.to, this.beatRound(round), this.hooks.frame(), seg.kind, lookDir(fromPose), fromPose.d, focus) : null;
    if (!next || next.kind === "chase" || next.kind === "custom") return false;
    const first = seg.beats[0].t;
    const joined = joinTracks(fromPose, next, rs.time, first - 0.7, this.hooks.frame());
    if (import.meta.env.DEV) console.info("home background: segment " + seg.id + (joined ? " played on from the one before, " + joined.join!.move.seconds.toFixed(1) + " s move" : " not joined: no room for a slow move (fade)"));
    if (!joined) return false;
    this.at = n;
    this.now = { ...now, i: n, from: w.from, to: w.to, focus, moments: [], track: joined };
    const bg = this.bg!;
    this.hooks.line({ title: bg.title, text: seg.line, link: bg.link, segment: seg.id, focus: !seg.focus ? "none" : focus === null ? "missing" : "found" });
    return true;
  }

  // waits for the replay's state; the time the page is hidden does not count (the client draws no frame then, so a
  // load or a seek cannot end, and the list would give up on every segment)
  private async until(ok: (s: ReplayState | null) => boolean, ms: number): Promise<ReplayState | null> {
    let waited = 0;
    let last = performance.now();
    for (;;) {
      const s = this.engine.state();
      if (ok(s)) return s;
      const t = performance.now();
      if (document.visibilityState !== "hidden") waited += t - last;
      last = t;
      if (waited > ms || !this.running) return null;
      await sleep(50);
    }
  }

  private fail() {
    console.info("home background: no segment could play");
    void this.stop().then(() => this.hooks.failed());
  }

  // ---- while it plays ----

  private tick() {
    if (!this.running || this.busy || !this.now || this.ending) return;
    const rs = this.engine.state();
    if (!rs) return;
    // the player's own keys (Space, the speed keys) do not stop the list
    if (!this.paused && !rs.playing && !rs.atEnd) this.engine.play();
    if (this.paused && rs.playing) this.engine.pause();
    if (rs.speed !== 1) this.engine.speed(1);
    this.camera(rs);
    if (performance.now() - this.framedAt > 500) {
      this.framedAt = performance.now();
      this.frame();
    }
    if (rs.time < this.now.to - 0.05 && !rs.atEnd) return;
    const segs = this.bg!.segments;
    const n = nextPlayable(segs, (r) => this.pack!.rounds.has(r), this.now.i);
    if (n === null) return this.fail();
    if (n > this.now.i) {
      if (this.joinNext(n, rs)) return;
      return void this.put(n, this.gen);
    }
    // the last one played: the end line over the round as it plays on (the camera holds its last view), then the first
    // again; shorter when the round ends sooner, so the picture moves until the fade
    const bg = this.bg!;
    this.hooks.line({ title: bg.title, text: bg.endLine, link: bg.link, segment: "end" });
    const gen = this.gen;
    const wait = (ms: number) => {
      this.ending = window.setTimeout(() => {
        if (gen !== this.gen) return;
        if (this.paused) return wait(END_LINE_MS / 4);
        this.ending = 0;
        void this.put(n, gen);
      }, ms);
    };
    wait(endLineMs(rs.length - rs.time, this.still() ? 0 : FADE_MS));
  }

  // a segment's track: the camera put on the replay's clock every animation frame (a still view each frame, no glide of
  // the engine's own: the moves are the track's). A client that takes a pose's path (posePath) gets the track's moves
  // once as a path and moves along it itself, each frame it draws (track.ts trackPath)
  private frameLoop = 0;
  private sent = "";
  private pathSent: { track: Track; until: number; t: number; at: number } | null = null;
  private followTrack() {
    window.cancelAnimationFrame(this.frameLoop);
    const step = () => {
      if (!this.running) return;
      this.frameLoop = window.requestAnimationFrame(step);
      if (this.busy || !this.now?.track) return;
      const rs = this.engine.state();
      if (rs && !rs.loading) this.trackView(rs);
    };
    this.frameLoop = window.requestAnimationFrame(step);
  }

  private trackView(rs: ReplayState) {
    const track = this.now?.track;
    if (!track || !this.engine.canView) return;
    if (rs.posePath && track.kind !== "custom") {
      // sent again for another segment, after a cut or a seek, and when the client shows another view (the desktop
      // client's state comes a little after the call)
      const p = this.pathSent;
      if (p && p.track === track && rs.time < p.until && Math.abs(rs.time - p.t) < 1.5 && (rs.view === "pose" || performance.now() - p.at < 1000)) {
        p.t = rs.time;
        return;
      }
      const path = trackPath(track, rs.time, Math.min(this.now!.from, rs.time), this.now!.to);
      if (path) {
        this.pathSent = { track, until: path.until, t: rs.time, at: performance.now() };
        this.sent = "";
        this.engine.view({ ...path.spec, blend: 0 });
        return;
      }
    }
    this.pathSent = null;
    const spec = trackSpec(track, rs.time);
    const key = JSON.stringify(spec);
    if (spec.mode === "game") {
      // the game's custom camera on the player (track.ts planCustom): set once, and again when the client follows
      // another cycle
      if (key === this.sent && rs.follow === spec.player && rs.camera === "custom") return;
      this.sent = key;
      this.engine.view({ mode: "game" });
      this.engine.follow(spec.player);
      if (rs.camera !== "custom") this.engine.camera("custom");
      return;
    }
    if (key === this.sent) return;
    this.sent = key;
    // the custom camera's still views after it glide in (the engine's glide); the rest are set each frame, no glide
    this.engine.view({ ...spec, blend: this.still() ? 0 : spec.blend ?? 0 });
  }

  private camera(rs: ReplayState | null = this.engine.state()) {
    const now = this.now;
    if (!rs || rs.loading || !now) return;
    const alive = new Set(rs.players.filter((p) => p.alive).map((p) => p.id));
    // a segment with beats: its camera is set every frame (followTrack)
    if (now.track) return this.trackView(rs);
    const cam = reelShot(now.plan, rs.time, now.focus, alive, now.moments);
    if (!cam) return;
    const last = this.applied;
    const jumped = !!last && Math.abs(rs.time - last.t) > 1.5;
    const refollow = cam.kind === "follow" && rs.follow !== cam.player;
    this.applied = { key: cam.key, t: rs.time };
    if (last?.key === cam.key && !jumped && !refollow) return;
    if (cam.kind === "view") {
      if (this.engine.canView) this.engine.view({ ...cam.spec, blend: !last || jumped || this.still() ? 0 : cam.blend });
      return;
    }
    if (this.engine.canView) this.engine.view({ mode: "game" });
    this.engine.follow(cam.player);
    if (rs.camera !== "custom") this.engine.camera("custom");
  }
}

// Fisher-Yates on a copy
export function shuffled<T>(list: readonly T[], random: () => number = Math.random): T[] {
  const out = list.slice();
  for (let i = out.length - 1; i > 0; i--) {
    const j = Math.floor(random() * (i + 1));
    [out[i], out[j]] = [out[j], out[i]];
  }
  return out;
}
