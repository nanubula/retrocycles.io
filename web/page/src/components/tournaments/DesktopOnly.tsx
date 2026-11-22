// A tournament played in the Retrocycles desktop client only (TournamentSummary.clients "desktop"),
// seen in a browser: the event page, the registration panel and the team link say so,
// with the client's download. Registration and claims stay on the site: a claim goes with the account, so
// the player signs in with the same account in the desktop client. WATCH LIVE stays for everyone.
import { t } from "../../i18n";
import { desktopDownloadUrl } from "../../platform/tournaments";
import { Icon } from "../Icons";

// the download act: a link to the client's page, in a new tab
export function DownloadDesktop({ solid = false, id }: { solid?: boolean; id?: string }) {
  return (
    <a className={"tn-btn " + (solid ? "is-solid" : "is-line")} id={id} href={desktopDownloadUrl()} target="_blank" rel="noopener">
      <Icon name="external" className="tn-btn-icon" />
      {t("tour.desktop.download")}
    </a>
  );
}

// the block on the event's panel and the team link: where the event is played, and how a browser visitor takes part
export function DesktopOnly() {
  return (
    <div className="tn-desktop-only" role="note">
      <p className="tn-desktop-only-h">{t("tour.desktop.say")}</p>
      <p className="tn-say">{t("tour.desktop.how")}</p>
      <DownloadDesktop />
    </div>
  );
}
