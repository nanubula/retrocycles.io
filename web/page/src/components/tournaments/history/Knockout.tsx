// A knockout stage drawn as a bracket: one column per round, a match box per match
// (the boxes: the winner's row bright with the gold bar, the loser's dimmed, the series at the
// right), placed beside the matches it came from and joined to them by elbow lines when the data
// says which led where (platform/history.ts bracketColumns). The archive's knockouts run from 2
// teams to 32 (16 first-round boxes); a double elimination's losers bracket is a stage of its own.
// A box opens its match; one with a recording has a play button. A double elimination is DoubleBracket.tsx's.
import type { Match, Stage } from "../../../platform/tournamentTypes";
import { bracketColumns } from "../../../platform/history";
import { roundOf } from "../../../platform/solo";
import { closedWord } from "../../../platform/tournaments";
import { isBye } from "../../../platform/tournamentRules";
import { ReplayButton, TeamMark } from "../parts";
import { num, t } from "../../../i18n";

export function roundWord(label: string): string {
  const l = label.trim().toLowerCase().replace(/[\s-]+/g, " ");
  if (l === "final" || l === "finals" || l === "grand final") return t("tour.stage.final");
  if (l === "semi finals" || l === "semifinals" || l === "semi final") return t("hist.round.semi");
  if (l === "quarter finals" || l === "quarterfinals" || l === "quarter final") return t("hist.round.quarter");
  if (l === "winners final") return t("hist.round.winnersFinal");
  if (l === "losers final") return t("hist.round.losersFinal");
  if (l === "second final") return t("hist.round.secondFinal");
  const low = /^losers round (\d+)$/.exec(l);
  if (low) return t("hist.round.losers", { n: Number(low[1]) });
  const of = roundOf(label);
  if (of === 4) return t("s1.round.semi");
  if (of === 8) return t("s1.round.quarter");
  if (of === 16) return t("hist.round.octa");
  if (of !== null && of > 16) return t("s1.round.of", { n: of });
  if (l === "octa finals" || l === "octafinals" || l === "eighth finals") return t("hist.round.octa");
  return label;
}

const ENDED = new Set(["done", "forfeit", "walkover"]);

// a side's placeholder: a bye, or a side the archive does not name
function nobody(text: string | null): string {
  if (!text) return t("tour.bracket.tbd");
  if (text.toLowerCase() === "bye") return t("hist.bye");
  return text;
}

export function KoBox({ m, replay, onOpen }: { m: Match; replay: boolean; onOpen?(m: Match): void }) {
  const done = ENDED.has(m.state);
  const g = m.games[m.games.length - 1];
  const side = (s: "a" | "b") => {
    const team = s === "a" ? m.a : m.b;
    const won = done && m.winner === s;
    const lost = done && m.winner !== null && m.winner !== s;
    const score = m.bestOf > 1 || !g ? (s === "a" ? m.seriesA : m.seriesB) : s === "a" ? g.scoreA : g.scoreB;
    // a series (or a single game the archive knows only the winner of): the games won
    const showScore = team && m.state === "done" && (m.bestOf > 1 || !g ? m.seriesA + m.seriesB > 0 : true);
    return (
      <span className={"tn-box-row" + (won ? " is-win" : "") + (lost ? " is-lose" : "") + (team ? "" : " is-tbd")}>
        <TeamMark team={team} size="s" />
        <span className="tn-box-name">{team ? team.name : nobody(s === "a" ? m.placeholderA : m.placeholderB)}</span>
        <span className="tn-box-score">{showScore ? num(score) : ""}</span>
      </span>
    );
  };
  // a bye's row already says "Bye": its foot says that nothing was played
  const note = isBye(m) ? t("hist.match.notPlayed") : closedWord(m);
  const body = (
    <>
      {side("a")}
      {side("b")}
      {note && (
        <span className="ko-foot">
          <span className="ko-note">{note}</span>
        </span>
      )}
    </>
  );
  const label = (m.a?.name ?? nobody(m.placeholderA)) + " – " + (m.b?.name ?? nobody(m.placeholderB));
  return (
    <div className={"tn-box ko-box" + (m.state === "cancelled" ? " is-off" : "") + (replay ? " has-play" : "")}>
      {onOpen ? (
        <button type="button" className="ko-open" aria-label={label} onClick={() => onOpen(m)}>
          {body}
        </button>
      ) : (
        <div className="ko-open" role="group" aria-label={label}>
          {body}
        </div>
      )}
      {replay && <ReplayButton m={m} className="s1-box-play" />}
    </div>
  );
}

export function Knockout({ stage, replays, onMatch }: { stage: Stage; replays: ReadonlySet<string>; onMatch?(m: Match): void }) {
  const cols = bracketColumns(stage);
  // the tallest column sets the rows: every box sits in the middle of the slot its feeders span
  const rows = Math.max(1, ...cols.map((c) => c.matches.length));
  // rounds the archive names alike ("Losers round" each time) take their number
  const same = new Map<string, number>();
  for (const c of cols) same.set(c.label, (same.get(c.label) ?? 0) + 1);
  const seen = new Map<string, number>();
  const heads = cols.map((c) => {
    const n = (seen.get(c.label) ?? 0) + 1;
    seen.set(c.label, n);
    return (same.get(c.label) ?? 0) > 1 ? t("hist.round.numbered", { round: roundWord(c.label), n }) : roundWord(c.label);
  });
  return (
    <div className="ko" role="group" aria-label={stage.name}>
      <div className="ko-grid" style={{ ["--ko-cols" as string]: cols.length, ["--ko-rows" as string]: rows }}>
        {cols.map((c, ci) => (
          <section key={c.round} className={"ko-col is-" + c.next + (ci > 0 && cols[ci - 1].next === "pairs" ? " is-fed" : "") + (ci === cols.length - 1 ? " is-last" : "")} aria-label={heads[ci]}>
            <h4 className="tn-col-head ko-head">
              {heads[ci]}
              {c.matches[0] && c.matches[0].bestOf > 1 && <span className="tn-col-sub">{t("hist.bestOf", { n: c.matches[0].bestOf })}</span>}
            </h4>
            <ol className="ko-slots">
              {c.matches.map((m, i) => (
                <li key={m.id} className={"ko-slot" + (i % 2 ? " is-odd" : " is-even")}>
                  <KoBox m={m} replay={replays.has(m.id)} onOpen={onMatch} />
                </li>
              ))}
            </ol>
          </section>
        ))}
      </div>
    </div>
  );
}
