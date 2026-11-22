// The desktop client's sign-in, in the player's own browser: the page opened with #desktop-signin. The Profile signs
// the player in as always; this cell says what it is for, and asks before anything goes back to the game on this computer.
import { useEffect, useState } from "react";
import { t } from "../i18n";
import { cancelReturn, returnToGame, type DesktopReturn as Return } from "../platform/desktopSignIn";
import { PlatformError } from "../platform/client";
import type { PlatformState } from "../platform/types";

export function DesktopReturn({ ret, platform }: { ret: Return; platform: PlatformState }) {
  const [over, setOver] = useState(Date.now() >= ret.until);
  const [busy, setBusy] = useState(false);
  const [failed, setFailed] = useState(false);
  useEffect(() => {
    const timer = window.setTimeout(() => setOver(true), Math.max(0, ret.until - Date.now()));
    return () => window.clearTimeout(timer);
  }, [ret]);
  if (platform.mode !== "platform" || !platform.config.features.desktopSignIn) return null;
  const user = platform.user && !platform.user.isGuest ? platform.user : null;
  const go = async () => {
    setBusy(true);
    setFailed(false);
    try {
      await returnToGame(platform.apiUrl, ret);
    } catch (e) {
      console.info("desktop sign-in: " + (e instanceof PlatformError ? e.message : String(e)));
      setBusy(false);
      setFailed(true);
    }
  };
  return (
    <div className="desktop-return" id="desktop-return" role="dialog" aria-label={t("desktop.return.title")}>
      <p className="desktop-return-title">{t("desktop.return.title")}</p>
      {over ? (
        <p id="desktop-return-over">{t("desktop.return.over")}</p>
      ) : user ? (
        <>
          <p>{t("desktop.return.ask", { handle: user.handle })}</p>
          <div className="desktop-return-acts">
            <button id="desktop-return-go" type="button" disabled={busy} onClick={() => void go()}>
              {t("desktop.return.go")}
            </button>
            <button id="desktop-return-cancel" type="button" disabled={busy} onClick={() => cancelReturn(ret)}>
              {t("desktop.return.cancel")}
            </button>
          </div>
          {failed && <p id="desktop-return-failed">{t("desktop.return.failed")}</p>}
        </>
      ) : (
        <p id="desktop-return-signin">{t("desktop.return.signIn")}</p>
      )}
    </div>
  );
}
