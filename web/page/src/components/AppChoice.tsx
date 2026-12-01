// An invite link (?join=, ?connect=) opened in a desktop computer's browser: before the page joins, the visitor chooses the
// app or the browser. OPEN IN THE APP is a plain link to retrocycles://join/... or retrocycles://connect/...
// (platform/desktopLinksModel.ts appInviteLink): the browser itself asks if it may open Retrocycles, and the page does
// not try to find out if the app opened, so PLAY IN THE BROWSER (the link as before) stays until the visitor chooses.
// ALWAYS PLAY IN THE BROWSER does the same and is remembered (rc.appChoice); GET THE APP is the download page. In the
// duel panel's look on the home screen, at its corner: its acts are in the Tab order
// and App gives them Enter and Space.
import { useState } from "react";
import { t } from "../i18n";

export function AppChoice({ link, download, onBrowser, onAlways }: { link: string; download: string; onBrowser(): void; onAlways(): void }) {
  const [opened, setOpened] = useState(false);
  return (
    <section className="duel app-choice" id="app-choice" aria-label={t("connect.app.label")}>
      <div className="duel-top" aria-hidden="true">
        <h2 className="duel-head">{t("connect.app.title")}</h2>
      </div>
      <p className="duel-say is-ink" aria-live="polite">
        {opened ? t("connect.app.opening") : t("connect.app.say")}
      </p>
      <div className="duel-acts">
        <a className="duel-act is-solid" id="app-choice-open" href={link} onClick={() => setOpened(true)}>
          {t("connect.app.open")}
        </a>
        <button className="duel-act" type="button" id="app-choice-browser" onClick={onBrowser}>
          {t("connect.app.browser")}
        </button>
      </div>
      <p className="app-choice-more">
        <button className="app-choice-quiet" type="button" id="app-choice-always" onClick={onAlways}>
          {t("connect.app.always")}
        </button>
        <a className="app-choice-quiet" id="app-choice-get" href={download} target="_blank" rel="noopener">
          {t("connect.app.get")}
        </a>
      </p>
    </section>
  );
}
