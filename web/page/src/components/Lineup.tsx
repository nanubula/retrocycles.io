// The Esc menu's LINEUP view: the next round's lineup of a
// room with LINEUP 1 (src/lineup.ts), live from the room. A column a team (places 1 to its size, then its open places),
// the spectators last. Every player sees it; a player drags their own row, a team leader (canManage) any row.
//   hold     over the middle 40 % of another player's row the row fills from the left in 320 ms; full, the swap shows:
//            the other player in your place, your hollow place where you go, SWAP on both
//   between  over the top or bottom 30 % of a row, or an open place: the hollow place moves there and the rows slide
//            (240 ms); a team with no room offers the swap only
//   release  the room gets the move (/lineup ... @revision); the carried tag flies into its place and the moved rows
//            flash once when the room's lineup says so. Esc, or a release off the columns, puts it back
// Other players' moves slide in the same way, also while a row is carried (the preview is made again on the new lineup).
// The rows slide by FLIP: each row's place on the screen is read before React changes the list, and the row starts
// from there.
import { useCallback, useEffect, useLayoutEffect, useRef, useState } from "react";
import type { AaPlayer, AaTeam } from "../aa/types";
import { applyTarget, canMove, columnsOf, commandOf, movedBy, roomFor, same, specCol, swapAllowed, targetValid, where, type Columns, type Lineup, type LineupTarget } from "../lineup";
import { num, t } from "../i18n";

const ARM_MS = 320;
const FLASH_MS = 1400;
// the room's answer comes in about 0.2 s; without one the move is given up and the rows go back
const PENDING_MS = 2500;

function rgbOf(c: [number, number, number]): string {
  const [r, g, b] = c.map((x) => Math.round((Math.max(0, Math.min(15, x)) * 255) / 15));
  return `rgb(${r}, ${g}, ${b})`;
}

interface LineupProps {
  lineup: Lineup;
  players: AaPlayer[];
  teams: AaTeam[]; // the room's teams: names and colours
  room: string;
  // sends the room's command; false: not sent (not in a game)
  onMove(command: string): boolean;
  onTeams?: (() => void) | null;
  onBack(): void;
}

interface Drag {
  id: number;
  target: LineupTarget | null;
  arming: number | null;
}

