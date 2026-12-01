// The organiser's announcement: the event page's band under the
// hero (a cyan bar at its left: the organiser speaking, not a fault), the "Your match" panel's line, and
// the notice a follower gets once on the home screen and the other pages (CLOSE keeps it closed for that
// announcement). The text is plain; an https address in it is text that selects whole on a press.
import type { Announcement } from "../../platform/tournamentTypes";
import type { Notice } from "../../platform/announce";
import { textParts } from "../../platform/announce";
import { ago, t } from "../../i18n";
import { Icon } from "../Icons";

// who speaks: the organiser's name, else "Organisers"
export function announceBy(a: Announcement): string {
  return a.by || t("tour.an.organisers");
}

export function AnnounceText({ text }: { text: string }) {
  return (
    <>
      {textParts(text).map((p, i) =>
        p.url ? (
          <span key={i} className="an-url" data-tip={t("tour.an.copy")}>
            {p.text}
          </span>
        ) : (
          <span key={i}>{p.text}</span>
        )
      )}
    </>
  );
}

// the event page: under the hero, above the content
export function AnnounceBand({ a }: { a: Announcement }) {
  return (
    <section className="an-band" id="tn-announce" aria-label={t("tour.an.label")}>
      <p className="an-head">
        <Icon name="message" className="an-icon" />
        <span className="an-key">{t("tour.an.label")}</span>
        <span className="an-by">{announceBy(a)}</span>
        <time className="an-ago" dateTime={new Date(a.at * 1000).toISOString()}>
          {ago(a.at)}
        </time>
      </p>
      <p className="an-text">
        <AnnounceText text={a.text} />
      </p>
    </section>
  );
}

// "Your match": one line under the head, the speaker first
export function AnnounceLine({ a }: { a: Announcement }) {
  return (
    <p className="ym-announce" id="ym-announce" data-tip={a.text}>
      <span className="ym-announce-by">{announceBy(a)}</span> <AnnounceText text={a.text} />
    </p>
  );
}

// the notice on the home screen and the pages: the event, the text, who and when; OPEN THE EVENT, CLOSE
export function AnnounceNotice({ n, home, onOpen, onClose }: { n: Notice; home: boolean; onOpen(): void; onClose(): void }) {
  const a = n.announcement;
  const stop = home ? 0 : -1;
  return (
    <section className="duel an-notice" id="announce-notice" aria-label={t("tour.an.label")} aria-live="polite">
      <button className="ym-fold an-close" type="button" id="an-close" tabIndex={stop} aria-label={t("tour.an.close")} data-tip={t("tour.an.close")} onClick={onClose}>
        <Icon name="x" className="an-close-icon" />
      </button>
      <div className="duel-top">
        <p className="duel-head an-notice-head">
          <Icon name="message" className="an-icon" />
          {t("tour.an.head", { event: n.event })}
        </p>
      </div>
      <p className="an-notice-text">
        <AnnounceText text={a.text} />
      </p>
      <p className="an-notice-foot">
        <span className="an-by">{announceBy(a)}</span>
        <span className="an-ago">{ago(a.at)}</span>
        <button className="ym-quiet an-open" type="button" id="an-open" tabIndex={stop} onClick={onOpen}>
          {t("tour.an.open")}
        </button>
      </p>
    </section>
  );
}
