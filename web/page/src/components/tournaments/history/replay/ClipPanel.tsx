// The viewer's CLIP panel:
// over the dock at the right, where Settings opens, in the same panel idiom. The window is set on the
// timeline (its two handles); the panel says the window, the camera, a title, SAVE (signed out: one line
// and SIGN IN), then the link with COPY LINK, and DOWNLOAD VIDEO.
// - The camera (Clips v2, one for the whole clip): FOLLOW a player, chosen in the list of the round's players by
//   team (the cycle on camera when the panel opened, else the first); AUTO, the viewer's auto camera; FREE, the free
//   camera flown to a view (its keys in one line) that is saved as it stands. FOLLOW with "Use my own camera" on says
//   in one line that the clip keeps the maker's camera settings (clipsModel.ts ClipView). PLAYER'S VIEW: a
//   player's own camera, only offered where the round has a view; the list then has only the players with one. On the
//   maker themself, the line says that publishing shares their view in this clip (the platform gives it to anyone
//   with the link, for the clip's window only).
// The preview loops the window while the panel is open (Replay.tsx). Nothing here talks to the platform.
import { useEffect, useRef, useState, type CSSProperties } from "react";
import { clockText } from "../../../../platform/history";
import { num, t, type PlainKey } from "../../../../i18n";
import { TITLE_MAX, VIDEO_LIMITS, betterRes, offeredRes, clipSeconds, videoBytes, type ClipCam, type ClipWindow, type VideoChoice, type VideoLimit, type VideoRes } from "../../../../platform/clipsModel";
import { Glyph } from "./parts";

import { comboLabel, isCombo } from "../../../../platform/clipKey";
import { desktopVideo } from "../../../../platform/desktopVideo";

export type ClipSave = { state: "draft" } | { state: "saving" } | { state: "saved"; link: string } | { state: "failed"; why: "signIn" | "gone" | "tooLarge" | "failed" };

export type VideoState = { phase: "recording"; done: number; total: number } | { phase: "saving" } | { phase: "done"; bytes?: number } | { phase: "failed"; why: "browser" | "failed" } | null;

export const LIMIT_WORD: Record<VideoLimit, PlainKey> = { "10": "clip.v.under10", "100": "clip.v.under100", none: "clip.v.noLimit" };

const CAM_WORD: Record<ClipCam, PlainKey> = {
  follow: "clip.cam.follow",
  view: "clip.cam.view",
  auto: "clip.cam.auto",
  spot: "clip.cam.free"
};

// FOLLOW's list: a team, its colour and its players in their cycles' colours
export interface ClipTeam {
  key: string;
  name: string;
  colour: string;
  players: { id: number; name: string; colour: string }[];
}

// a duration in seconds as the panel says it: "12 s", "0.5 s"
export function secondsWord(s: number): string {
  return t("clip.seconds", { n: num(Math.round(s * 10) / 10) });
}

interface ClipPanelProps {
  win: ClipWindow;
  cam: ClipCam;
  cams: readonly ClipCam[];
  onCam(c: ClipCam): void;
  teams: ClipTeam[];
  follow: number | null; // FOLLOW's or PLAYER'S VIEW's player
  viewIds?: readonly number[]; // the players whose own view the round has (PLAYER'S VIEW lists only them)
  ownCam?: boolean; // FOLLOW keeps the maker's own camera settings
  ownPov?: boolean; // PLAYER'S VIEW on the maker themself: publishing shares their view in this clip
  onFollow(id: number): void;
  title: string;
  onTitle(v: string): void;
  save: ClipSave;
  canSave: boolean; // false: no clips on the platform, the panel makes videos only
  signedIn: boolean;
  names: boolean; // the clip shows other players' names to anyone with the link (room and device rounds)
  onSave(): void;
  onSignIn(): void;
  onCopy(): Promise<boolean>;
  onStart(): void; // the preview from the window's start
  video: VideoState;
  canVideo: boolean;
  videoChoice: VideoChoice | null; // null: no choice (the real-time recorder)
  videoSupport: Record<VideoRes, boolean> | null; // the resolutions this browser encodes (null: not known yet)
  onVideoChoice(c: VideoChoice): void;
  onVideo(): void;
  onCancelVideo(): void;
  onNew(): void; // after a save: another clip
  onClose(): void;
  clipKey: string | null; // the clip key (it closes the panel too)
}

