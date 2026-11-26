// The desktop client's updates: one row in Settings, and one notice in the menus. App.tsx shows the notice out of a game only,
// so a match is never interrupted. The game does the work (src/tron/gDesktopUpdate.cpp).
import { useEffect, useState } from "react";
import { t } from "../i18n";
import { releaseName } from "../desktopVersion";
import { hostUpdateCheck, hostUpdateNow, hostUpdateRollbackSeen, isDesktop, onHostUpdate, type HostUpdateStatus } from "../aa/host/interface";

function useUpdateStatus(): HostUpdateStatus | null {
  const [status, setStatus] = useState<HostUpdateStatus | null>(null);
  useEffect(() => (isDesktop() ? onHostUpdate(setStatus) : undefined), []);
  return status;
}

export function statusLine(status: HostUpdateStatus | null): string {
  if (!status || !status.managed || status.phase === "nokeys") return t("settings.update.none");
  if (status.phase === "ready" && status.ready) return t("settings.update.ready", { release: releaseName(status.ready) });
  if (status.phase === "checking") return t("settings.update.checking");
  // a failed check still says which release this is (a player asked for it has only this row)
  if (status.phase === "failed")
    return (
      (status.release ? t("settings.update.current", { release: releaseName(status.release) }) + " " : "") +
      t("settings.update.failed", { error: status.error ?? "" })
    );
  if (status.phase === "offline") return t("settings.update.offline", { release: releaseName(status.release ?? "") });
  return t("settings.update.current", { release: releaseName(status.release ?? "") });
}

export function DesktopUpdateStatus() {
  const status = useUpdateStatus();
  const canCheck = !!status?.managed && status.phase !== "nokeys" && status.phase !== "checking" && status.phase !== "offline";
  return (
    <span className="st-update-status">
      <span>{statusLine(status)}</span>{" "}
      {canCheck && (
        <button className="st-act" id="st-update-check" type="button" data-nav="" onClick={hostUpdateCheck}>
          {t("settings.update.check")}
        </button>
      )}
    </span>
  );
}

export function DesktopUpdateNotice() {
  const status = useUpdateStatus();
  const [readySeen, setReadySeen] = useState(0);
  if (!status?.managed) return null;
  if (status.rolledBack) {
    return (
      <div className="update-notice" id="update-notice" role="status">
        <span>{t("settings.update.rolledBack", { release: releaseName(status.rolledBack) })}</span>
        <button className="st-act" type="button" onClick={hostUpdateRollbackSeen}>
          {t("settings.update.ok")}
        </button>
      </div>
    );
  }
  if (status.phase === "ready" && status.ready && status.ready !== readySeen) {
    return (
      <div className="update-notice" id="update-notice" role="status">
        <span>{t("settings.update.ready", { release: releaseName(status.ready) })}</span>
        <button className="st-act" type="button" onClick={() => setReadySeen(status.ready ?? 0)}>
          {t("settings.update.ok")}
        </button>
      </div>
    );
  }
  return null;
}

// A room refused this client because it needs a newer release (a tournament day's release). One button downloads and checks the
// update now and restarts the game into it (gDesktopUpdateNow); where the game cannot restart itself, the text says what to do.
// what the notice says, and whether it has the button: a request that failed (also "no network connection") keeps the button, so the
// player can ask again
export function tooOldView(status: HostUpdateStatus | null): { line: string; button: boolean } {
  const canRestart = !!status?.managed && !!status.canRestart;
  let line = t(canRestart ? "settings.update.tooOld" : "settings.update.tooOldManual");
  if (status?.restarting) {
    line = status.phase === "failed" ? t("settings.update.nowFailed", { error: status.error ?? "" }) : t("settings.update.nowRunning");
  }
  return { line, button: canRestart && !(status?.restarting && status.phase !== "failed") };
}

export function DesktopTooOldNotice({ onClose, rejoin }: { onClose: () => void; rejoin: string }) {
  const { line, button } = tooOldView(useUpdateStatus());
  return (
    <div className="update-notice" id="update-too-old" role="alert">
      <span>{line}</span>
      {button && (
        <button className="st-act" id="update-now" type="button" data-nav="" onClick={() => hostUpdateNow(rejoin)}>
          {t("settings.update.now")}
        </button>
      )}
      <button className="st-act" type="button" data-nav="" onClick={onClose}>
        {t("settings.update.later")}
      </button>
    </div>
  );
}
