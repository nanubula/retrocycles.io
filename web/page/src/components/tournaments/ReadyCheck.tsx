// The room's ready check over the game:
// in the Duel Panel's place and grammar. READY (also the key R) sends /ready as chat; then "You are ready"
// until the room starts. A pause says so, with the organiser's reason. Over a game it takes no focus (the
// act takes the pointer only), so the game keeps its keys.
import type { MouseEvent } from "react";
import type { ReadyState } from "../../platform/readyCheck";
import { t } from "../../i18n";
import { KeyCap } from "../KeyCaps";

const keepFocus = (e: MouseEvent<HTMLButtonElement>) => e.preventDefault();

// "Waiting for Lumen, Orbit and 4 more"
export function waitingWords(s: ReadyState): string | null {
  if (s.phase !== "check" || !s.waiting?.length) return null;
  const names = s.waiting.join(", ");
  return s.more > 0 ? t("tour.ready.waitingMore", { names, n: s.more }) : t("tour.ready.waiting", { names });
}

export function ReadyCheck({ state: s, touch = false, onReady }: { state: ReadyState; touch?: boolean; onReady(): void }) {
  if (s.phase === "off") return null;
  if (s.phase === "paused")
    return (
      <section className="duel ym-ready" id="ready-check" aria-label={t("tour.ready.paused")} data-kind="paused">
        <div className="duel-top">
          <h2 className="duel-head">{t("tour.ready.paused")}</h2>
        </div>
        <p className="duel-say" aria-live="polite">
          {s.reason ? t("tour.ready.pausedWhy", { reason: s.reason }) : t("tour.ready.pausedSay")}
        </p>
      </section>
    );
  const waiting = waitingWords(s);
  return (
    <section className="duel ym-ready" id="ready-check" aria-label={t("tour.ready.head")} data-kind={s.mine ? "mine" : "check"}>
      <div className="duel-top">
        <h2 className="duel-head">{t("tour.ready.head")}</h2>
        {s.ready !== null && s.total !== null && <span className="duel-left ym-ready-count">{t("tour.ready.count", { n: s.ready, total: s.total })}</span>}
      </div>
      <p className="duel-say" aria-live="polite">
        {s.mine ? t("tour.ready.mine") : t("tour.ready.say")}
      </p>
      {!s.mine && (
        <div className="duel-acts">
          <button className="duel-act is-solid" type="button" id="ready-go" tabIndex={-1} onMouseDown={keepFocus} onClick={onReady}>
            {t("tour.ready.act")}
          </button>
        </div>
      )}
      {waiting && <p className="duel-foot">{waiting}</p>}
      {!s.mine && !touch && (
        <p className="duel-keys">
          <KeyCap name="R" />
          <span>{t("tour.ready.key")}</span>
        </p>
      )}
    </section>
  );
}
