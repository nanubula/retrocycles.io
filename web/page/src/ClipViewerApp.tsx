// The clip viewer's page: the desktop game starts a second copy of itself over the
// running game, and this page is all it shows. The Replays page as the home menu has it (RecentGames.tsx: MY GAMES,
// PICKUP MATCHES, CLIPS, the real replay with its clip tools), newest first, so this match's rounds and the clip key's
// drafts lead; and a bar at the top right: BACK TO GAME (Esc, on its release) and the auto close switch (the game closes
// the viewer at once when the round ends; when that comes cannot be told, so there is no countdown). The viewer shares the page's storage with the game's page (one
// WebView2 user data folder), so the lists are the player's. What this page never does: the game's settings and their
// sync with the account, the sign-in, analytics, the Settings sheet, a network game.
// The window hides between uses and stays loaded: the replay pauses while it is hidden and goes on when it shows, and
// the lists are read again at each show.
import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { useClient } from "./aa/useClient";
import { hostAppReady, hostViewerAutoClose, hostViewerBack, hostViewerState, onHostViewer, type HostViewerState } from "./aa/host/interface";
import { aaReplayEngine, type ReplayEngine } from "./platform/replay";
import { usePlatform } from "./platform/usePlatform";
import { RecentGames, type RecentGamesHandle } from "./components/RecentGames";
import { Switch } from "./components/settings/controls";
import { EscapeKey } from "./clipViewer";
import { t, useLang } from "./i18n";

export function ClipViewerApp() {
  useLang();
  // the account, from the saved device session (read only: the game's page signs in and out)
  usePlatform();
  const canvas = useMemo(() => document.getElementById("canvas") as HTMLCanvasElement | null, []);
  const { aa, phase } = useClient(canvas);
  const [viewer, setViewer] = useState<HostViewerState>(() => hostViewerState());
  const gamesRef = useRef<RecentGamesHandle>(null);
  const escape = useRef(new EscapeKey());
  // the replay this page paused when the window hid: it goes on when it shows
  const pausedByHide = useRef(false);

  const engine = useMemo<ReplayEngine | null>(() => (aa && phase === "ready" ? aaReplayEngine(aa, { began: () => {} }) : null), [aa, phase]);

  // ready: the game may show the window
  useEffect(() => {
    if (phase !== "ready") return;
    const ready = window.setTimeout(hostAppReady, 0);
    return () => window.clearTimeout(ready);
  }, [phase]);

  useEffect(
    () =>
      onHostViewer((v) => {
        setViewer(v);
        escape.current.reset();
        if (!engine) return;
        const now = engine.state();
        if (!v.shown && now && now.playing) {
          engine.pause();
          pausedByHide.current = true;
        } else if (v.shown && pausedByHide.current) {
          pausedByHide.current = false;
          engine.play();
        }
      }),
    [engine]
  );

  const back = useCallback(() => {
    escape.current.reset();
    hostViewerBack();
  }, []);

  // Esc goes back to the game on its release (the game never gets the press); every other key is the Replays page's
  useEffect(() => {
    const down = (e: KeyboardEvent) => {
      if (escape.current.press(e.key, e.repeat)) {
        e.preventDefault();
        e.stopPropagation();
        return;
      }
      if (gamesRef.current?.key(e)) e.stopPropagation();
    };
    const up = (e: KeyboardEvent) => {
      if (escape.current.release(e.key)) {
        e.preventDefault();
        back();
      }
    };
    window.addEventListener("keydown", down, true);
    window.addEventListener("keyup", up, true);
    return () => {
      window.removeEventListener("keydown", down, true);
      window.removeEventListener("keyup", up, true);
    };
  }, [back]);

  return (
    <>
      <section className="stage is-open is-servers cv-stage" id="stage">
        <RecentGames ref={gamesRef} open={viewer.shown} engine={engine} graphics={null} onBack={back} />
      </section>
      <div className="cv-bar" role="group">
        <span className="cv-auto">
          <span className="cv-auto-key" id="st-cv-auto-key">
            {t("viewer.autoClose")}
          </span>
          <Switch
            id="cv-auto"
            on={viewer.autoClose}
            onChange={(on) => {
              setViewer((v) => ({ ...v, autoClose: on }));
              hostViewerAutoClose(on);
            }}
          />
        </span>
        <button type="button" className="cv-back" id="cv-back" aria-keyshortcuts="Escape" onClick={back}>
          <span className="cv-back-word">{t("viewer.back")}</span>
          <span className="cv-key">{t("common.esc")}</span>
        </button>
        <span className="cv-note">{t("viewer.soundOff")}</span>
      </div>
    </>
  );
}
