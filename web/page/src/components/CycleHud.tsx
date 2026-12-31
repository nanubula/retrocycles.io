// The page's HUD (the HUD style MODERN, settings/hudStyle.ts; compact.ts useGameHud turns the game's
// gauges off): the rail and the danger edge. Rubber first, as what is LEFT: the
// server's CYCLE_RUBBER in cells (rubberCells: one a unit up to ten, then bigger cells with ticks
// inside, like a health bar) and the units left in figures, full and green at the start, draining as it is used, amber from
// half, red near the end (a blend between the state colours where the browser mixes colours, the
// tiers otherwise). The rubber has the rail's whole width, its word and figure over the cells; under it the brakes, a bar
// with its figure (bright while braking, amber and EMPTY when nearly out), and the speed at the line's right. The rail
// grows with the window (hud.css --hu: the brake was hard to read at 1440p). From
// half the rubber used on, the screen's edges warm, amber and then red,
// so a player grinding a wall sees it without looking down, unless the player
// turned that glow off (Settings > HUD, settings/hudStyle.ts useRubberGlow). The brake bar only
// where there is a brake to press: not with touch buttons that have no brake key, nor in Discord on a
// phone; the speed stays. Read from
// aa.getCycle() (the cycle the camera follows) on animation frames, at most every 50 ms;
// nothing but the alive count while that cycle is dead. Takes no pointer, no focus.
//
// It shares the main thread with the game, so a reading is written straight into the elements (no React render), only what
// changed, and only as transforms, opacities, colours and text: nothing here reads the layout, and no track changes its
// width. React renders when the cycle comes or goes and when the server's rubber changes.
//
// When the player turned it on
// (Settings > HUD, useAliveCount): the player's team and the enemies still riding, in a box of its
// own at the bottom right (on a touch device at the top), the team's figure in blue and the enemies' in red
// (hud.css), from the "players" event (alive, teamId; it comes at most every half second).
import { memo, useEffect, useLayoutEffect, useRef, useState } from "react";
import type { Aa, AaCycle, AaPlayer } from "../aa/types";
import { num, t } from "../i18n";
import { useAliveCount, useRubberGlow } from "../settings/hudStyle";
import { localPlayer, teamKey } from "./hudSides";

const DRAW_MS = 50;
// the figures change at most this often: each is a style and a layout of its own, and nobody reads them faster
const FIGURES_MS = 100;

function clamp01(v: number): number {
  return Number.isFinite(v) ? Math.max(0, Math.min(1, v)) : 0;
}

// the rubber's colour for the share left: green at full, amber at half, red at none; in steps of 4 % (each step is a
// new style and a paint)
function meterMix(left: number): string {
  if (left >= 0.5) return `color-mix(in oklab, var(--meter-ok) ${Math.round(((left - 0.5) / 0.5) * 25) * 4}%, var(--meter-warn))`;
  return `color-mix(in oklab, var(--meter-warn) ${Math.round((left / 0.5) * 25) * 4}%, var(--meter-danger))`;
}

// the brake's colour for the share left: bright blue at full, dimming
// toward empty; in steps of 4 %, as the rubber's (gHudModern.cpp draws the same)
function brakeMix(left: number): string {
  return `color-mix(in oklab, var(--brake-full) ${Math.round(left * 25) * 4}%, var(--brake-dim))`;
}

// the rail's cells for a server's CYCLE_RUBBER: one cell a unit up to ten (5
// rubber, 5 cells); above ten, cells of 5, 10, 25, 50... units, the smallest step that keeps them at
// ten or fewer, with a tick inside every unit (every fifth of the cell above 10-unit cells). A
// fractional CYCLE_RUBBER ends on a narrower cell. Each cell: its start and size in units
export interface RubberCells {
  cells: { start: number; size: number }[];
  minor: number; // units between the ticks inside a cell, 0 for none
}

const STEPS = [1, 5, 10, 25, 50, 100, 250, 500, 1000];

export function rubberCells(max: number): RubberCells {
  if (!Number.isFinite(max) || max <= 0) return { cells: Array.from({ length: 10 }, (_, i) => ({ start: i / 10, size: 0.1 })), minor: 0 };
  const step = STEPS.find((s) => Math.ceil(max / s - 1e-6) <= 10) ?? Math.ceil(max / 10);
  const cells: { start: number; size: number }[] = [];
  for (let start = 0; start < max - 1e-6; start += step) cells.push({ start, size: Math.min(step, max - start) });
  return { cells, minor: step === 1 ? 0 : step <= 10 ? 1 : step / 5 };
}

