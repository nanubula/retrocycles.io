// "Your year on the grid" on the home screen: the words under the number that the cycles write, and the cell in the status bar that the number folds
// into. The menu has no room for one more row, so the cell is where the friends, the news and the settings are.
import { useEffect, useLayoutEffect, useRef, useState } from "react";
import { isDesktop } from "../../aa/host/interface";
import { t } from "../../i18n";
import { busyHome, flatBox, freeArea, inBox, upright } from "./area";
import { between, LANES, pointsOf, SIGNS, SIGNS_WIDE, type Pt } from "./sign";
import type { YearReady as State } from "./useYearReady";
import "./yearReady.css";

const FOLD = 900, STAYS = 16000;
const out = isDesktop() ? { target: "_blank", rel: "noopener" } : {};
const still = () => window.matchMedia("(prefers-reduced-motion: reduce)").matches;

export function YearCell({ year }: { year: State }) {
  const [open, setOpen] = useState(false), whole = useRef<HTMLDivElement>(null);
  // the two films go with a press beside them, with Escape and with the focus
  useEffect(() => {
    if (!open) return;
    const off = (e: Event) => { if (!whole.current?.contains(e.target as Node)) setOpen(false); };
    const key = (e: KeyboardEvent) => {
      if (e.key !== "Escape") return;
      e.stopPropagation(); e.preventDefault(); setOpen(false);
      whole.current?.querySelector("button")?.focus();
    };
    window.addEventListener("pointerdown", off, true); window.addEventListener("focusin", off); window.addEventListener("keydown", key, true);
    return () => { window.removeEventListener("pointerdown", off, true); window.removeEventListener("focusin", off); window.removeEventListener("keydown", key, true); };
  }, [open]);
  if (year.phase !== "fold" && year.phase !== "cell") return null;
  const label = t("home.year.cellAll"), look = "status-cell status-icon status-year" + (year.phase === "fold" ? " is-coming" : "");
  const sign = (
    <svg className="year-sign" viewBox={`0 0 ${SIGNS_WIDE.toFixed(2)} 1`} aria-hidden="true">
      {SIGNS.map((way, i) => <polyline key={i} points={pointsOf(way.map(([x, y]): Pt => [x, 1 - y]))} />)}
    </svg>
  );
  if (!year.own) return <a className={look} href={year.href} {...out} aria-label={label} data-tip={label}>{sign}</a>;
  return (
    <div className="year-cell" ref={whole}>
      <button type="button" className={look} aria-expanded={open} aria-label={label} data-tip={open ? undefined : label} onClick={() => setOpen(!open)}>{sign}</button>
      {open && (
        <nav className="year-both" aria-label={label}>
          <a href={year.href} {...out} onClick={() => setOpen(false)}>{t("home.year.watchOwn")}</a>
          <a href={year.all} {...out} onClick={() => setOpen(false)}>{t("home.year.watchAll")}</a>
        </nav>
      )}
    </div>
  );
}

