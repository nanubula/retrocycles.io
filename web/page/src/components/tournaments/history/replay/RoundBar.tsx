// The replay's matches and rounds in the bar. While they all fit they stand in one row. When they do not (three long
// sumo matches, an evening on a server), the row has only the match that plays, and the match's name opens a panel
// over the bar with every match and round.

import { useEffect, useLayoutEffect, useRef, useState, type CSSProperties, type ReactNode, type RefObject } from "react";
import { t, num } from "../../../../i18n";
import { asideRole } from "../../../../platform/history";
import type { RoundFacts, Side, SideLook } from "./model";
import type { ReelGroup } from "./rounds";
import { Glyph } from "./parts";

export const ROUNDS_PANEL = "rp-allrounds";

interface RoundsProps {
  games: ReelGroup[];
  cur: number | null;
  facts: ReadonlyMap<number, RoundFacts>;
  sides: Record<Side, SideLook>;
  onPlay(index: number): void;
}

function Cells({ g, cur, facts, sides, onPlay }: Omit<RoundsProps, "games"> & { g: ReelGroup }) {
  return (
    <span className="rp-cells">
      {g.items.map((x, k) => {
        const won = facts.get(x.index)?.winner ?? null;
        const say = t("hist.rv.roundSay", { game: g.label, n: k + 1 }) + (won ? ". " + t("hist.rp.wonBy", { team: sides[won].name }) : "") + (x.item.partial ? ". " + t("hist.rv.partShort") : "");
        return (
          <button
            key={x.index}
            type="button"
            className={"rp-cell" + (x.index === cur ? " is-on" : "") + (x.item.partial ? " is-part" : "") + (won ? " is-won" : "")}
            style={won ? ({ "--side": sides[won].colour } as CSSProperties) : undefined}
            disabled={!x.item.fileUrl}
            aria-current={x.index === cur ? "true" : undefined}
            aria-label={say}
            data-tip={say}
            onClick={() => onPlay(x.index)}
          >
            {k + 1}
          </button>
        );
      })}
    </span>
  );
}

// the round that plays in the middle of a box that scrolls
function toMiddle(box: HTMLElement | null, down = false) {
  const cell = box?.querySelector<HTMLElement>(".rp-cell.is-on");
  if (!box || !cell) return;
  const b = box.getBoundingClientRect();
  const c = cell.getBoundingClientRect();
  if (down) box.scrollTop += c.top + c.height / 2 - (b.top + b.height / 2);
  else box.scrollLeft += c.left + c.width / 2 - (b.left + b.width / 2);
}

export function RoundStrip({ bar, open, onOpen, ...p }: RoundsProps & { bar: RefObject<HTMLElement | null>; open: boolean; onOpen(open: boolean): void }) {
  const { games, cur } = p;
  const strip = useRef<HTMLOListElement>(null);
  const [fit, setFit] = useState<"try" | "all" | "one">("try");
  // the row is tried whole again when its rounds or the room for it change
  const shape = games.map((g) => g.label + g.items.length).join("|");
  const [room, setRoom] = useState("");
  useLayoutEffect(() => {
    const el = bar.current;
    if (!el) return;
    const parts = [el, ...el.querySelectorAll<HTMLElement>(".rp-transport, .rp-tools")];
    const read = () => setRoom(parts.map((x) => Math.round(x.getBoundingClientRect().width)).join(","));
    const watch = new ResizeObserver(read);
    parts.forEach((x) => watch.observe(x));
    read();
    return () => watch.disconnect();
  }, [bar]);
  useLayoutEffect(() => setFit("try"), [shape, room]);
  useLayoutEffect(() => {
    const el = strip.current;
    if (fit === "try" && el) setFit(el.scrollWidth > el.clientWidth + 1 ? "one" : "all");
  }, [fit, shape, room]);
  useLayoutEffect(() => toMiddle(strip.current), [cur, shape, fit]);
  // the row fits again (a larger window): the panel has nothing more to show
  useEffect(() => {
    if (fit === "all" && open) onOpen(false);
  }, [fit, open, onOpen]);

  const now = games.find((g) => g.items.some((x) => x.index === cur)) ?? games[0];
  if (!now) return null;
  const at = now.items.findIndex((x) => x.index === cur) + 1;
  const played = games.filter((g) => !asideRole(g.role));
  const place = games.length === 1 ? [at, now.items.length] : [played.indexOf(now) + 1, played.length];
  let more: ReactNode = null;
  if (fit === "one")
    more = (
      <button type="button" className={"rp-rounds-open" + (open ? " is-on" : "")} onClick={() => onOpen(!open)} aria-expanded={open} aria-controls={ROUNDS_PANEL} aria-label={now.label + ". " + t("hist.rv.allRounds")} data-tip={t("hist.rv.allRounds")}>
        <span className="rp-game-h">{now.label}</span>
        {place[0] > 0 && <span className="rp-rounds-of">{num(place[0]) + " / " + num(place[1])}</span>}
        <Glyph name="chevron" />
      </button>
    );
  return (
    <div className={"rp-plate rp-rounds" + (more ? " is-one" : "")}>
      {more}
      <ol className="rp-strip" ref={strip} aria-label={t("hist.rv.rounds")}>
        {(more ? [now] : games).map((g) => (
          <li key={g.key} className={"rp-game" + (asideRole(g.role) ? " is-aside" : "") + (g === now && cur !== null ? " is-now" : "")}>
            {!more && <span className="rp-game-h">{g.label}</span>}
            <Cells g={g} {...p} />
          </li>
        ))}
      </ol>
    </div>
  );
}

// every match with its rounds and its points at the end
export function RoundPanel(p: RoundsProps) {
  const box = useRef<HTMLDivElement>(null);
  useEffect(() => {
    toMiddle(box.current, true);
    box.current?.querySelector<HTMLElement>(".rp-cell.is-on")?.focus({ preventScroll: true });
  }, []);
  return (
    <div className="rp-menu rp-allrounds" id={ROUNDS_PANEL} ref={box} role="group" aria-label={t("hist.rv.rounds")}>
      {p.games.map((g) => {
        const end = p.facts.get(g.items[g.items.length - 1].index)?.score;
        const known = p.games.length > 1 && !asideRole(g.role) && end && end.a !== null && end.b !== null;
        return (
          <section key={g.key} className={"rp-allgame" + (asideRole(g.role) ? " is-aside" : "") + (g.items.some((x) => x.index === p.cur) ? " is-now" : "")}>
            <h3 className="rp-allgame-h">
              <span className="rp-game-h">{g.label}</span>
              {known && (
                <span className="rp-allgame-score">
                  {(["a", "b"] as Side[]).map((s) => (
                    <span key={s} className={(end[s] as number) >= (end[s === "a" ? "b" : "a"] as number) ? "is-high" : undefined} style={{ "--side": p.sides[s].colour } as CSSProperties}>
                      {num(end[s] as number)}
                    </span>
                  ))}
                </span>
              )}
            </h3>
            <Cells g={g} {...p} />
          </section>
        );
      })}
    </div>
  );
}