// a unit count as the rail says it: whole, else one decimal
function units(v: number): string {
  return Math.abs(v - Math.round(v)) < 0.05 ? num(Math.round(v)) : num(v, { minimumFractionDigits: 1, maximumFractionDigits: 1 });
}

// the riders still alive on the local player's team (the player too) and on the other teams; null
// while the local player has no team (spectating). A team is its id and its name: in a local game
// every team's id is 0 (the ids are network ids)
export function aliveCounts(players: AaPlayer[]): { team: number; enemies: number } | null {
  const me = localPlayer(players);
  if (!me) return null;
  let team = 0;
  let enemies = 0;
  for (const p of players) {
    if (p.alive !== true || p.spectating) continue;
    if (teamKey(p) === teamKey(me)) team++;
    else enemies++;
  }
  return { team, enemies };
}

// a figure's text: the text node itself, kept (a new node would be a style and a layout of its own)
function write(el: HTMLElement | null, text: string): void {
  if (!el) return;
  const node = el.firstChild;
  if (node) node.nodeValue = text;
  else el.textContent = text;
}

// the brake's word by its state; all three stand in one cell, so the track does not move when the word changes
const BRAKE_WORDS = [
  ["", "game.hud.brake"],
  ["on", "game.hud.braking"],
  ["low", "game.hud.empty"]
] as const;

