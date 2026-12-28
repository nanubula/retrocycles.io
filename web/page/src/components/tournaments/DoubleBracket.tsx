// A double elimination on one page: the winners bracket, the losers bracket under it, and the final at the
// right where the two meet: the winners bracket's line comes in from the left, the losers bracket's from below. A name
// under the pointer lights that side's matches in both brackets, so the way down after a first loss can be followed.
// On a phone the three stand under each other, each bracket round by round.
import { useMemo, useState, type CSSProperties, type PointerEvent } from "react";
import type { Match } from "../../platform/tournamentTypes";
import { laneOf, openColumn, type Double, type Lane, type Place } from "../../platform/doubleElim";
import { sideIn, winnerOf } from "../../platform/solo";
import { Legend, MatchBox, Swipe, Tabs, usePhone } from "./SoloBracket";
import { roundWord } from "./history/Knockout";
import { t } from "../../i18n";

interface Props {
  d: Double;
  mine: string | null;
  champion: string | null;
  replays: ReadonlySet<string>;
  onMatch?(m: Match): void;
}

const at = (v: Record<string, number>): CSSProperties => Object.fromEntries(Object.entries(v).map(([k, n]) => ["--" + k, n])) as CSSProperties;

// a losers bracket's rounds by their number alone (the bracket's name stands over them)
function heads(lane: Lane): string[] {
  return lane.cols.map((c, i) => {
    const n = /^losers round(?: (\d+))?$/i.exec(c.label.trim());
    return n ? t("tour.rr.round", { n: n[1] ? Number(n[1]) : i + 1 }) : roundWord(c.label);
  });
}

