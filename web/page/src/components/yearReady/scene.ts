// The announcement on the grid: cycles write 2026 with their walls in the free part of the home screen, by the client's own replay player (a round
// that the page makes, year/drawn.ts). The camera starts low beside the first sign and rises until the number can be read. Loaded only when it plays.
import type { Aa } from "../../aa/types";
import type { ReplayEngine } from "../../platform/replay";
import { drawnFile } from "../../year/drawn";
import { beside, fitCam, writing } from "../../year/gridcharts";
import { mix, projector, type Cam, type V3 } from "../../year/math";
import { GAP, LANES, SIGNS, YEAR, type Pt } from "./sign";

export interface Area { l: number; r: number; t: number; b: number } // the free part, shares of the picture
export interface SceneHooks {
  veil(on: boolean, ms: number): void;
  begun(): void; // the cycles are in the picture
  up(): void; // the number stands: the words may come
  failed(): void;
}
// (the number is small on the floor, so its walls stand high in the picture)
const HIGH = 15, WRITE = 2.5, STAND = 2.75, RISE = 3.3, HOLD = 12, FADE = 320, LOAD_WAIT = 12000, LEAVE_WAIT = 3000, PITCH = 46, TURN = 17, WALL = 0.75;
const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));
const easeInOut = (t: number) => { t = Math.min(1, Math.max(0, t)); return t < 0.5 ? 4 * t ** 3 : 1 - (-2 * t + 2) ** 3 / 2; };

export class YearScene {
  private on = false;
  private loaded = false; // the round was given to the client
  private leaving: Promise<void> | null = null; // a stop that waits for the replay to leave the client
  private frame = 0;
  private cam: Cam | null = null;
  private last: Cam | null = null; // the reading view for `size`
  private size = "";
  private sound: string | null = null;
  private w = writing(YEAR, [250, 230], HIGH, 0.05, WRITE, "cyan", LANES, HIGH * GAP);

  constructor(private aa: Aa, private engine: ReplayEngine, private area: () => Area, private hooks: SceneHooks) {}

  async play(): Promise<void> {
    this.on = true;
    const live = () => this.on;
    try {
      const bytes = await drawnFile({ serial: 20261, cycles: this.w.cycles, length: HOLD });
      if (!live()) return;
      this.hooks.veil(true, FADE);
      await sleep(FADE);
      if (!live()) return;
      if (!this.engine.canView || !this.engine.load(bytes)) throw new Error("refused");
      this.loaded = true;
      const since = performance.now();
      for (;;) {
        if (!live()) return;
        const s = this.engine.state();
        if (s && !s.loading) break;
        if (performance.now() - since > LOAD_WAIT) throw new Error("the round did not come");
        await sleep(40);
      }
      this.engine.look({ namePx: -1 });
      this.engine.hud(false);
      const item = this.aa.getConfig("REPLAY_SOUND");
      if (item && item.value !== "0") { this.sound = item.value; this.aa.holdConfig?.("REPLAY_SOUND"); this.aa.setConfig("REPLAY_SOUND", "0"); }
      this.engine.seek(0);
      this.engine.speed(1);
      this.engine.play();
      let told = false, stood = 0;
      const step = () => {
        if (!live()) return;
        this.frame = requestAnimationFrame(step);
        const s = this.engine.state();
        if (!s || s.loading) return;
        // written: the round stands (a cycle in it cannot stop and would creep out of the number), the camera goes on by its own clock
        if (!stood && s.time >= STAND) { this.engine.pause(); stood = performance.now(); }
        const t = stood ? STAND + (performance.now() - stood) / 1000 : s.time;
        this.look(t);
        if (!told && t >= RISE - 0.35) { told = true; this.hooks.up(); }
      };
      step();
      await sleep(60);
      if (!live()) return;
      this.hooks.veil(false, 520);
      this.hooks.begun();
    } catch (e) {
      console.info("year announcement: no scene (" + String(e instanceof Error ? e.message : e) + ")");
      if (live()) this.hooks.failed();
    }
  }

