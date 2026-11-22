// A clip as a video file, made in the browser: no server does any work, and the picture is what this device
// draws. Only the game's picture is in the video (the names over the cycles are the game's): the page's layers (the
// score bar, the feed) are not. The watermark (clipMark.ts) is on every frame, at the bottom right.
// - Clips v2, frame by frame (renderVideo): the game's canvas is set to the video's size (larger than the screen for
//   1440p on a 1080p screen: drawn at that size, never scaled up; the viewer hides it behind a veil meanwhile), the graphics to the High
//   quality at full resolution (Replay.tsx through the engine's render()), and the client's clock is the page's: its
//   animation frames and performance.now() are held here, and each frame of the video is one frame of the game 1/60 s
//   after the one before, whatever time it takes to draw and encode. Each frame is copied out of the game's canvas
//   in the same task in which the game drew it (the WebGL canvas keeps no drawing buffer after it is shown) and
//   encoded with WebCodecs (mediabunny): H.264 in MP4, else VP9 / VP8 / AV1 in WebM. The page's clock never runs
//   ahead of the real one, so the game sees no jump back when it is given back.
// - Where WebCodecs is missing, the Clips v1 way (recordCanvas): the canvas is recorded with MediaRecorder while the
//   viewer plays the window once at real time, into 1280 x 720.

import { drawMark, loadMarkFont } from "./clipMark";
import { desktopVideo, desktopVideoSupport } from "./desktopVideo";
import { RES_SPEC, VIDEO_FPS, VIDEO_RES, videoBitrate, type VideoChoice, type VideoRes } from "./clipsModel";

// ---- frame by frame (WebCodecs) ----------------------------------------------------------------------

export function canRenderVideo(): boolean {
  // the desktop client draws and encodes in the game (desktopVideo.ts)
  if (desktopVideo()) return true;
  return typeof VideoEncoder !== "undefined" && typeof VideoFrame !== "undefined";
}

// the resolutions this browser encodes at 60 fps: H.264 (MP4) where it encodes any of them, else VP9 / VP8 / AV1 (WebM).
// Asked once (VideoEncoder.isConfigSupported); null: none
let support: Promise<Record<VideoRes, boolean> | null> | null = null;
const AVC = "avc1.640033"; // High profile, level 5.1: up to 2560 x 1440 at 60 fps
const OTHERS = ["vp09.00.51.08", "vp8", "av01.0.12M.08"];
export function videoSupport(): Promise<Record<VideoRes, boolean> | null> {
  if (desktopVideo()) return desktopVideoSupport();
  if (!canRenderVideo()) return Promise.resolve(null);
  support ??= (async () => {
    const ok = async (codec: string, res: VideoRes) => {
      const { w, h, ceiling } = RES_SPEC[res];
      try {
        return (await VideoEncoder.isConfigSupported({ codec, width: w, height: h, framerate: VIDEO_FPS, bitrate: ceiling })).supported === true;
      } catch {
        return false;
      }
    };
    // 2160p is the desktop client's (clipsModel.ts)
    const browserRes = VIDEO_RES.filter((r) => r !== "2160p");
    const out = { "2160p": false } as Record<VideoRes, boolean>;
    for (const r of browserRes) out[r] = await ok(AVC, r);
    if (!browserRes.some((r) => out[r])) for (const r of browserRes) out[r] = (await Promise.all(OTHERS.map((c) => ok(c, r)))).some(Boolean);
    return VIDEO_RES.some((r) => out[r]) ? out : null;
  })();
  return support;
}

export interface RenderJob {
  canvas: HTMLCanvasElement; // the game's
  video: VideoChoice;
  seconds: number; // the window's length
  // the clock at the window's start, paused (called with the page's clock on); then play() starts it
  seek(): void;
  play(): void;
  onFrame(done: number, total: number): void;
  cancelled(): boolean;
}

export interface RenderedVideo {
  blob: Blob;
  ext: string;
}

export class VideoCancelled extends Error {}
export class NoVideoHere extends Error {}

const FRAME_MS = 1000 / VIDEO_FPS;
const realFrame = () => new Promise<void>((r) => window.requestAnimationFrame(() => r()));

