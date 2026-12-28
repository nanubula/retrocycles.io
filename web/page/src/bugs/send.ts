// A bug report made and sent: the parts the page reads when the player opens the sheet (BugReport.tsx), the
// one screenshot of the game's canvas, and the POST through the platform client. The desktop client adds the game's own
// recent lines, GPU and release through the bridge (hostBugInfo); without an answer the report goes without them.
import type { Aa } from "../aa/types";
import { hostBugInfo, isDesktop, type HostBugInfo } from "../aa/host/interface";
import { hudStyle } from "../settings/hudStyle";
import { runningBuild } from "../platform/pageBuild";
import { PlatformError, sendBugReport } from "../platform/client";
import { platformState } from "../platform/session";
import { lagSent, lagSnapshots, readLagRing, recorder, screens, currentDisplay, record } from "./watch";
import { lagContext, ringEvents, sentUpTo } from "./lagLens";
import type { BugEvent } from "./recorder";
import { hostScreenSettings, reportSettingNames } from "./settings";
import { SCREENSHOT_MAX, buildReport, dataUrlBytes, fitBody, mergeEvents, type BugReportBody } from "./report";

// the settings a report sends (settings.ts) as the game has them now, the page's HUD style and the desktop
// game's screen (its refresh rate and swap interval)
export function readSettings(aa: Aa | null, host: HostBugInfo | null = null): Record<string, string> {
  const out: Record<string, string> = { "page.hudStyle": hudStyle(), ...hostScreenSettings(host?.screen) };
  if (!aa) return out;
  for (const name of reportSettingNames(Object.keys(out).length)) {
    try {
      const item = aa.getConfig(name);
      if (item) out[name] = item.value;
    } catch {
      // a setting this build lacks
    }
  }
  return out;
}

// the browser's name of the GPU the game draws with (the canvas's WebGL context); null where it says none
export function browserGpu(canvas: HTMLCanvasElement | null): string | null {
  if (!canvas || isDesktop()) return null;
  try {
    const gl = (canvas.getContext("webgl2") ?? canvas.getContext("webgl")) as WebGLRenderingContext | null;
    if (!gl) return null;
    const ext = gl.getExtension("WEBGL_debug_renderer_info");
    const name = ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER);
    return typeof name === "string" && name ? name.slice(0, 200) : null;
  } catch {
    return null;
  }
}

function nextFrame(): Promise<void> {
  return new Promise((resolve) => requestAnimationFrame(() => resolve()));
}

// one JPEG of the game's canvas, at most 400 KB. WebGL clears its picture once it is on the screen (no
// preserveDrawingBuffer): a copy taken in an animation frame after the game drew holds the picture, one taken after the
// browser showed it is empty. So frames are tried until one has something in it (a few; the last one else)
export async function captureCanvas(canvas: HTMLCanvasElement | null): Promise<string | null> {
  if (!canvas || isDesktop() || !canvas.width || !canvas.height) return null;
  const scale = Math.min(1, 1280 / canvas.width);
  const w = Math.max(1, Math.round(canvas.width * scale));
  const h = Math.max(1, Math.round(canvas.height * scale));
  const copy = document.createElement("canvas");
  copy.width = w;
  copy.height = h;
  const ctx = copy.getContext("2d", { willReadFrequently: true });
  if (!ctx) return null;
  for (let tries = 0; tries < 8; tries++) {
    await nextFrame();
    ctx.fillStyle = "#000";
    ctx.fillRect(0, 0, w, h);
    try {
      ctx.drawImage(canvas, 0, 0, w, h);
    } catch {
      return null;
    }
    if (hasPicture(ctx, w, h)) break;
  }
  for (const [q, s] of [[0.8, 1], [0.6, 1], [0.6, 0.75], [0.5, 0.5], [0.4, 0.35]] as const) {
    let url: string;
    if (s === 1) url = copy.toDataURL("image/jpeg", q);
    else {
      const small = document.createElement("canvas");
      small.width = Math.max(1, Math.round(w * s));
      small.height = Math.max(1, Math.round(h * s));
      small.getContext("2d")?.drawImage(copy, 0, 0, small.width, small.height);
      url = small.toDataURL("image/jpeg", q);
    }
    if (url.startsWith("data:image/jpeg;base64,") && dataUrlBytes(url) <= SCREENSHOT_MAX) return url;
  }
  return null;
}

// any pixel of a sparse grid brighter than near-black
function hasPicture(ctx: CanvasRenderingContext2D, w: number, h: number): boolean {
  const data = ctx.getImageData(0, 0, w, h).data;
  const step = Math.max(1, Math.floor((w * h) / 4000));
  for (let i = 0; i < w * h; i += step) {
    const o = i * 4;
    if (data[o] + data[o + 1] + data[o + 2] > 24) return true;
  }
  return false;
}

export interface ReportPlace {
  room: string | null; // the platform's room id (serverId) when the game is in one of ours
  server: string | null; // the address or the name of the server
}

// the report as it would go now: the recorder's events (and the desktop game's lines), the screenshot when asked for
export async function makeReport(aa: Aa | null, canvas: HTMLCanvasElement | null, text: string, place: ReportPlace, screenshot: string | null): Promise<BugReportBody> {
  const [host, ring] = await Promise.all([hostBugInfo(), readLagRing(aa)]);
  const saved = lagSnapshots(ring);
  let events: BugEvent[] = recorder.events();
  if (host) events = mergeEvents(events, host.lines.map((l) => ({ t: Number(l.t) || 0, k: "log" as const, m: String(l.m ?? "") })));
  else if (isDesktop()) events = mergeEvents(events, [{ t: Date.now(), k: "note", m: "the game's own lines did not come" }]);
  const d = currentDisplay(canvas);
  return fitBody(
    buildReport({
      text,
      client: {
        kind: isDesktop() ? "desktop" : "page",
        build: runningBuild() ?? "dev",
        release: host?.release ?? null,
        userAgent: navigator.userAgent,
        gpu: host?.gpu || browserGpu(canvas)
      },
      context: {
        at: new Date().toISOString(),
        screen: screens.current() || "-",
        room: place.room,
        server: place.server,
        unplanned: screens.unplanned(),
        game: lagContext(ring, saved)
      },
      display: { width: d.width, height: d.height, dpr: d.dpr, canvasWidth: d.canvasWidth, canvasHeight: d.canvasHeight, fullscreen: d.fullscreen },
      settings: readSettings(aa, host),
      events,
      screenshot,
      lag: ringEvents(ring, saved)
    })
  );
}

// how a send ended: the report's id, or why not in words the sheet says (BugReport.tsx)
export type SendResult = { ok: true; id: string } | { ok: false; why: "notOpen" | "tooBig" | "tooMany" | "network" | "failed" };

export async function sendReport(body: BugReportBody): Promise<SendResult> {
  const platform = platformState();
  if (platform.mode !== "platform") return { ok: false, why: "notOpen" };
  try {
    const answer = await sendBugReport(platform.apiUrl, body);
    const id = answer && typeof answer.id === "string" ? answer.id : "";
    if (!id) return { ok: false, why: "failed" };
    record("note", "bug report sent: " + id);
    lagSent(sentUpTo(body.events));
    return { ok: true, id };
  } catch (e) {
    if (e instanceof PlatformError) {
      if (e.status === 404) return { ok: false, why: "notOpen" };
      if (e.status === 413) return { ok: false, why: "tooBig" };
      if (e.status === 429) return { ok: false, why: "tooMany" };
      if (e.status === 0) return { ok: false, why: "network" };
    }
    return { ok: false, why: "failed" };
  }
}
