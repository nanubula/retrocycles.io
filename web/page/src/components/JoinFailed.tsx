// A tournament match's join (GO TO MATCH, WATCH) that failed, over the home screen and the pages: what happened in plain
// words, TRY AGAIN, and RELOAD first when the site has a newer build of the page than this tab (platform/pageBuild.ts).
// The client's own reason stays in the note under the menu. In the update notice's place and look (DesktopUpdate.tsx)
import { t } from "../i18n";

export function JoinFailed({ text, newer, onAgain, onReload, onClose }: { text: string; newer: boolean; onAgain(): void; onReload(): void; onClose(): void }) {
  return (
    <div className="update-notice join-failed" id="join-failed" role="alert">
      <span>
        {text}
        {newer && " " + t("tour.fail.newBuild")}
      </span>
      {newer && (
        <button className="st-act" id="join-failed-reload" type="button" data-nav="" onClick={onReload}>
          {t("tour.fail.reload")}
        </button>
      )}
      <button className="st-act" id="join-failed-again" type="button" data-nav="" onClick={onAgain}>
        {t("tour.fail.again")}
      </button>
      <button className="st-act" id="join-failed-close" type="button" data-nav="" onClick={onClose}>
        {t("tour.fail.close")}
      </button>
    </div>
  );
}

// over the game, in the conduct line's place: a match watched through a relay is about a second behind
export function WatchDelayLine() {
  return (
    <p className="conduct-line" id="watch-delay" role="status">
      {t("tour.watch.delay")}
    </p>
  );
}