export function ClipPanel(p: ClipPanelProps) {
  const len = clipSeconds(p.win);
  const [copied, setCopied] = useState(false);
  const field = useRef<HTMLInputElement>(null);
  useEffect(() => {
    if (!copied) return;
    const timer = window.setTimeout(() => setCopied(false), 2200);
    return () => window.clearTimeout(timer);
  }, [copied]);
  const saved = p.save.state === "saved" ? p.save.link : null;
  const busy = p.save.state === "saving";
  const recording = p.video?.phase === "recording" || p.video?.phase === "saving";
  return (
    <section className="rp-clip" role="group" aria-label={t("clip.panel")} onKeyDown={(e) => e.key !== "Escape" && !isCombo(e, p.clipKey) && e.stopPropagation()}>
      <header className="rp-clip-head">
        <h2 className="rp-clip-h">{t("clip.head")}</h2>
        <span className="rp-clip-len">{secondsWord(len)}</span>
        <button type="button" className="rp-clip-range" onClick={p.onStart} data-tip={t("clip.fromStart")}>
          {t("clip.range", { from: clockText(p.win.from), to: clockText(p.win.to) })}
        </button>
        <button type="button" className="rp-icon-btn is-small rp-clip-x" onClick={p.onClose} aria-label={t("clip.close")} aria-keyshortcuts={p.clipKey ?? undefined} data-tip={t("clip.close") + (p.clipKey ? "  " + comboLabel(p.clipKey) : "")}>
          <Glyph name="close" />
        </button>
      </header>

      {!saved && (
        <div className="rp-clip-group">
          <p className="rp-msub">{t("clip.camera")}</p>
          <div className="rp-seg rp-clip-cams" role="radiogroup" aria-label={t("clip.camera")}>
            {p.cams.map((c) => (
              <button key={c} type="button" role="radio" aria-checked={p.cam === c} className={"rp-seg-btn" + (p.cam === c ? " is-on" : "")} onClick={() => p.onCam(c)}>
                {t(CAM_WORD[c])}
              </button>
            ))}
          </div>
          {(p.cam === "follow" || p.cam === "view") && p.teams.length > 0 && (
            <div className="rp-clip-who" role="radiogroup" aria-label={t("clip.player")}>
              {(p.cam === "view" ? p.teams.map((g) => ({ ...g, players: g.players.filter((x) => p.viewIds?.includes(x.id)) })).filter((g) => g.players.length) : p.teams).map((g) => (
                <div key={g.key} className="rp-clip-team" style={{ "--side": g.colour } as CSSProperties}>
                  <span className="rp-clip-team-h">{g.name}</span>
                  {g.players.map((x) => (
                    <button
                      key={x.id}
                      type="button"
                      role="radio"
                      aria-checked={p.follow === x.id}
                      className={"rp-clip-player" + (p.follow === x.id ? " is-on" : "")}
                      style={{ "--who": x.colour } as CSSProperties}
                      onClick={() => p.onFollow(x.id)}
                    >
                      <i className="rp-swatch is-small" aria-hidden="true" />
                      {x.name}
                    </button>
                  ))}
                </div>
              ))}
            </div>
          )}
          {p.cam === "follow" && p.ownCam && <p className="rp-msay">{t("clip.ownCam")}</p>}
          {p.cam === "view" && <p className="rp-msay">{t(p.ownPov ? "clip.viewOwnSay" : "clip.viewSay")}</p>}
          {p.cam === "spot" && (
            <p className="rp-clip-fly">
              <span className="rp-kc">W A S D</span>
              {t("clip.fly.move")}
              <span className="rp-kc">E  Q</span>
              {t("clip.fly.up")}
              <span className="rp-kc">{t("clip.fly.drag")}</span>
              {t("clip.fly.look")}
            </p>
          )}
        </div>
      )}

      {!saved && (
        <label className="rp-clip-group rp-clip-title">
          <span className="rp-msub">{t("clip.title")}</span>
          <input
            type="text"
            value={p.title}
            maxLength={TITLE_MAX}
            placeholder={t("clip.titlePlaceholder")}
            spellCheck={false}
            autoComplete="off"
            disabled={busy}
            onChange={(e) => p.onTitle(e.target.value)}
            onKeyDown={(e) => {
              if (e.key === "Escape") {
                e.preventDefault();
                e.stopPropagation();
                p.onClose();
              } else if (e.key === "Enter" && p.canSave && p.signedIn && !busy) {
                e.preventDefault();
                p.onSave();
              }
            }}
          />
        </label>
      )}

      {saved ? (
        <div className="rp-clip-group rp-clip-saved">
          <p className="rp-clip-done">{t("clip.saved")}</p>
          <p className="rp-clip-note">{p.names ? t("clip.savedSayNames") : t("clip.savedSay")}</p>
          <div className="rp-clip-link">
            <input ref={field} readOnly value={saved} aria-label={t("clip.link")} onFocus={(e) => e.currentTarget.select()} spellCheck={false} />
            <button
              type="button"
              className={"rp-clip-btn is-main" + (copied ? " is-done" : "")}
              aria-live="polite"
              onClick={() =>
                void p.onCopy().then((ok) => {
                  if (ok) setCopied(true);
                  else field.current?.select();
                })
              }
            >
              <Glyph name={copied ? "check" : "share"} />
              {copied ? t("clip.copied") : t("clip.copy")}
            </button>
          </div>
        </div>
      ) : !p.canSave ? null : !p.signedIn ? (
        <div className="rp-clip-group rp-clip-sign">
          <p className="rp-clip-note">{t("clip.signInSay")}</p>
          <button type="button" className="rp-clip-btn" onClick={p.onSignIn}>
            {t("clip.signIn")}
          </button>
        </div>
      ) : (
        <div className="rp-clip-group">
          {p.save.state === "failed" && (
            <p className="rp-clip-fail" role="alert">
              {t(p.save.why === "gone" ? "clip.failGone" : p.save.why === "tooLarge" ? "clip.failLarge" : p.save.why === "signIn" ? "clip.signInSay" : "clip.fail")}
            </p>
          )}
          {p.save.state === "failed" && p.save.why === "signIn" ? (
            <button type="button" className="rp-clip-btn" onClick={p.onSignIn}>
              {t("clip.signIn")}
            </button>
          ) : (
            <button type="button" className="rp-clip-btn is-main is-wide" onClick={p.onSave} disabled={busy}>
              {busy ? t("clip.saving") : t("clip.save")}
            </button>
          )}
        </div>
      )}

      {p.canVideo && (
        <VideoLine video={p.video} choice={p.videoChoice} support={p.videoSupport} onChoice={p.onVideoChoice} onVideo={p.onVideo} onCancel={p.onCancelVideo} seconds={len} />
      )}

      {saved && (
        <div className="rp-clip-foot">
          <button type="button" className="rp-clip-btn is-quiet" onClick={p.onNew} disabled={recording}>
            {t("clip.new")}
          </button>
        </div>
      )}
    </section>
  );
}