// the client's frames and clock, held by the page while a video is drawn
function holdClock() {
  const raf = window.requestAnimationFrame;
  const caf = window.cancelAnimationFrame;
  const now = performance.now;
  const realNow = now.bind(performance);
  let queue: { id: number; cb: FrameRequestCallback }[] = [];
  let next = 1;
  let clock = realNow();
  window.requestAnimationFrame = (cb: FrameRequestCallback) => {
    const id = next++;
    queue.push({ id, cb });
    return id;
  };
  window.cancelAnimationFrame = (id: number) => {
    queue = queue.filter((x) => x.id !== id);
  };
  performance.now = () => clock;
  return {
    // one frame of the game, FRAME_MS after the last; never ahead of the real clock
    async step() {
      clock += FRAME_MS;
      const ahead = clock - realNow();
      if (ahead > 0) await new Promise((r) => window.setTimeout(r, ahead));
      const due = queue;
      queue = [];
      for (const x of due) {
        try {
          x.cb(clock);
        } catch (err) {
          console.error(err);
        }
      }
    },
    release() {
      window.requestAnimationFrame = raf;
      window.cancelAnimationFrame = caf;
      performance.now = now;
      // the frames asked for while the clock was held: on the browser's next one
      for (const x of queue) raf(x.cb);
      queue = [];
    }
  };
}

// the game's canvas at the video's size (its backing store is the CSS size times the device pixel ratio, at most 2):
// until undone, the page's layout does not size it
async function sizeCanvas(canvas: HTMLCanvasElement, w: number, h: number): Promise<() => void> {
  const was = canvas.style.cssText;
  const ratio = Math.min(window.devicePixelRatio || 1, 2);
  canvas.style.right = "auto";
  canvas.style.bottom = "auto";
  canvas.style.width = w / ratio + "px";
  canvas.style.height = h / ratio + "px";
  for (let i = 0; i < 90 && (Math.abs(canvas.width - w) > 2 || Math.abs(canvas.height - h) > 2); i++) await realFrame();
  // and a few frames drawn at that size before the first one is kept
  for (let i = 0; i < 3; i++) await realFrame();
  return () => {
    canvas.style.cssText = was;
  };
}

export async function renderVideo(job: RenderJob): Promise<RenderedVideo> {
  const mb = await import("mediabunny");
  const { w, h } = RES_SPEC[job.video.res];
  let bitrate = videoBitrate(job.video, job.seconds);
  // MP4 (H.264) where the browser encodes it, else WebM
  let format: InstanceType<typeof mb.Mp4OutputFormat> | InstanceType<typeof mb.WebMOutputFormat> = new mb.Mp4OutputFormat({ fastStart: "in-memory" });
  let codec = await mb.getFirstEncodableVideoCodec(["avc"], { width: w, height: h, bitrate });
  // no limit at a bitrate the encoder refuses: the capped choices' ceiling
  if (!codec && bitrate > RES_SPEC[job.video.res].ceiling) {
    bitrate = RES_SPEC[job.video.res].ceiling;
    codec = await mb.getFirstEncodableVideoCodec(["avc"], { width: w, height: h, bitrate });
  }
  if (!codec) {
    format = new mb.WebMOutputFormat();
    codec = await mb.getFirstEncodableVideoCodec(["vp9", "vp8", "av1"], { width: w, height: h, bitrate });
  }
  if (!codec) throw new NoVideoHere();
  if (job.cancelled()) throw new VideoCancelled();

  const out = document.createElement("canvas");
  out.width = w;
  out.height = h;
  const g = out.getContext("2d", { alpha: false }) as CanvasRenderingContext2D;
  g.fillStyle = "#000";
  g.fillRect(0, 0, w, h);
  await loadMarkFont().catch(() => {});

  const output = new mb.Output({ format, target: new mb.BufferTarget() });
  const source = new mb.CanvasSource(out, { codec, bitrate, bitrateMode: "variable", keyFrameInterval: 2, latencyMode: "quality" });
  output.addVideoTrack(source, { frameRate: VIDEO_FPS });

  const unsize = await sizeCanvas(job.canvas, w, h);
  const clock = holdClock();
  const total = Math.max(1, Math.round(job.seconds * VIDEO_FPS));
  try {
    await output.start();
    // the window's start: the seek is built in the game's next frame, then a few frames settle the camera
    job.seek();
    for (let i = 0; i < 4; i++) await clock.step();
    job.play();
    for (let i = 0; i < total; i++) {
      if (job.cancelled()) throw new VideoCancelled();
      await clock.step();
      // the frame the game has just drawn, before the browser shows it (and drops it)
      const c = job.canvas;
      g.drawImage(c, ...fit(c.width, c.height, w, h));
      drawMark(g, w, h, "br");
      await source.add(i / VIDEO_FPS, 1 / VIDEO_FPS);
      if (i % 6 === 5 || i === total - 1) job.onFrame(i + 1, total);
    }
    await output.finalize();
  } catch (err) {
    await output.cancel().catch(() => {});
    throw err;
  } finally {
    clock.release();
    unsize();
  }
  const buf = output.target.buffer;
  if (!buf) throw new Error("no video data");
  return { blob: new Blob([buf], { type: format.mimeType }), ext: format.fileExtension.replace(/^\./, "") };
}