export const CycleHud = memo(function CycleHud({ aa, brakes = true, players = [], touch = false, glow = true }: { aa: Pick<Aa, "getCycle">; brakes?: boolean; players?: AaPlayer[]; touch?: boolean; glow?: boolean }) {
  // the server's rubber while the watched cycle is alive, null while it is not: all the rail's elements depend on
  const [max, setMax] = useState<number | null>(null);
  // (`glow` false: a replay, nobody to warn)
  const glowOn = useRubberGlow() && glow;
  const aliveOn = useAliveCount();
  const root = useRef<HTMLDivElement | null>(null);
  const cellsBox = useRef<HTMLDivElement | null>(null);
  const edge = useRef<HTMLDivElement | null>(null);
  const rubberText = useRef<HTMLSpanElement | null>(null);
  const brakeFill = useRef<HTMLElement | null>(null);
  const brakeText = useRef<HTMLSpanElement | null>(null);
  const speedText = useRef<HTMLSpanElement | null>(null);
  // what stands in the elements now, so a reading writes only what changed
  const drawn = useRef<Record<string, string | number>>({});
  const last = useRef<AaCycle | null>(null);
  const figuresAt = useRef(0);

  const draw = () => {
    const cycle = last.current;
    const box = root.current;
    const row = cellsBox.current;
    if (!cycle || !cycle.alive || !box || !row) return;
    const was = drawn.current;
    const now = performance.now();
    const figures = now - figuresAt.current >= FIGURES_MS || was.speed === undefined;
    if (figures) figuresAt.current = now;
    const put = (key: string, value: string | number, apply: () => void) => {
      if (was[key] === value) return;
      was[key] = value;
      apply();
    };
    const limit = cycle.rubberMax > 0 ? cycle.rubberMax : 0;
    const used = limit > 0 ? clamp01(cycle.rubber / limit) : 0;
    const left = 1 - used;
    const tier = used >= 0.8 ? "danger" : used >= 0.5 ? "warn" : "ok";
    put("tier", tier, () => (box.dataset.tier = tier));
    const mix = meterMix(left);
    put("mix", mix, () => row.style.setProperty("--meter-mix", mix));
    const leftUnits = left * limit;
    rubberCells(limit).cells.forEach((c, i) => {
      // 1/200 of a cell is under a pixel
      const share = Math.round(clamp01(limit > 0 ? (leftUnits - c.start) / c.size : left * 10 - i) * 200) / 200;
      put("cell" + i, share, () => {
        const fill = row.children[i]?.firstElementChild as HTMLElement | null | undefined;
        if (fill) fill.style.transform = "scaleX(" + share + ")";
      });
    });
    const shown = limit > 0 ? Math.round(leftUnits * 10) : Math.round(left * 100);
    if (figures) put("rubber", shown, () => write(rubberText.current, limit > 0 ? units(leftUnits) : String(shown)));
    const brake = clamp01(cycle.brake);
    const state = cycle.braking ? "on" : brake < 0.15 ? "low" : "";
    put("brakeState", state, () => (box.dataset.brake = state));
    const share = Math.round(brake * 400) / 400;
    put("brake", share, () => {
      if (brakeFill.current) brakeFill.current.style.transform = "scaleX(" + share + ")";
    });
    const brakeColour = brakeMix(brake);
    put("brakeMix", brakeColour, () => brakeFill.current?.style.setProperty("--brake-mix", brakeColour));
    const percent = Math.round(brake * 100);
    if (figures) put("brakeText", percent, () => write(brakeText.current, String(percent)));
    const speed = Math.round(cycle.speed);
    if (figures) put("speed", speed, () => write(speedText.current, String(speed)));
    // the edges: nothing under half used, then warming to the full glow at the end
    const heat = Math.max(0, (used - 0.5) / 0.5);
    const glow = heat > 0 ? Math.round((0.27 + 0.73 * heat) * 50) / 50 : 0;
    put("glow", glow, () => {
      if (edge.current) edge.current.style.opacity = String(glow);
    });
  };
  const drawRef = useRef(draw);
  drawRef.current = draw;

  useEffect(() => {
    let frame = 0;
    let at = -DRAW_MS;
    const tick = (now: number) => {
      frame = requestAnimationFrame(tick);
      if (now - at < DRAW_MS) return;
      at = now;
      let cycle: AaCycle | null = null;
      try {
        cycle = aa.getCycle ? aa.getCycle() : null;
      } catch {
        cycle = null;
      }
      last.current = cycle;
      setMax(cycle && cycle.alive ? (cycle.rubberMax > 0 ? cycle.rubberMax : 0) : null);
      drawRef.current();
    };
    frame = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(frame);
  }, [aa]);

  // after a render the elements may be new: everything is written again
  useLayoutEffect(() => {
    drawn.current = {};
    drawRef.current();
  });

  const alive = aliveOn ? aliveCounts(players) : null;
  const aliveBox = alive && (
    <div className="hud-alive" id="hud-alive">
      <span className="hud-side">
        <span className="hud-count" id="hud-team">
          {num(alive.team)}
        </span>
        <span className="hud-key">{t("game.hud.team")}</span>
      </span>
      <span className="hud-side">
        <span className="hud-count" id="hud-enemies">
          {num(alive.enemies)}
        </span>
        <span className="hud-key">{t("game.hud.enemies")}</span>
      </span>
    </div>
  );

  // the cycle is dead: the alive count stays (who is left to watch), the meters go
  if (max === null) {
    return aliveBox ? (
      <div className="cyclehud" id="cycle-hud" data-touch={touch ? "1" : undefined} aria-hidden="true">
        {aliveBox}
      </div>
    ) : null;
  }

  const { cells, minor } = rubberCells(max);

  return (
    <div className="cyclehud" id="cycle-hud" ref={root} data-brakes={brakes ? undefined : "none"} data-touch={touch ? "1" : undefined} aria-hidden="true">
      {glowOn && (
        <div className="hud-edge" ref={edge}>
          <i />
          <i />
          <i />
          <i />
        </div>
      )}
      {aliveBox}
      <div className="hud-rail" key={max}>
        <div className="hud-row">
          <span className="hud-key">{t("game.hud.rubber")}</span>
          <span className="hud-pct" id="hud-rubber">
            <span className="hud-num" ref={rubberText} />
            <small>{max > 0 ? "/ " + units(max) : "%"}</small>
          </span>
        </div>
        <div className="hud-cells" data-cells={cells.length} ref={cellsBox}>
          {cells.map((c, i) => {
            const ticks = minor > 0 ? Math.ceil(c.size / minor - 1e-6) - 1 : 0;
            return (
              <i key={i} style={{ flexGrow: c.size }}>
                <b />
                {Array.from({ length: ticks }, (_, t) => (
                  <u key={t} style={{ left: ((((t + 1) * minor) / c.size) * 100).toFixed(2) + "%" }} />
                ))}
              </i>
            );
          })}
        </div>
        <div className="hud-row hud-brake">
          <span className="hud-key">
            {BRAKE_WORDS.map(([state, word]) => (
              <span key={word} data-for={state}>
                {t(word)}
              </span>
            ))}
          </span>
          <span className="hud-bar">
            <b ref={brakeFill} />
          </span>
          <span className="hud-brake-pct" id="hud-brake">
            <span className="hud-num" ref={brakeText} />
            <small>%</small>
          </span>
          <span className="hud-speed" id="hud-speed">
            <span className="hud-num" ref={speedText} />
            <small>{t("game.hud.speedUnit")}</small>
          </span>
        </div>
      </div>
    </div>
  );
});
