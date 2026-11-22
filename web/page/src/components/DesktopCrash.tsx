// The desktop client's crash reports: one question in the menus after a start that found reports of earlier crashes. App.tsx shows
// it out of a game only. The game keeps, sends and deletes them (src/tron/gCrashReport.cpp); Settings, updates has CRASH_REPORTS.
import { useEffect, useState } from "react";
import { t } from "../i18n";
import { hostCrashAnswer, isDesktop, onHostCrash } from "../aa/host/interface";

export function DesktopCrashNotice() {
  const [count, setCount] = useState(0);
  useEffect(() => (isDesktop() ? onHostCrash(setCount) : undefined), []);
  if (count <= 0) return null;
  const answer = (send: boolean) => {
    hostCrashAnswer(send);
    setCount(0);
  };
  return (
    <div className="update-notice" id="crash-notice" role="status">
      <span>{t("settings.crash.ask", { n: count })}</span>
      <button className="st-act" id="crash-send" type="button" onClick={() => answer(true)}>
        {t("settings.crash.send")}
      </button>
      <button className="st-act" id="crash-skip" type="button" onClick={() => answer(false)}>
        {t("settings.crash.skip")}
      </button>
    </div>
  );
}
