// The line under the home menu while the list of segments plays: the list's title, then the segment's own
// words (or the end line), as the platform wrote them. Weight and space part them. A press goes to the list's link.
// After it a quiet "Hide highlights": MENU BACKGROUND to the scene on this device (App then says where to turn them on).
import { t } from "../../i18n";
import type { ReelLine } from "./player";

export function HomeReelLine({ line, onOpen, onHide }: { line: ReelLine; onOpen(link: string): void; onHide(): void }) {
  return (
    <p className="home-say home-reel" id="home-reel" data-segment={line.segment} data-focus={line.focus}>
      <a
        className="home-reel-link"
        href={line.link}
        onClick={(e) => {
          if (e.button !== 0 || e.metaKey || e.ctrlKey || e.shiftKey || e.altKey) return;
          e.preventDefault();
          onOpen(line.link);
        }}
      >
        <span className="home-reel-title">{line.title}</span>
        {line.text && <span className="home-reel-text">{line.text}</span>}
      </a>
      <button type="button" className="home-reel-hide" onClick={onHide}>
        {t("home.reel.hide")}
      </button>
    </p>
  );
}