export function LineupView({ lineup, players, teams, room, onMove, onTeams, onBack }: LineupProps) {
  const colsRef = useRef<HTMLDivElement | null>(null);
  const [drag, setDrag] = useState<Drag | null>(null);
  const dragRef = useRef<Drag | null>(null);
  dragRef.current = drag;
  // my move, shown until the room's lineup changes (or the wait runs out)
  const [pending, setPending] = useState<{ target: LineupTarget; revision: number } | null>(null);
  const [flash, setFlash] = useState<{ ids: number[]; n: number }>({ ids: [], n: 0 });

  const mine = players.filter((p) => p.local).map((p) => p.id);
  const byId = new Map(players.map((p) => [p.id, p]));
  const spec = specCol(lineup);
  const server = columnsOf(lineup);
  const base = pending ? applyTarget(server, pending.target) : server;
  const shown = drag ? applyTarget(base, drag.target) : base;

  // ---- the room's lineup changes: the moved rows flash; my move is in it (or not: it goes) ----
  const lastServer = useRef<Columns>(server);
  const lastRevision = useRef(lineup.revision);
  useEffect(() => {
    if (lineup.revision === lastRevision.current) return;
    lastRevision.current = lineup.revision;
    const moved = movedBy(lastServer.current, server);
    lastServer.current = server;
    setPending(null);
    if (moved.length) setFlash((f) => ({ ids: moved, n: f.n + 1 }));
    // a carry goes on: a target the new lineup has no room for is dropped
    const d = dragRef.current;
    if (d) {
      if (!where(server, d.id)) endDrag(false);
      else if (d.target && !targetValid(lineup, server, d.target)) setDrag({ ...d, target: null, arming: null });
    }
  });
  useEffect(() => {
    if (!pending) return;
    const timer = window.setTimeout(() => setPending(null), PENDING_MS);
    return () => window.clearTimeout(timer);
  }, [pending]);
  useEffect(() => {
    if (!flash.ids.length) return;
    const timer = window.setTimeout(() => setFlash((f) => ({ ...f, ids: [] })), FLASH_MS);
    return () => window.clearTimeout(timer);
  }, [flash]);

  // ---- FLIP: where every row is on the screen before this render changes the list ----
  const before = useRef(new Map<string, DOMRect>());
  if (colsRef.current) {
    const m = new Map<string, DOMRect>();
    colsRef.current.querySelectorAll<HTMLElement>("[data-key]").forEach((el) => m.set(el.dataset.key!, el.getBoundingClientRect()));
    before.current = m;
  }
  useLayoutEffect(() => {
    const root = colsRef.current;
    if (!root) return;
    const moved: HTMLElement[] = [];
    root.querySelectorAll<HTMLElement>("[data-key]").forEach((el) => {
      const b = before.current.get(el.dataset.key!);
      if (!b) return;
      // its place in the new layout: without the slide it may still be in
      el.style.transition = "none";
      el.style.transform = "";
      const a = el.getBoundingClientRect();
      const dx = b.left - a.left;
      const dy = b.top - a.top;
      if (Math.abs(dx) < 0.5 && Math.abs(dy) < 0.5) return;
      el.style.transition = "none";
      el.style.transform = `translate(${dx}px, ${dy}px)`;
      moved.push(el);
    });
    if (!moved.length) return;
    void root.offsetWidth;
    for (const el of moved) {
      el.style.transition = "transform var(--lu-slide) var(--lu-ease)";
      el.style.transform = "";
    }
  });

  // ---- the carried tag: a plain element by the pointer, outside React (it moves every pointer event) ----
  const carry = useRef<HTMLDivElement | null>(null);
  const armTimer = useRef(0);
  const press = useRef<{ id: number; x: number; y: number } | null>(null);
  const landing = useRef<number | null>(null);

  const dotOf = useCallback(
    (id: number, col: number): string => {
      if (col < spec) {
        const team = teams.find((x) => x.id === lineup.teams[col]?.id);
        if (team) return rgbOf(team.color);
      }
      const p = byId.get(id);
      return p ? rgbOf(p.color) : "var(--ink-quiet)";
    },
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [teams, lineup, players, spec]
  );

  const carryWord = (on: boolean) => {
    const el = carry.current;
    if (!el) return;
    el.querySelector(".lu-word")?.remove();
    if (on) {
      const w = document.createElement("span");
      w.className = "lu-word";
      w.textContent = t("game.lineup.swap");
      el.append(w);
    }
  };

  const endDrag = (commit: boolean) => {
    const d = dragRef.current;
    window.clearTimeout(armTimer.current);
    press.current = null;
    document.body.classList.remove("is-lineup-dragging");
    if (!d) return;
    const target = commit ? d.target : null;
    const command = target ? commandOf(lineup, base, target) : null;
    if (target && command && onMove(command)) setPending({ target, revision: lineup.revision });
    landing.current = d.id;
    setDrag(null);
  };

  // the tag flies into its place once the list shows it there, then goes
  useLayoutEffect(() => {
    const id = landing.current;
    const el = carry.current;
    if (id === null || !el) return;
    landing.current = null;
    const slot = colsRef.current?.querySelector<HTMLElement>(`[data-id="${id}"]`)?.getBoundingClientRect();
    el.classList.add("is-landing");
    if (slot) {
      el.style.left = `${slot.left}px`;
      el.style.top = `${slot.top}px`;
    }
    carry.current = null;
    window.setTimeout(() => el.remove(), 260);
  });
  useEffect(
    () => () => {
      carry.current?.remove();
      document.body.classList.remove("is-lineup-dragging");
      window.clearTimeout(armTimer.current);
    },
    []
  );

  // ---- what is under the pointer (by the rows' layout places, not where they slide) ----
  const decide = (x: number, y: number, d: Drag): { target?: LineupTarget | null; keep?: boolean; arm?: number } => {
    const root = colsRef.current;
    if (!root) return { target: null };
    const uls = Array.from(root.querySelectorAll<HTMLElement>(".lu-col"));
    const ul = uls.find((u) => {
      const r = u.getBoundingClientRect();
      return x >= r.left - 12 && x <= r.right + 12 && y >= r.top - 30 && y <= r.bottom + 40;
    });
    if (!ul) return { target: null };
    const col = Number(ul.dataset.col);
    const ry = y - ul.getBoundingClientRect().top;
    const rows = Array.from(ul.querySelectorAll<HTMLElement>("[data-id], [data-open], [data-drop]"));
    let hit: HTMLElement | null = null;
    for (const el of rows) if (ry >= el.offsetTop && ry < el.offsetTop + el.offsetHeight) hit = el;
    if (!hit) {
      const last = rows[rows.length - 1];
      if (last && ry >= last.offsetTop) hit = last;
    }
    if (!hit) return { keep: true };
    const f = (ry - hit.offsetTop) / hit.offsetHeight;
    const without = (c: number) => base[c].filter((p) => p !== d.id);
    if (hit.dataset.drop !== undefined) return { target: { type: "insert", id: d.id, col: spec, idx: base[spec].length } };
    if (hit.dataset.open !== undefined) return roomFor(lineup, base, d.id, col) ? { target: { type: "insert", id: d.id, col, idx: without(col).length } } : { keep: true };
    const q = Number(hit.dataset.id);
    if (q === d.id) return { keep: true };
    // over another player: the middle of the row (held) swaps; its top and bottom edges put in between
    const edge = f < 0.3 ? "before" : f > 0.7 ? "after" : null;
    if (edge && roomFor(lineup, base, d.id, col)) {
      const j = without(col).indexOf(q);
      return { target: { type: "insert", id: d.id, col, idx: edge === "before" ? j : j + 1 } };
    }
    if (d.target?.type === "swap" && d.target.with === q) return { keep: true };
    // below the leaders' level no swap with a spectator: that row is no target (no sweep, no SWAP)
    if (!swapAllowed(lineup, base, d.id, q)) return { target: null };
    return { arm: q };
  };

  const setTarget = (d: Drag, target: LineupTarget | null) => {
    const same = JSON.stringify(target) === JSON.stringify(d.target);
    if (same && d.arming === null) return;
    carryWord(target?.type === "swap");
    setDrag({ ...d, target, arming: null });
  };

  const update = (x: number, y: number) => {
    const d = dragRef.current;
    if (!d) return;
    const r = decide(x, y, d);
    if (r.keep) {
      if (d.arming !== null && r.arm === undefined) {
        window.clearTimeout(armTimer.current);
        setDrag({ ...d, arming: null });
      }
      return;
    }
    if (r.arm !== undefined) {
      if (d.arming === r.arm) return;
      window.clearTimeout(armTimer.current);
      const q = r.arm;
      armTimer.current = window.setTimeout(() => {
        const now = dragRef.current;
        if (now && now.arming === q) setTarget(now, { type: "swap", id: now.id, with: q });
      }, ARM_MS);
      setDrag({ ...d, arming: q });
      return;
    }
    window.clearTimeout(armTimer.current);
    setTarget(d, r.target ?? null);
  };

  // the pointer: a press on a row I may move, a drag from 5 px on
  useEffect(() => {
    const move = (e: PointerEvent) => {
      const p = press.current;
      if (p && !dragRef.current && Math.hypot(e.clientX - p.x, e.clientY - p.y) > 5) {
        const w = where(base, p.id);
        if (!w) return;
        carry.current?.remove();
        const el = document.createElement("div");
        el.className = "lu-carry";
        const dot = document.createElement("i");
        dot.className = "rm-dot";
        dot.style.background = dotOf(p.id, w.col);
        const name = document.createElement("span");
        name.className = "lu-name";
        name.textContent = byId.get(p.id)?.name ?? "";
        el.append(dot, name);
        document.body.append(el);
        carry.current = el;
        document.body.classList.add("is-lineup-dragging");
        const d: Drag = { id: p.id, target: null, arming: null };
        dragRef.current = d;
        setDrag(d);
      }
      if (!dragRef.current || !carry.current) return;
      carry.current.style.left = `${e.clientX + 16}px`;
      carry.current.style.top = `${e.clientY + 12}px`;
      update(e.clientX, e.clientY);
    };
    const up = () => {
      press.current = null;
      if (dragRef.current) endDrag(true);
    };
    const key = (e: KeyboardEvent) => {
      if (e.key !== "Escape" || !dragRef.current) return;
      // Esc puts the row back; the menu stays
      e.preventDefault();
      e.stopPropagation();
      endDrag(false);
    };
    window.addEventListener("pointermove", move);
    window.addEventListener("pointerup", up);
    window.addEventListener("pointercancel", up);
    window.addEventListener("keydown", key, true);
    return () => {
      window.removeEventListener("pointermove", move);
      window.removeEventListener("pointerup", up);
      window.removeEventListener("pointercancel", up);
      window.removeEventListener("keydown", key, true);
    };
  });

  const onDown = (e: React.PointerEvent<HTMLElement>, id: number) => {
    if (e.button !== 0 || !canMove(lineup, id, mine) || byId.get(id)?.bot) return;
    press.current = { id, x: e.clientX, y: e.clientY };
    e.preventDefault();
  };

  // ---- drawing ----
  const targetCol = drag?.target && drag.target.type === "insert" ? drag.target.col : null;
  const flashing = new Set(flash.ids);
  const row = (id: number, col: number, i: number) => {
    const p = byId.get(id);
    const self = mine.includes(id);
    const leader = lineup.leaders.includes(id);
    const swap = !!drag && drag.target?.type === "swap" && drag.target.with === id;
    const movable = !drag && canMove(lineup, id, mine) && !p?.bot;
    const cls = ["lu-row"];
    if (self) cls.push("is-self");
    if (movable) cls.push("can-move");
    if (drag && drag.id === id) cls.push("is-lifted");
    if (swap) cls.push("is-swap");
    if (drag && drag.arming === id) cls.push("is-arming");
    if (flashing.has(id)) cls.push("is-flash");
    const mark = self ? t("game.players.you") : p?.bot ? t("game.players.bot") : leader ? t("game.lineup.leader") : "";
    return (
      <li key={id} className={cls.join(" ")} data-key={"p" + id} data-id={id} data-col={col} data-flash={flashing.has(id) ? flash.n : undefined} onPointerDown={(e) => onDown(e, id)}>
        <span className="lu-place">{col === spec ? "" : num(i + 1)}</span>
        <i className="rm-dot" style={{ background: dotOf(id, col) }} aria-hidden="true" />
        <span className="lu-name">{p?.name ?? "#" + id}</span>
        <span className="rm-mark">{mark}</span>
        {swap && <span className="lu-word">{t("game.lineup.swap")}</span>}
        <i className="lu-grip" aria-hidden="true" />
      </li>
    );
  };

  const dragFrom = drag ? where(base, drag.id) : null;
  const columns = shown.map((list, c) => {
    if (c === spec) {
      return (
        <div className="lu-colwrap" key="spec">
          <ul className="lu-col" data-col={c} aria-label={t("game.lineup.spectators")}>
            <li className={"lu-head" + (targetCol === c ? " is-target" : "")}>
              <i className="rm-swatch is-empty" aria-hidden="true" />
              <span>{t("game.lineup.spectators")}</span>
              <span className="rm-n">{num(list.length)}</span>
            </li>
            {list.map((id, i) => row(id, c, i))}
            {drag && dragFrom && dragFrom.col !== spec && (
              <li className={"lu-spec-drop" + (targetCol === c ? " is-target" : "")} data-drop="spec">
                {t("game.lineup.spectate")}
              </li>
            )}
          </ul>
        </div>
      );
    }
    const lt = lineup.teams[c];
    const team = teams.find((x) => x.id === lt.id);
    const max = lt.max > 0 && lt.max <= 16 ? lt.max : 0;
    const full = max > 0 && list.length >= max;
    const open: number[] = [];
    for (let k = list.length; k < max; k++) open.push(k);
    return (
      <div className="lu-colwrap" key={"t" + lt.id}>
        <ul className="lu-col" data-col={c} aria-label={team?.name ?? ""}>
          <li className={"lu-head" + (targetCol === c ? " is-target" : "")}>
            <i className="rm-swatch" style={team ? { background: rgbOf(team.color) } : undefined} aria-hidden="true" />
            <span className="lu-team">{team?.name ?? ""}</span>
            <span className="rm-n">{max ? t("game.lineup.of", { n: num(list.length), max: num(max) }) : num(list.length)}</span>
            <span className="lu-head-note">{full ? t("game.lineup.full") : ""}</span>
          </li>
          {list.map((id, i) => row(id, c, i))}
          {open.map((k) => (
            <li className="lu-row is-open" key={"open" + k} data-key={`open-${lt.id}-${k}`} data-open={c}>
              <span className="lu-place">{num(k + 1)}</span>
              <span className="lu-open-cell">{t("game.lineup.open")}</span>
            </li>
          ))}
        </ul>
      </div>
    );
  });

  return (
    <section className="gm-panel gm-room gm-lineup" id="menu-lineup" aria-labelledby="lu-title" style={{ ["--lu-cols" as string]: shown.length }}>
      <header className="gm-head">
        <h2 className="gm-head-title" id="lu-title">
          {t("game.lineup.title")}
        </h2>
        <p className="gm-head-room">{room}</p>
      </header>
      <div className={"lu-cols" + (drag ? " is-dragging" : "")} ref={colsRef}>
        {columns}
      </div>
      <div className="lu-lanes">
        {onTeams && (
          <button className="lane" type="button" id="lu-teams" data-first="" onClick={onTeams}>
            {t("game.menu.teams")}
          </button>
        )}
        <button className="lane" type="button" id="lu-back" data-first={onTeams ? undefined : ""} onClick={onBack}>
          {t("common.back")}
        </button>
      </div>
    </section>
  );
}

// the same columns: for a caller that keeps the last lineup (no change, nothing drawn again)
export function sameLineup(a: Lineup, b: Lineup): boolean {
  return a.on === b.on && a.canManage === b.canManage && a.revision === b.revision && same(columnsOf(a), columnsOf(b)) && a.leaders.join() === b.leaders.join();
}