  // the client given back, once the replay has left it: everybody who asks waits for the same end (homeReel/player.ts stop)
  stop(): Promise<void> {
    if (!this.on) return this.leaving ?? Promise.resolve();
    this.on = false;
    cancelAnimationFrame(this.frame);
    if (this.sound !== null) { this.aa.setConfig("REPLAY_SOUND", this.sound); this.aa.releaseConfig?.("REPLAY_SOUND"); this.sound = null; }
    if (!this.loaded) return Promise.resolve();
    // (the desktop client may not have said yet that the replay runs: then its next state says that it ended)
    const seen = this.engine.state() !== null;
    let ended = false;
    const off = this.aa.on("state", ((s: { state?: string }) => { if (s?.state && s.state !== "replay") ended = true; }) as never);
    this.engine.close();
    return (this.leaving = (async () => {
      const since = performance.now();
      while (performance.now() - since < LEAVE_WAIT && (this.aa.getState().state === "replay" || (!seen && !ended))) await sleep(20);
      off();
    })());
  }

  // the reading view for the window as it is now
  private fit(): { cam: Cam; w: number; h: number } {
    const w = window.innerWidth, h = Math.max(1, window.innerHeight), a = this.area(), size = [w, h, a.l, a.r, a.t, a.b].map((v) => v.toFixed(3)).join();
    if (size !== this.size || !this.last) { this.size = size; this.last = fitCam(this.w.box, w, h, PITCH, TURN, a); }
    return { cam: this.last, w, h };
  }

  private look(t: number): void {
    const to = this.fit().cam, b = this.w.box, q = easeInOut(t / RISE);
    // low beside the first sign, along the number; then up. Read from there, it still comes a little nearer
    const low: Cam = { eye: [b.x0 + HIGH * 0.1, b.y0 - HIGH * 0.95, HIGH * 0.2], target: [b.x0 + (b.x1 - b.x0) * 0.46, b.y0 + HIGH * 0.55, 0.6], fov: 74 };
    const lift = Math.sin(Math.PI * q) * HIGH * 0.2, near = 1 - 0.035 * Math.min(1, Math.max(0, (t - RISE) / 14));
    const v = (p: V3, r: V3): V3 => [mix(p[0], r[0], q), mix(p[1], r[1], q), mix(p[2], r[2], q)];
    const target = v(low.target, to.target), eye = v(low.eye, to.eye);
    this.cam = { target, eye: [target[0] + (eye[0] - target[0]) * near, target[1] + (eye[1] - target[1]) * near, target[2] + (eye[2] + lift - target[2]) * near], fov: mix(low.fov, to.fov, q) };
    this.engine.view({ mode: "pose", eye: this.cam.eye, target: this.cam.target, fov: this.cam.fov, blend: 0 });
  }

  // where the number stands in the picture: its box, in px (null: not yet)
  box(): { left: number; top: number; right: number; bottom: number } | null {
    if (!this.last) return null;
    const { cam, w, h } = this.fit(), to = projector(cam, w, h), b = this.w.box;
    const p = [[b.x0, b.y0], [b.x1, b.y0], [b.x0, b.y1], [b.x1, b.y1]].map(([x, y]) => to(x!, y!, 0)).filter((v) => v !== null);
    return p.length < 4 ? null : { left: Math.min(...p.map((v) => v[0])), right: Math.max(...p.map((v) => v[0])), top: Math.min(...p.map((v) => v[1])), bottom: Math.max(...p.map((v) => v[1])) };
  }

  // the walls of a sign as lines on the screen, one a lane; tight 0: as they stand, 1: all on the sign's one line
  lanes(sign: number, tight: number): Pt[][] {
    if (!this.cam) return [];
    const to = projector(this.cam, window.innerWidth, window.innerHeight), b = this.w.box;
    const way = SIGNS[sign]!.map(([x, y]): Pt => [b.x0 + x * HIGH, b.y0 + y * HIGH]);
    return Array.from({ length: LANES }, (_, k) => beside(way, (k - (LANES - 1) / 2) * HIGH * GAP * (1 - tight)).map(([x, y]): Pt => to(x, y, WALL) ?? [0, 0]));
  }
}