// a file's size as the line says it: "12.4 MB", "610 MB", "1.2 GB"
function megabytes(bytes: number): string {
  if (bytes >= 1e9) return t("clip.v.gb", { n: num(Math.round(bytes / 1e8) / 10) });
  if (bytes >= 1e7) return t("clip.v.mb", { n: num(Math.round(bytes / 1e6)) });
  return t("clip.v.mb", { n: num(Math.max(0.1, Math.round(bytes / 100_000) / 10)) });
}

export interface VideoLineProps {
  video: VideoState;
  choice: VideoChoice | null;
  support: Record<VideoRes, boolean> | null;
  onChoice(c: VideoChoice): void;
  onVideo(): void;
  onCancel(): void;
  seconds: number;
  headed?: boolean; // the panel around it has the head
}

// the video's resolution (a resolution this browser cannot encode is greyed, one line says why) and its size limit
// (where the limit leaves the resolution too few bits for the clip's length, one line and USE <lower> switch it down;
// nothing changes alone), DOWNLOAD VIDEO, then the line while it is made (the seconds done, CANCEL), then what came of it
export function VideoLine({ video, choice, support, onChoice, onVideo, onCancel, seconds, headed = false }: VideoLineProps) {
  const better = choice ? betterRes(choice, seconds, (r) => !support || support[r]) : null;
  const offered = offeredRes(support);
  const desktop = desktopVideo();
  if (video?.phase === "recording" || video?.phase === "saving") {
    const pct = video.phase === "recording" ? Math.min(100, (video.done / Math.max(0.1, video.total)) * 100) : 100;
    return (
      <div className="rp-clip-group rp-video is-on" role="status">
        <div className="rp-video-row">
          <span className="rp-video-say">{video.phase === "recording" ? t("clip.v.recording", { done: num(Math.floor(video.done)), total: num(Math.round(video.total)) }) : t("clip.v.saving")}</span>
          <button type="button" className="rp-clip-btn is-quiet" onClick={onCancel} disabled={video.phase === "saving"}>
            {t("clip.v.cancel")}
          </button>
        </div>
        <span className="rp-video-bar" aria-hidden="true">
          <i style={{ width: pct + "%" }} />
        </span>
        <p className="rp-clip-note">{t(desktopVideo() ? "clip.v.keepOpenHere" : "clip.v.keepOpen")}</p>
      </div>
    );
  }
  return (
    <div className="rp-clip-group rp-video">
      {choice && !headed && <p className="rp-msub">{t("clip.v.head")}</p>}
      {video?.phase === "failed" && (
        <p className="rp-clip-fail" role="alert">
          {video.why === "browser" ? t(desktop ? "clip.v.noHere" : "clip.v.noBrowser") : t("clip.v.failed")}
        </p>
      )}
      {video?.phase === "done" && <p className="rp-clip-note">{t(desktop ? "clip.v.doneHere" : "clip.v.done") + (video.bytes ? "  " + megabytes(video.bytes) : "")}</p>}
      <div className="rp-video-pick">
        {choice && (
          <>
            <div className="rp-seg rp-video-size" role="radiogroup" aria-label={t("clip.v.res")}>
              {offered.map((x) => {
                const can = !support || support[x];
                return (
                  <button key={x} type="button" role="radio" aria-checked={choice.res === x} disabled={!can} data-tip={can ? undefined : t(desktop ? "clip.v.resCannotHere" : "clip.v.resCannot")} className={"rp-seg-btn" + (choice.res === x ? " is-on" : "")} onClick={() => onChoice({ ...choice, res: x })}>
                    {x}
                  </button>
                );
              })}
            </div>
            {support && offered.some((x) => !support[x]) && <p className="rp-clip-note">{t(desktop ? "clip.v.resCannotSayHere" : "clip.v.resCannotSay", { res: offered.filter((x) => !support[x]).join(", ") })}</p>}
            <div className="rp-seg rp-video-size" role="radiogroup" aria-label={t("clip.v.limit")}>
              {VIDEO_LIMITS.map((x) => (
                <button key={x} type="button" role="radio" aria-checked={choice.limit === x} className={"rp-seg-btn" + (choice.limit === x ? " is-on" : "")} onClick={() => onChoice({ ...choice, limit: x })}>
                  {t(LIMIT_WORD[x])}
                </button>
              ))}
            </div>
            {better && (
              <p className="rp-video-better">
                <span>{t("clip.v.better", { res: better })}</span>
                <button type="button" className="rp-clip-btn" onClick={() => onChoice({ ...choice, res: better })}>
                  {t("clip.v.use", { res: better })}
                </button>
              </p>
            )}
          </>
        )}
        <button type="button" className="rp-clip-btn rp-video-go" onClick={onVideo} data-tip={t("clip.v.say", { n: num(Math.round(seconds)) })}>
          <Glyph name="download" />
          {t("clip.v.download")}
          {choice && <span className="rp-video-about">{t("clip.v.about", { size: megabytes(videoBytes(choice, seconds)) })}</span>}
        </button>
      </div>
    </div>
  );
}