export function DoubleBracket({ d, mine, champion, replays, onMatch }: Props) {
  const phone = usePhone();
  const [trace, setTrace] = useState<string | null>(null);
  const top = useMemo(() => laneOf(d.winners), [d.winners]);
  const low = useMemo(() => laneOf(d.losers), [d.losers]);
  const seeded = [...d.winners, ...d.losers, ...d.finals].some((m) => m.seedA != null || m.seedB != null);
  const box = (m: Match) => <MatchBox m={m} mine={mine} champion={champion} trace={trace} replay={replays.has(m.id)} gutter={replays.size > 0} onMatch={onMatch} />;
  const finalName = (i: number) => (i === 0 ? t("tour.stage.final") : t("hist.round.secondFinal"));
  const first = d.finals[0];
  const beaten = d.finals.length > 1 && winnerOf(first) ? (winnerOf(first)!.id === first.a?.id ? first.b : first.a) : null;
  const why = beaten && <p className="tn-hint db-why">{t("hist.double.second", { a: beaten.name })}</p>;
  const played = (id: string | null) => !!id && [...d.winners, ...d.losers, ...d.finals].some((m) => sideIn(m, id));
  const legend = <Legend champion={champion} mine={played(mine)} />;

  if (phone)
    return (
      <div className={"db is-phone" + (seeded ? "" : " is-noseed")}>
        <p className="tn-say">{t("hist.double.say")}</p>
        {legend}
        <section className="db-part" aria-label={t("tour.stage.final")}>
          {d.finals.map((m, i) => (
            <div key={m.id} className="db-final-one">
              <h4 className="db-h">{finalName(i)}</h4>
              {box(m)}
            </div>
          ))}
          {why}
        </section>
        <PhoneLane title={t("hist.stage.winners")} lane={top} box={box} />
        <PhoneLane title={t("hist.stage.losers")} lane={low} box={box} />
      </div>
    );

  // the final stands right of the winners bracket and over the losers bracket's last round
  const cols = Math.max(low.cols.length, top.cols.length + 1);
  const shift = cols - low.cols.length;
  const span = cols - top.cols.length >= 3 ? 2 : 1;
  const lastTop = top.places[top.places.length - 1];
  const STEP = 1.75; // the second final under the first
  const finalRow = (i: number) => lastTop.row + i * STEP;
  const upper = Math.max(top.rows, finalRow(d.finals.length - 1) + (d.finals.length > 1 ? 1.5 : 1));
  const lastLow = low.places[low.places.length - 1];
  const over = (e: PointerEvent) => {
    if (e.pointerType !== "mouse") return;
    const id = (e.target as HTMLElement).closest<HTMLElement>("[data-who]")?.dataset.who ?? null;
    setTrace((x) => (x === id ? x : id));
  };
  const tone = (m: Match) => {
    const w = winnerOf(m)?.id;
    return !w ? "" : w === champion ? " is-champ" : w === trace ? " is-trace" : w === mine ? " is-me" : "";
  };
  const lane = (l: Lane, name: string, title: string, band: number, dx: number, dy: number) => (
    <section className={"db-lane is-" + name} aria-label={title}>
      <h4 className="db-h db-title" style={at({ b: band, y: dy })}>
        {title}
      </h4>
      {l.links.map(({ from, to }) => (
        <Elbow key={from.m.id} from={{ col: from.col + dx, row: from.row + dy }} to={{ col: to.col + dx, row: to.row + dy }} band={band} tone={tone(from.m)} />
      ))}
      {heads(l).map((h, i) => (
        <section key={l.cols[i].round} className="db-col" aria-label={h}>
          <h5 className="tn-col-head db-head" style={at({ c: i + dx, b: band, y: dy })}>
            {h}
          </h5>
          <ol>
            {l.places.filter((p) => p.col === i).map((p) => (
              <li key={p.m.id} className="db-place" style={at({ c: i + dx, b: band, y: p.row + dy })}>
                {box(p.m)}
              </li>
            ))}
          </ol>
        </section>
      ))}
    </section>
  );
  return (
    <div className={"db" + (seeded ? "" : " is-noseed")}>
      <p className="tn-say">
        {t("hist.double.say")} <span className="db-point">{t("hist.double.point")}</span>
      </p>
      {legend}
      <div className="db-scroll">
        <div className="db-draw" style={at({ cols, rows: upper + low.rows })} onPointerOver={over} onPointerLeave={() => setTrace(null)}>
          {lane(top, "winners", t("hist.stage.winners"), 1, 0, 0)}
          <Elbow from={lastTop} to={{ col: cols - span, row: finalRow(0) }} band={1} tone={tone(lastTop.m)} />
          <span className={"db-up" + tone(lastLow.m)} style={at({ c: cols - 1, y: finalRow(d.finals.length - 1), h: upper + lastLow.row - finalRow(d.finals.length - 1) })} aria-hidden="true" />
          <section className="db-lane is-final" aria-label={t("tour.stage.final")}>
            {d.finals.map((m, i) => (
              <div key={m.id} className={"db-place db-final" + (span > 1 ? " is-wide" : "")} style={at({ c: cols - span, b: 1, y: finalRow(i), span })}>
                <h4 className="db-h">{finalName(i)}</h4>
                <div className={span > 1 ? "is-big" : undefined}>{box(m)}</div>
                {i === d.finals.length - 1 && why}
              </div>
            ))}
          </section>
          {lane(low, "losers", t("hist.stage.losers"), 2, shift, upper)}
        </div>
      </div>
    </div>
  );
}

// from a box to the middle of the gap before the next one, up or down there, and into it
function Elbow({ from, to, band, tone }: { from: Pick<Place, "col" | "row">; to: Pick<Place, "col" | "row">; band: number; tone: string }) {
  const dy = to.row - from.row;
  return <span className={"db-line" + tone + (dy > 0 ? " is-down" : dy < 0 ? " is-up" : "")} style={at({ c: from.col, n: to.col - from.col - 1, b: band, y: Math.min(from.row, to.row), h: Math.abs(dy) })} aria-hidden="true" />;
}

function PhoneLane({ title, lane, box }: { title: string; lane: Lane; box(m: Match): React.ReactNode }) {
  const [picked, setPicked] = useState<number | null>(null);
  const last = lane.cols.length - 1;
  const col = Math.min(last, picked ?? openColumn(lane));
  const names = heads(lane);
  return (
    <section className="db-part" aria-label={title}>
      <h4 className="db-h">{title}</h4>
      <Tabs
        label={title}
        at={String(col)}
        items={names.map((label, i) => ({ key: String(i), label, live: lane.places.some((p) => p.col === i && p.m.state === "live") }))}
        onPick={(k) => setPicked(Number(k))}
      />
      <Swipe onTurn={(by) => setPicked(Math.max(0, Math.min(last, col + by)))}>
        <ol className="s1-br-list">
          {lane.places.filter((p) => p.col === col).map((p) => (
            <li key={p.m.id}>{box(p.m)}</li>
          ))}
        </ol>
      </Swipe>
    </section>
  );
}