// where the game's picture goes in a W x H frame: filled when its shape is near, else whole on black
function fit(sw: number, sh: number, W: number, H: number): [number, number, number, number, number, number, number, number] {
  const r = sw / sh;
  const want = W / H;
  if (r > 1.3 && r < 2.4) {
    // cover: cut the long side
    if (r > want) {
      const w = sh * want;
      return [(sw - w) / 2, 0, w, sh, 0, 0, W, H];
    }
    const h = sw / want;
    return [0, (sh - h) / 2, sw, h, 0, 0, W, H];
  }
  // contain: the whole picture with bars
  const s = Math.min(W / sw, H / sh);
  const w = sw * s;
  const h = sh * s;
  return [0, 0, sw, sh, (W - w) / 2, (H - h) / 2, w, h];
}

// ---- at real time (MediaRecorder), where WebCodecs is missing ------------------------------------------
// The game's captureStream() takes each frame as the browser shows it: that stream plays in a video element, and each
// of its frames is drawn into a 1280 x 720 canvas (the picture filled to 16:9, a little cut from the long side) with
// the watermark, whose own stream is recorded at 60 fps.

export interface VideoFormat {
  mime: string;
  ext: "mp4" | "webm";
}

export const VIDEO_W = 1280;
export const VIDEO_H = 720;
const BITS = 8_000_000;

const CANDIDATES: VideoFormat[] = [
  { mime: "video/mp4;codecs=avc1.640028", ext: "mp4" },
  { mime: "video/mp4;codecs=avc1", ext: "mp4" },
  { mime: "video/mp4", ext: "mp4" },
  { mime: "video/webm;codecs=vp9", ext: "webm" },
  { mime: "video/webm;codecs=vp8", ext: "webm" },
  { mime: "video/webm", ext: "webm" }
];

// the first format this browser records; null: no video here
export function videoFormat(): VideoFormat | null {
  if (typeof MediaRecorder === "undefined" || typeof HTMLCanvasElement === "undefined" || !("captureStream" in HTMLCanvasElement.prototype)) return null;
  return CANDIDATES.find((f) => MediaRecorder.isTypeSupported(f.mime)) ?? null;
}

export interface CanvasRecorder {
  ready: Promise<void>; // the first frame is in: start the clock now
  stop(): Promise<Blob>; // the file
  cancel(): void;
}

export function recordCanvas(canvas: HTMLCanvasElement, format: VideoFormat): CanvasRecorder {
  const source = canvas.captureStream(VIDEO_FPS);
  const video = document.createElement("video");
  video.muted = true;
  video.playsInline = true;
  video.srcObject = source;
  const out = document.createElement("canvas");
  out.width = VIDEO_W;
  out.height = VIDEO_H;
  const g = out.getContext("2d", { alpha: false }) as CanvasRenderingContext2D;
  g.fillStyle = "#000";
  g.fillRect(0, 0, VIDEO_W, VIDEO_H);
  const stream = out.captureStream(VIDEO_FPS);
  const recorder = new MediaRecorder(stream, { mimeType: format.mime, videoBitsPerSecond: BITS });
  const chunks: Blob[] = [];
  recorder.ondataavailable = (e) => e.data.size && chunks.push(e.data);
  let raf = 0;
  let ended = false;
  const draw = () => {
    if (ended) return;
    if (video.videoWidth && video.videoHeight) {
      g.drawImage(video, ...fit(video.videoWidth, video.videoHeight, VIDEO_W, VIDEO_H));
      drawMark(g, VIDEO_W, VIDEO_H, "br");
    }
    raf = requestAnimationFrame(draw);
  };
  const end = () => {
    ended = true;
    cancelAnimationFrame(raf);
    video.pause();
    video.srcObject = null;
    for (const tr of [...source.getTracks(), ...stream.getTracks()]) tr.stop();
  };
  const ready = (async () => {
    await loadMarkFont().catch(() => {});
    await video.play();
    // the first frame of the game's picture
    for (let i = 0; i < 60 && !video.videoWidth; i++) await new Promise((r) => requestAnimationFrame(r));
    draw();
    recorder.start(250);
  })();
  return {
    ready,
    stop: () =>
      new Promise<Blob>((resolve, reject) => {
        if (recorder.state === "inactive") {
          end();
          reject(new Error("not recording"));
          return;
        }
        recorder.onstop = () => {
          end();
          resolve(new Blob(chunks, { type: format.mime.split(";")[0] }));
        };
        recorder.stop();
      }),
    cancel: () => {
      recorder.onstop = null;
      if (recorder.state !== "inactive") recorder.stop();
      end();
    }
  };
}