export function YearShow({ year, name }: { year: State; name: string }) {
  const lines = useRef<SVGSVGElement>(null), box = useRef<HTMLElement>(null);
  const [at, setAt] = useState<{ left: number; top: number; width: number } | null>(null);
  const { phase, begun, words, flat, close, later, folded, scene } = year;
  const up = phase === "show" || phase === "fold";

  // the words stand under the number
  useLayoutEffect(() => {
    if (!up || !words) return;
    const put = () => {
      const b = (flat ? null : scene()?.box()) ?? flatBox(freeArea());
      setAt({ left: b.left, top: b.bottom, width: b.right - b.left });
    };
    put();
    window.addEventListener("resize", put);
    return () => window.removeEventListener("resize", put);
  }, [up, words, flat, scene]);

  // (an upright phone: the menu makes room, yearReady.css; not before there is something to see)
  useEffect(() => {
    if (phase !== "show" || !begun) return;
    document.body.classList.add("is-year-show");
    return () => document.body.classList.remove("is-year-show");
  }, [phase, begun]);

  // Escape sends it away. It goes by itself too, not under the pointer or with the focus in it, and when something else comes up
  useEffect(() => {
    if (phase !== "show" || !begun) return;
    let left = STAYS;
    const timer = window.setInterval(() => {
      if (busyHome()) { later(); return; }
      if (!words) return;
      const el = box.current;
      if (document.visibilityState === "hidden" || el?.matches(":hover") || el?.contains(document.activeElement)) return;
      if ((left -= 500) <= 0) close();
    }, 500);
    const key = (e: KeyboardEvent) => { if (e.key === "Escape") { e.stopPropagation(); e.preventDefault(); close(); } };
    window.addEventListener("keydown", key, true);
    return () => { window.clearInterval(timer); window.removeEventListener("keydown", key, true); };
  }, [phase, begun, words, close, later]);

  // the number goes to its cell: the walls' lines, all on one line at the end
  useEffect(() => {
    if (phase !== "fold") return;
    const svg = lines.current, cell = document.querySelector(".status-year .year-sign")?.getBoundingClientRect();
    if (!svg || !cell || still()) { folded(); return; }
    const from = flat ? flatBox(freeArea()) : null, s = scene(), ways = [...svg.querySelectorAll("polyline")];
    // (the picture stands still from here on: its lines are taken once)
    const start = SIGNS.map((way, i) => (s && !flat ? s.lanes(i, 0) : [way.map((p) => inBox(from ?? flatBox(freeArea()), p))]));
    const t0 = performance.now();
    let frame = 0;
    const step = () => {
      const q = Math.min(1, (performance.now() - t0) / FOLD);
      SIGNS.forEach((way, i) => {
        for (let k = 0; k < LANES; k++) {
          const el = ways[i * LANES + k]!, lane = start[i]![k];
          if (!lane) { el.setAttribute("points", ""); continue; }
          el.setAttribute("points", pointsOf(lane.map((p, j) => between(p, inBox(cell, way[j]!), i, q))));
        }
      });
      svg.style.strokeWidth = String(2.6 - 1 * q);
      if (q < 1) frame = requestAnimationFrame(step); else folded();
    };
    step();
    return () => cancelAnimationFrame(frame);
  }, [phase, flat, scene, folded]);

  if (!up) return null;
  const gone = isDesktop() ? close : undefined; // (the film opens in the player's browser: the game's home screen goes on)
  const drawn = flat ? flatBox(freeArea()) : null;
  return (
    <>
      {phase === "show" && begun && upright() && <div className="year-tap" aria-hidden="true" onClick={close} />}
      {flat && <div className={"year-dim" + (phase === "fold" ? " is-going" : "")} aria-hidden="true" />}
      <svg ref={lines} className={"year-lines" + (phase === "fold" ? " is-fold" : "")} aria-hidden="true">
        {SIGNS.flatMap((way, i) => Array.from({ length: LANES }, (_, k) => (
          <polyline key={i + "." + k} pathLength={1} style={{ animationDelay: i * 0.12 + "s" }} points={drawn && phase === "show" && k === 0 ? pointsOf(way.map((p) => inBox(drawn, p))) : ""} />
        )))}
      </svg>
      <section ref={box} className={"year-show" + (words && at && phase === "show" ? " is-up" : "")} style={at ? { left: at.left, top: at.top, width: at.width } : undefined} aria-label={t("home.year.cellAll")} aria-live="polite">
        {words && (
          <>
            <h2>{t(year.own ? "home.year.own" : "home.year.all")}</h2>
            <p>{year.own ? t("home.year.ownSay", { name }) : t("home.year.allSay")}</p>
            <div className="year-ways">
              <a className="year-watch" href={year.href} {...out} onClick={gone}>{t(year.own ? "home.year.watchOwn" : "home.year.watch")}</a>
              {year.own && <a className="year-watch is-all" href={year.all} {...out} onClick={gone}>{t("home.year.watchAll")}</a>}
              <button type="button" className="year-later" onClick={close}>{t("home.year.later")}</button>
            </div>
          </>
        )}
      </section>
    </>
  );
}
