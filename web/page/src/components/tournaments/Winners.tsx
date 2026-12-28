// The winners message: for 72 hours after an event's
// final, the home screen's panel in the "Your match" corner and the Duel Panel's grammar, with the
// one gold the tournament screens allow: the bar at its left, the crown, the champion's name. The
// head names the event, then "Driftglass win Ladle 183" with the team's mark, the roster, the
// final's series and each game's score (the champion's first, a lost game dimmed), WATCH THE FINAL
// (solid) and BRACKET (lined), and CLOSE at the top right. Shown once per visitor (App marks it).
import type { Winners } from "../../platform/winners";
import { scoreText } from "../../platform/tournaments";
import { Icon } from "../Icons";
import { Faces, TeamMark } from "./parts";
import { t } from "../../i18n";

interface WinnersProps {
  w: Winners;
  onWatch(): void;
  onBracket(): void;
  onClose(): void;
}

// the sentence with the team's name in gold (the name as the sentence carries it)
function Title({ w }: { w: Winners }) {
  // the event's name stays on one line ("Ladle 183")
  const text = t(w.faces ? "s1.win.title" : "tour.win.title", { team: w.champion.name, name: w.champion.name, event: w.faces ? w.event : w.event.replace(/ /g, "\u00a0") });
  const at = text.indexOf(w.champion.name);
  if (at < 0) return <>{text}</>;
  return (
    <>
      {text.slice(0, at)}
      <span className="wn-team">{w.champion.name}</span>
      {text.slice(at + w.champion.name.length)}
    </>
  );
}

export function WinnersPanel({ w, onWatch, onBracket, onClose }: WinnersProps) {
  return (
    <Faces.Provider value={w.faces}>
    <section className="duel wn" id="winners" aria-label={t("tour.win.label")} style={{ ["--team" as string]: w.champion.colour }}>
      <button className="ym-fold wn-close" type="button" id="wn-close" aria-label={t("tour.win.close")} data-tip={t("tour.win.close")} onClick={onClose}>
        <Icon name="x" className="wn-close-icon" />
      </button>
      <div className="duel-top">
        <p className="duel-head wn-head">
          <Icon name="crown" className="tn-crown" />
          {w.faces ? t("s1.hero.champion", { name: w.event }) : t("tour.win.head", { event: w.event })}
        </p>
      </div>
      <h2 className="wn-title" id="wn-title">
        <TeamMark team={w.champion} size="m" />
        <span className="wn-title-text">
          <Title w={w} />
        </span>
      </h2>
      {w.roster.length > 0 && (
        <ul className="wn-roster" aria-label={t("tour.teams.roster")}>
          {w.roster.map((r, i) => (
            <li key={i} className={r.sub ? "is-sub" : undefined}>
              {r.name}
            </li>
          ))}
        </ul>
      )}
      {w.series && (
        <div className="wn-final">
          <p className="wn-series">
            <span className="wn-key">{t("tour.hero.final")}</span>
            <span className="wn-series-n">{scoreText(w.series[0], w.series[1])}</span>
            {w.opponent && (
              <span className="wn-vs">
                {t("tour.hero.versus", { name: w.opponent.name })}
                <TeamMark team={w.opponent} size="s" />
              </span>
            )}
          </p>
          {w.games.length > 0 && (
            <ol className="wn-games">
              {w.games.map(([a, b], i) => (
                <li key={i} className={a > b ? "is-won" : "is-lost"}>
                  <span className="wn-key">{t("tour.win.game", { n: i + 1 })}</span>
                  <span className="wn-game-n">{scoreText(a, b)}</span>
                </li>
              ))}
            </ol>
          )}
        </div>
      )}
      <div className="duel-acts">
        <button className="duel-act is-solid" type="button" id="wn-watch" onClick={onWatch}>
          {t("tour.ym.watchFinal")}
        </button>
        <button className="duel-act" type="button" id="wn-bracket" onClick={onBracket}>
          {t("tour.win.bracket")}
        </button>
      </div>
    </section>
    </Faces.Provider>
  );
}
