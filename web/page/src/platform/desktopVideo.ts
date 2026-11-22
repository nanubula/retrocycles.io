// A clip's video made by the desktop client: the browser makes it with WebCodecs
// (clipVideo.ts), the desktop client in the game itself, with the GPU's encoder (Media Foundation on Windows). The page
// asks with the same choices and numbers (clipsModel.ts: the size, the bitrate from the limit and the length) and the
// watermark drawn by clipMark.ts at the video's size, as a picture; the game draws the replay frame by frame, 1/60 s
// apart, and writes the MP4 file. The page then asks to save it: the system's Save dialog, in the Videos folder.
// 2160p only here, and only where the GPU's encoder takes it.
// The messages go in the page's order with the replay's calls (aa/host/desktop.ts send); the answers come as
// _video, _videoSupport and _videoSaved.
import { isDesktop } from "../aa/host/interface";
import { drawMark, loadMarkFont } from "./clipMark";
import { RES_SPEC, VIDEO_FPS, VIDEO_RES, videoBitrate, type VideoChoice, type VideoRes } from "./clipsModel";

interface HostBridge {
  addEventListener(type: "message", fn: (e: { data: unknown }) => void): void;
}

type Progress = { phase: "recording"; done: number; total: number };
type Finished = { phase: "done"; bytes: number; encoder?: string; seconds?: number } | { phase: "failed"; why: string } | { phase: "cancelled" };

let progressFn: ((p: Progress) => void) | null = null;
let finishFn: ((f: Finished) => void) | null = null;
let supportFn: ((s: Record<string, boolean>) => void) | null = null;
let savedFn: ((result: string) => void) | null = null;

// (Settings asks for the support table before the bridge is up: the message waits for it)
function send(...args: unknown[]): void {
  const host = (window as unknown as { __rcDesktop?: { send?(...a: unknown[]): void } }).__rcDesktop;
  if (host?.send) host.send(...args);
  else if (host) window.setTimeout(() => send(...args), 250);
}

if (isDesktop()) {
  (window as unknown as { chrome: { webview: HostBridge } }).chrome.webview.addEventListener("message", (e) => {
    const text = String(e.data);
    const at = text.indexOf("\n");
    const type = at < 0 ? text : text.slice(0, at);
    if (type !== "_video" && type !== "_videoSupport" && type !== "_videoSaved") return;
    const data = JSON.parse(at < 0 ? "{}" : text.slice(at + 1));
    if (type === "_videoSupport") supportFn?.(data);
    else if (type === "_videoSaved") savedFn?.(String(data.result));
    else if (data.phase === "recording") progressFn?.(data);
    else finishFn?.(data);
  });
}

// the desktop client makes the videos (no canvas of the game in this page)
export function desktopVideo(): boolean {
  return isDesktop();
}

// the resolutions the game writes at 60 fps here; the browser's support table's shape. Asked once; null: none
let support: Promise<Record<VideoRes, boolean> | null> | null = null;
export function desktopVideoSupport(): Promise<Record<VideoRes, boolean> | null> {
  support ??= new Promise((resolve) => {
    // a game that never answers (a build without the video writer's answer) means no video, not a wait forever; the
    // next ask tries again
    const late = window.setTimeout(() => {
      supportFn = null;
      support = null;
      resolve(null);
    }, 10000);
    supportFn = (s) => {
      window.clearTimeout(late);
      supportFn = null;
      const out = {} as Record<VideoRes, boolean>;
      for (const r of VIDEO_RES) out[r] = s[r] === true;
      resolve(VIDEO_RES.some((r) => out[r]) ? out : null);
    };
    // each size at its highest bitrate (no limit); 2160p only with the GPU's encoder
    send("host_video_probe", JSON.stringify(VIDEO_RES.map((r) => ({ res: r, w: RES_SPEC[r].w, h: RES_SPEC[r].h, bitrate: RES_SPEC[r].free, hardwareOnly: r === "2160p" }))));
  });
  return support;
}

// the watermark at the video's size, cut to its pixels: {x, y, w, h, rgba} (base64, not premultiplied)
async function markPicture(w: number, h: number): Promise<{ x: number; y: number; w: number; h: number; rgba: string } | null> {
  await loadMarkFont().catch(() => {});
  const canvas = document.createElement("canvas");
  canvas.width = w;
  canvas.height = h;
  const g = canvas.getContext("2d", { willReadFrequently: true });
  if (!g) return null;
  drawMark(g, w, h, "br");
  const all = g.getImageData(0, 0, w, h).data;
  let x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++)
      if (all[(y * w + x) * 4 + 3]) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
  if (x1 < 0) return null;
  const cut = g.getImageData(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
  let text = "";
  for (let i = 0; i < cut.data.length; i += 0x8000) text += String.fromCharCode(...cut.data.subarray(i, i + 0x8000));
  return { x: x0, y: y0, w: cut.width, h: cut.height, rgba: btoa(text) };
}

export class DesktopVideoFailed extends Error {}
export class DesktopVideoCancelled extends Error {}

export interface DesktopJob {
  video: VideoChoice;
  from: number; // the window, seconds from the round's start
  seconds: number;
  onFrame(done: number, total: number): void;
}

// the video of the replay that plays: resolves with its size in bytes once the file is written
export async function renderDesktopVideo(job: DesktopJob): Promise<number> {
  const { w, h } = RES_SPEC[job.video.res];
  const mark = await markPicture(w, h);
  return new Promise<number>((resolve, reject) => {
    progressFn = (p) => job.onFrame(p.done, p.total);
    finishFn = (f) => {
      progressFn = finishFn = null;
      if (f.phase === "done") {
        console.info("desktop video: " + f.bytes + " bytes in " + (f.seconds ?? 0).toFixed(1) + " s, " + (f.encoder ?? ""));
        resolve(f.bytes);
      } else if (f.phase === "cancelled") reject(new DesktopVideoCancelled());
      else reject(new DesktopVideoFailed(f.why));
    };
    send("host_video_start", JSON.stringify({ w, h, fps: VIDEO_FPS, bitrate: videoBitrate(job.video, job.seconds), from: job.from, seconds: job.seconds, mark }));
  });
}

export function cancelDesktopVideo(): void {
  send("host_video_cancel");
}

// the file the game wrote, to where the player chooses (the Save dialog, the Videos folder, this name)
export function saveDesktopVideo(name: string): Promise<"saved" | "cancelled" | "failed"> {
  return new Promise((resolve) => {
    savedFn = (result) => {
      savedFn = null;
      resolve(result === "saved" || result === "cancelled" ? result : "failed");
    };
    send("host_video_save", name);
  });
}
