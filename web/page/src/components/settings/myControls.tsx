// The Settings sheet's parts for settings profiles and My controls: the PROFILE switch in the plate and its menu, the band under the tabs while a
// profile is on, and CONTROLS' MY CONTROLS group (a row per control with its keys and what it does, ADD A CONTROL, and
// the editor that opens under a row the way the instant chats open). The look is the sheet's own (settings.css): rows,
// small acts, quiet hints; a profile's rows carry a small mark in --st-profile.
import { useEffect, useMemo, useRef, useState, type KeyboardEvent as ReactKeyboardEvent, type ReactNode } from "react";
import type { AaBinding } from "../../aa/types";
import { isDesktop } from "../../aa/host/interface";
import { t, type PlainKey } from "../../i18n";
import { actionOf, MAX_CONSOLE, MAX_CONTROL_NAME, MAX_CONTROLS, MAX_SETS, MAX_STEP_NAME, maxSteps, settable, type Control, type ControlKind, type Step } from "../../settings/controls";
import { PAGE_SETTINGS } from "../../settings/pageSettings";
import { MAIN, MAX_NAME, MAX_PROFILES, type Profiles } from "../../settings/profiles";
import { ALL_ROWS, optionText, rowOf, type Placed, type Row } from "../../settings/schema";
import { escapeValue, unescapeValue, type SettingsStore } from "../../settings/store";
import { useControls, useProfiles } from "../../settings/useMyControls";
import { Icon } from "../Icons";
import { Choice, RowShell, Segment, Slider, sliderWords, Switch, TextWell, type ShownOption } from "./controls";
import { KeyCells, type Capture, type RowNote } from "./keys";

// ---- the settings a control or a profile names ---------------------------------------------------

// the Settings row of a name (a game setting's row, or the row of a page setting)
export function rowOfName(name: string): Row | null {
  const page = PAGE_SETTINGS[name];
  if (page) return ALL_ROWS.find((p) => p.row.id === page.row)?.row ?? null;
  return rowOf(name)?.row ?? null;
}

export function settingLabel(name: string): string {
  const row = rowOfName(name);
  return row ? t(row.label) : name.toLowerCase().replace(/_/g, " ");
}

const pageOptions = (name: string): ShownOption[] =>
  name === "rc.hudStyle"
    ? [
        { value: "modern", label: t("settings.opt.modern") },
        { value: "classic", label: t("settings.opt.classic") }
      ]
    : [
        { value: "0", label: t("common.off") },
        { value: "1", label: t("common.on") }
      ];

// a value as its row says it: ON, CLASSIC, 90°, 6 m
export function settingWords(name: string, text: string): string {
  if (PAGE_SETTINGS[name]) return pageOptions(name).find((o) => o.value === text)?.label ?? text;
  const row = rowOfName(name);
  if (!row) return unescapeValue(text);
  switch (row.kind) {
    case "toggle":
      return text !== "0" && text !== "" ? t("common.on") : t("common.off");
    case "segment":
    case "choice": {
      const o = row.options.find((x) => Number(x.value) === Number(text) || x.value === text);
      return o ? optionText(o) : text;
    }
    case "slider": {
      const n = row.fromGame ? row.fromGame(text) : Number(text);
      return Number.isFinite(n) ? sliderWords(row, n) : text;
    }
    default:
      return unescapeValue(text);
  }
}

// the rows a control may pick: the sheet's own, with a game setting a client may set, shown in this build
function pickable(p: Placed): string | null {
  const row = p.row;
  if (row.desktopOnly && !isDesktop()) return null;
  if (row.browserOnly && isDesktop()) return null;
  for (const [key, s] of Object.entries(PAGE_SETTINGS)) if (s.row === row.id) return key;
  if (row.kind !== "toggle" && row.kind !== "segment" && row.kind !== "choice" && row.kind !== "slider" && row.kind !== "text") return null;
  return settable(row.name) ? row.name : null;
}

function onOff(name: string): boolean {
  if (PAGE_SETTINGS[name]) return PAGE_SETTINGS[name].values.join() === "0,1";
  const row = rowOfName(name);
  if (!row) return false;
  if (row.kind === "toggle") return true;
  return row.kind === "segment" && row.options.length === 2 && row.options.every((o) => o.value === "0" || o.value === "1");
}

const PICKS: Array<{ name: string; placed: Placed }> = ALL_ROWS.flatMap((p) => {
  const name = pickable(p);
  return name ? [{ name, placed: p }] : [];
}).filter((x, i, all) => all.findIndex((y) => y.name === x.name) === i);

// ---- the plate's PROFILE switch -------------------------------------------------------------------

export function ProfileSwitch() {
  const p = useProfiles();
  const [open, setOpen] = useState(false);
  const [naming, setNaming] = useState<"new" | "rename" | null>(null);
  const [draft, setDraft] = useState("");
  const [sure, setSure] = useState(false);
  const box = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) {
      setNaming(null);
      setSure(false);
      return;
    }
    const away = (e: PointerEvent) => {
      if (!box.current?.contains(e.target as Node)) setOpen(false);
    };
    window.addEventListener("pointerdown", away, true);
    window.requestAnimationFrame(() => box.current?.querySelector<HTMLElement>(".st-pmenu [role=menuitemradio][aria-checked=true]")?.focus({ preventScroll: true }));
    return () => window.removeEventListener("pointerdown", away, true);
  }, [open]);

  if (!p) return null;
  const active = p.active();
  const list = p.list();

  const close = () => {
    setOpen(false);
    window.requestAnimationFrame(() => box.current?.querySelector<HTMLElement>(".st-profile-act")?.focus({ preventScroll: true }));
  };

  const commitName = () => {
    const name = draft.trim();
    if (naming === "new") p.create(name || t("settings.profile.newName", { n: list.length + 1 }));
    else if (naming === "rename" && active && name) p.rename(active.id, name);
    close();
  };

  // the menu's own keys: Up / Down between its items, Esc closes it (not the sheet)
  const keys = (e: ReactKeyboardEvent<HTMLDivElement>) => {
    if (e.key === "Escape") {
      e.preventDefault();
      e.stopPropagation();
      if (naming) setNaming(null);
      else close();
      return;
    }
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      if ((e.target as HTMLElement).tagName === "INPUT") return;
      e.preventDefault();
      e.stopPropagation();
      const items = Array.from(box.current?.querySelectorAll<HTMLElement>(".st-pmenu button") ?? []);
      const at = items.indexOf(document.activeElement as HTMLElement);
      items[(at + (e.key === "ArrowDown" ? 1 : -1) + items.length) % items.length]?.focus({ preventScroll: true });
    }
  };

  const item = (id: string, name: string) => (
    <button
      key={id}
      className={"st-pmenu-item" + (p.activeId() === id ? " is-on" : "")}
      type="button"
      role="menuitemradio"
      aria-checked={p.activeId() === id}
      onClick={() => {
        p.use(id);
        close();
      }}
    >
      <span className="st-pmenu-mark" aria-hidden="true" />
      {name}
    </button>
  );

  return (
    <div className="st-profile" ref={box} onKeyDown={keys}>
      <button className={"st-act st-profile-act" + (active ? " is-profile" : "")} type="button" aria-haspopup="menu" aria-expanded={open} onClick={() => (open ? close() : setOpen(true))}>
        <span className="st-profile-key">{t("settings.profile.key")}</span>
        <span className="st-profile-name">{active ? active.name : t("settings.profile.main")}</span>
        <Icon name="chevron" className="st-profile-chev" />
      </button>
      {open && (
        <div className="st-pmenu" role="menu" aria-label={t("settings.profile.menu")}>
          {item(MAIN, t("settings.profile.main"))}
          {list.map((x) => item(x.id, x.name))}
          <div className="st-pmenu-line" role="separator" />
          {naming ? (
            <form
              className="st-pmenu-name"
              onSubmit={(e) => {
                e.preventDefault();
                commitName();
              }}
            >
              <input className="st-text" value={draft} maxLength={MAX_NAME} autoFocus spellCheck={false} autoComplete="off" aria-label={t("settings.mine.name")} onChange={(e) => setDraft(e.target.value)} />
              <button className="st-pmenu-item is-ink" type="submit">
                {t("settings.profile.save")}
              </button>
            </form>
          ) : (
            <>
              {list.length < MAX_PROFILES ? (
                <button
                  className="st-pmenu-item"
                  type="button"
                  role="menuitem"
                  onClick={() => {
                    setDraft(t("settings.profile.newName", { n: list.length + 1 }));
                    setNaming("new");
                  }}
                >
                  <Icon name="plus" className="st-pmenu-icon" />
                  {t("settings.profile.new")}
                </button>
              ) : (
                <p className="st-pmenu-say">{t("settings.profile.full")}</p>
              )}
              {active && (
                <>
                  <button
                    className="st-pmenu-item"
                    type="button"
                    role="menuitem"
                    onClick={() => {
                      setDraft(active.name);
                      setNaming("rename");
                    }}
                  >
                    {t("settings.profile.rename")}
                  </button>
                  <button
                    className={"st-pmenu-item" + (sure ? " is-ink" : "")}
                    type="button"
                    role="menuitem"
                    onClick={() => {
                      if (!sure) return setSure(true);
                      p.remove(active.id);
                      close();
                    }}
                  >
                    {sure ? t("settings.profile.deleteSure", { name: active.name }) : t("settings.profile.delete")}
                  </button>
                </>
              )}
            </>
          )}
        </div>
      )}
    </div>
  );
}

// ---- the band under the tabs ----------------------------------------------------------------------

export function ProfileBand({ showing, onShow }: { showing: boolean; onShow(): void }) {
  const p = useProfiles();
  const active = p?.active();
  if (!p || !active) return null;
  const n = Object.keys(active.values).length;
  return (
    <div className="st-band" role="status">
      <span className="st-band-say">
        {t("settings.band.say", { name: active.name.toUpperCase() })} {n ? t("settings.band.count", { n }) : t("settings.band.none")}
      </span>
      {n > 0 && (
        <button className="st-band-act" type="button" aria-pressed={showing} onClick={onShow}>
          {t("settings.band.show")}
        </button>
      )}
      <button className="st-band-act" type="button" onClick={() => p.use(MAIN)}>
        {t("settings.band.useMain")}
      </button>
    </div>
  );
}

// the rows the profile that is on sets (the band's SHOW THEM), in the sheet's order
export function profileRows(p: Profiles | null): Placed[] {
  const active = p?.active();
  if (!active) return [];
  const names = Object.keys(active.values);
  return ALL_ROWS.filter((x) => {
    const page = Object.entries(PAGE_SETTINGS).find(([, s]) => s.row === x.row.id)?.[0];
    if (page) return names.includes(page);
    return "name" in x.row && typeof x.row.name === "string" && names.includes(x.row.name);
  });
}

// ---- MY CONTROLS ----------------------------------------------------------------------------------

interface MineProps {
  store: SettingsStore;
  bindings: AaBinding[];
  capture: Capture | null;
  notes: Record<string, RowNote | null | undefined>;
  onCapture(c: Capture | null): void;
}

export const controlRowId = (n: number) => "control-" + n;

const stepName = (s: Step, i: number) => s.name || t("settings.mine.step", { n: i + 1 });

// what a control does, in a line: PREDICT OBJECTS  OFF ⇄ ON, START CAMERA  CUSTOM → SMART, PROFILE  FORT → SUMO
export function controlSummary(c: Control, profileName: (id: string) => string): string {
  if (!c.steps.length) return t("settings.mine.empty");
  const names = c.steps.map((s, i) => (s.profile && !s.name ? profileName(s.profile) : stepName(s, i)));
  const one = new Set(c.steps.flatMap((s) => Object.keys(s.set)));
  const joined = names.join(c.steps.length === 2 ? " ⇄ " : " → ");
  if (c.steps.every((s) => s.profile && !Object.keys(s.set).length)) return t("settings.profile.key") + "  " + joined;
  if (one.size === 1) return settingLabel([...one][0]) + "  " + joined;
  return joined;
}

export function MyControls({ store, bindings, capture, notes, onCapture }: MineProps) {
  const cs = useControls();
  const p = useProfiles();
  const [openId, setOpenId] = useState<string | null>(null);
  const [adding, setAdding] = useState<ControlKind | null>(null);
  const [notice, setNotice] = useState<PlainKey | null>(null);
  if (!cs) return null;
  const list = cs.list();
  const profiles = p?.list() ?? [];
  const profileName = (id: string) => (id === MAIN ? t("settings.profile.main") : profiles.find((x) => x.id === id)?.name ?? "?");

  const make = (kind: ControlKind, name: string, steps: Step[]) => {
    const c = cs.add(kind, name, steps);
    setAdding(null);
    if (!c) return setNotice("settings.mine.full");
    setOpenId(c.id);
    window.requestAnimationFrame(() => document.getElementById("st-" + controlRowId(c.n))?.scrollIntoView?.({ block: "nearest" }));
  };

  const start = (kind: ControlKind) => {
    setNotice(null);
    if (list.length >= MAX_CONTROLS) return setNotice("settings.mine.full");
    if (kind === "flip") return setAdding("flip");
    if (kind === "profiles") {
      if (!profiles.length) return setNotice("settings.mine.needProfiles");
      return make("profiles", "", [MAIN, ...profiles.map((x) => x.id)].slice(0, maxSteps("profiles")).map((id) => ({ name: "", set: {}, console: "", profile: id })));
    }
    make("cycle", "", [1, 2].map((n) => ({ name: t("settings.mine.step", { n }), set: {}, console: "", profile: "" })));
  };

  const remove = (c: Control) => {
    for (const b of bindings) if (b.action === actionOf(c.n)) store.unbind(b.keysym);
    cs.remove(c.id);
    setOpenId(null);
  };

  return (
    <div className="st-mine">
      <p className="st-group-say">{t("settings.mine.say")}</p>
      {list.map((c) => {
        const rowId = controlRowId(c.n);
        const note = notes[rowId];
        const open = openId === c.id;
        return (
          <div className={"st-mine-one" + (open ? " is-open" : "")} key={c.id}>
            <RowShell
              id={rowId}
              label={
                <>
                  <span className="st-mine-name">{c.name || t("settings.mine.unnamed", { n: c.n })}</span>
                  <span className="st-mine-sum">{controlSummary(c, profileName)}</span>
                </>
              }
              hint={
                note ? (
                  <span className="st-keynote">
                    {note.text}
                    {note.undo && (
                      <button className="pf-row-act" type="button" onClick={note.undo}>
                        {t("settings.keys.undo")}
                      </button>
                    )}
                  </span>
                ) : undefined
              }
            >
              <div className="st-mine-ctl">
                <KeyCells id={rowId} action={actionOf(c.n)} player={1} bindings={bindings} capture={capture} onCapture={onCapture} onUnbind={(k) => store.unbind(k)} />
                <button className="st-act" type="button" aria-expanded={open} onClick={() => setOpenId(open ? null : c.id)}>
                  {open ? t("settings.mine.done") : t("settings.mine.edit")}
                </button>
              </div>
            </RowShell>
            {open && <ControlEditor key={c.id} c={c} store={store} profiles={profiles.map((x) => ({ value: x.id, label: x.name }))} onChange={(patch) => cs.update(c.id, patch)} onDelete={() => remove(c)} onDone={() => setOpenId(null)} />}
          </div>
        );
      })}
      <RowShell id="my-controls-add" label={t("settings.mine.add")} hint={notice ? t(notice) : undefined} wide>
        <div className="st-mine-adds">
          <button className="st-act" type="button" data-nav="" aria-pressed={adding === "flip"} onClick={() => (adding === "flip" ? setAdding(null) : start("flip"))}>
            {t("settings.mine.flip")}
          </button>
          <button className="st-act" type="button" onClick={() => start("cycle")}>
            {t("settings.mine.cycle")}
          </button>
          <button className="st-act" type="button" onClick={() => start("profiles")}>
            {t("settings.mine.profiles")}
          </button>
        </div>
      </RowShell>
      {adding === "flip" && (
        <SettingPicker
          id="my-controls-pick"
          onOff
          onPick={(name) => {
            make("flip", settingLabel(name), [
              { name: t("common.off"), set: { [name]: "0" }, console: "", profile: "" },
              { name: t("common.on"), set: { [name]: "1" }, console: "", profile: "" }
            ]);
          }}
          onCancel={() => setAdding(null)}
        />
      )}
    </div>
  );
}

// ---- the picker: the sheet's FIND, limited to the rows a control may set ----------------------------

function SettingPicker({ id, onOff: only, exclude, onPick, onCancel }: { id: string; onOff?: boolean; exclude?: string[]; onPick(name: string): void; onCancel(): void }) {
  const [q, setQ] = useState("");
  const hits = useMemo(() => {
    const words = q.toLocaleLowerCase().replace(/_/g, " ").split(/\s+/).filter(Boolean);
    return PICKS.filter((x) => (!only || onOff(x.name)) && !exclude?.includes(x.name))
      .filter((x) => {
        if (!words.length) return true;
        const hay = [t(x.placed.row.label), x.name, ...(x.placed.row.keywords ?? [])].join(" ").toLocaleLowerCase().replace(/_/g, " ");
        return words.every((w) => hay.includes(w));
      })
      .slice(0, 8);
  }, [q, only, exclude]);
  return (
    <div className="st-pick" id={"st-" + id}>
      <div className="pf-well st-find st-pick-find">
        <label className="pf-key" htmlFor={"st-" + id + "-q"}>
          {t("settings.mine.pick")}
        </label>
        <input
          className="pf-input"
          id={"st-" + id + "-q"}
          value={q}
          autoFocus
          spellCheck={false}
          autoComplete="off"
          placeholder={t("settings.mine.pickPlaceholder")}
          onChange={(e) => setQ(e.target.value)}
          onKeyDown={(e) => {
            if (e.key === "Escape") {
              e.preventDefault();
              e.stopPropagation();
              onCancel();
            } else if (e.key === "Enter" && hits.length) {
              e.preventDefault();
              e.stopPropagation();
              onPick(hits[0].name);
            }
          }}
        />
      </div>
      {hits.length === 0 && <p className="st-group-say">{t("settings.mine.none")}</p>}
      <div className="st-pick-list">
        {hits.map((x) => (
          <button key={x.name} className="st-pick-item" type="button" data-nav="" onClick={() => onPick(x.name)}>
            <span>{t(x.placed.row.label)}</span>
            <span className="st-pick-tab">{t(("settings.tab." + x.placed.tab) as PlainKey)}</span>
          </button>
        ))}
      </div>
    </div>
  );
}

// ---- the editor --------------------------------------------------------------------------------

interface EditorProps {
  c: Control;
  store: SettingsStore;
  profiles: ShownOption[];
  onChange(patch: Partial<Pick<Control, "name" | "steps">>): void;
  onDelete(): void;
  onDone(): void;
}

function ControlEditor({ c, store, profiles, onChange, onDelete, onDone }: EditorProps) {
  const [picking, setPicking] = useState<number | null>(null);
  const [sure, setSure] = useState(false);
  const [dragFrom, setDragFrom] = useState<number | null>(null);
  const base = "mc-" + c.id;
  const steps = c.steps;
  const setSteps = (next: Step[]) => onChange({ steps: next });
  const setStep = (i: number, patch: Partial<Step>) => setSteps(steps.map((s, j) => (j === i ? { ...s, ...patch } : s)));
  const move = (from: number, to: number) => {
    if (to < 0 || to >= steps.length || from === to) return;
    const next = [...steps];
    const [s] = next.splice(from, 1);
    next.splice(to, 0, s);
    setSteps(next);
  };
  const profileOptions: ShownOption[] = [{ value: "", label: t("settings.mine.noProfile") }, { value: MAIN, label: t("settings.profile.main") }, ...profiles];
  // a new setting starts at the value it has now
  const now = (name: string) => (PAGE_SETTINGS[name] ? PAGE_SETTINGS[name].get() : store.get(name).value);

  return (
    <div className="st-mine-edit">
      <RowShell id={base + "-name"} label={t("settings.mine.name")}>
        <TextWell id={base + "-name"} value={c.name} max={MAX_CONTROL_NAME} placeholder={t("settings.mine.unnamed", { n: c.n })} onCommit={(x) => onChange({ name: x })} />
      </RowShell>
      {steps.map((s, i) => {
        const sid = base + "-s" + i;
        const names = Object.keys(s.set);
        return (
          <section
            className={"st-step" + (dragFrom === i ? " is-dragged" : "")}
            key={i}
            aria-label={stepName(s, i)}
            onDragOver={(e) => {
              if (dragFrom === null) return;
              e.preventDefault();
              e.stopPropagation();
            }}
            onDrop={(e) => {
              if (dragFrom === null) return;
              e.preventDefault();
              e.stopPropagation();
              move(dragFrom, i);
              setDragFrom(null);
            }}
          >
            <RowShell
              id={sid}
              label={
                <span className="st-step-head">
                  <span
                    className="st-step-grip"
                    draggable
                    data-tip={t("settings.mine.drag")}
                    aria-hidden="true"
                    onDragStart={(e) => {
                      e.dataTransfer.effectAllowed = "move";
                      e.dataTransfer.setData("text/plain", String(i));
                      setDragFrom(i);
                    }}
                    onDragEnd={() => setDragFrom(null)}
                  />
                  {t("settings.mine.step", { n: i + 1 })}
                </span>
              }
            >
              <div className="st-step-acts">
                <TextWell id={sid + "-name"} value={s.name} max={MAX_STEP_NAME} placeholder={t("settings.mine.stepName")} onCommit={(x) => setStep(i, { name: x })} />
                <button className="st-act st-icon-act" type="button" disabled={i === 0} aria-label={t("settings.mine.up")} data-tip={t("settings.mine.up")} onClick={() => move(i, i - 1)}>
                  <Icon name="arrow-up" />
                </button>
                <button className="st-act st-icon-act" type="button" disabled={i === steps.length - 1} aria-label={t("settings.mine.down")} data-tip={t("settings.mine.down")} onClick={() => move(i, i + 1)}>
                  <Icon name="arrow-down" />
                </button>
                <button className="st-act st-icon-act" type="button" disabled={steps.length <= 1} aria-label={t("settings.mine.remove")} data-tip={t("settings.mine.remove")} onClick={() => setSteps(steps.filter((_, j) => j !== i))}>
                  <Icon name="x" />
                </button>
              </div>
            </RowShell>
            {names.map((name) => (
              <RowShell key={name} id={sid + "-" + name} label={<span className="st-step-sub">{settingLabel(name)}</span>}>
                <div className="st-step-acts">
                  <StepValue
                    id={sid + "-" + name}
                    name={name}
                    value={s.set[name]}
                    onChange={(v) => setStep(i, { set: { ...s.set, [name]: v } })}
                  />
                  <button
                    className="st-act st-icon-act"
                    type="button"
                    aria-label={t("settings.mine.remove")}
                    data-tip={t("settings.mine.remove")}
                    onClick={() => {
                      const set = { ...s.set };
                      delete set[name];
                      setStep(i, { set });
                    }}
                  >
                    <Icon name="x" />
                  </button>
                </div>
              </RowShell>
            ))}
            {picking === i ? (
              <SettingPicker
                id={sid + "-pick"}
                exclude={names}
                onPick={(name) => {
                  setStep(i, { set: { ...s.set, [name]: now(name) } });
                  setPicking(null);
                }}
                onCancel={() => setPicking(null)}
              />
            ) : (
              names.length < MAX_SETS && (
                <RowShell id={sid + "-add"} label="">
                  <button className="st-act" type="button" onClick={() => setPicking(i)}>
                    <Icon name="plus" className="st-act-mark" />
                    {t("settings.mine.addSetting")}
                  </button>
                </RowShell>
              )
            )}
            <RowShell id={sid + "-profile"} label={<span className="st-step-sub">{t("settings.mine.profile")}</span>}>
              <Choice id={sid + "-profile"} options={profileOptions} value={s.profile} words={profileOptions.find((o) => o.value === s.profile)?.label ?? "?"} onChange={(v) => setStep(i, { profile: v })} />
            </RowShell>
            <RowShell id={sid + "-console"} label={<span className="st-step-sub">{t("settings.mine.console")}</span>} wide hint={i === 0 ? t("settings.mine.consoleHint") : undefined}>
              <ConsoleBox id={sid + "-console"} value={s.console} onCommit={(x) => setStep(i, { console: x })} />
            </RowShell>
          </section>
        );
      })}
      <div className="st-mine-foot">
        {steps.length < maxSteps(c.kind) && (
          <button className="st-act" type="button" onClick={() => setSteps([...steps, { name: t("settings.mine.step", { n: steps.length + 1 }), set: {}, console: "", profile: "" }])}>
            <Icon name="plus" className="st-act-mark" />
            {t("settings.mine.addStep")}
          </button>
        )}
        <span className="st-mine-gap" />
        <button className={"st-act" + (sure ? " st-act-ink" : "")} type="button" onClick={() => (sure ? onDelete() : setSure(true))}>
          {sure ? t("settings.mine.deleteSure") : t("settings.mine.delete")}
        </button>
        <button className="st-act st-act-ink" type="button" onClick={onDone}>
          {t("settings.mine.done")}
        </button>
      </div>
    </div>
  );
}

// a step's value with its row's own control
function StepValue({ id, name, value, onChange }: { id: string; name: string; value: string; onChange(v: string): void }): ReactNode {
  if (PAGE_SETTINGS[name]) {
    if (name === "rc.hudStyle") return <Segment id={id} options={pageOptions(name)} value={value} onChange={onChange} />;
    return <Switch id={id} on={value === "1"} onChange={(on) => onChange(on ? "1" : "0")} />;
  }
  const row = rowOfName(name);
  switch (row?.kind) {
    case "toggle":
      return <Switch id={id} on={value !== "0" && value !== ""} onChange={(on) => onChange(on ? "1" : "0")} />;
    case "segment":
      return <Segment id={id} options={row.options.map((o) => ({ value: o.value, label: optionText(o) }))} value={value} onChange={onChange} />;
    case "choice":
      return <Choice id={id} options={row.options.map((o) => ({ value: o.value, label: optionText(o) }))} value={value} onChange={onChange} />;
    case "slider": {
      const n = row.fromGame ? row.fromGame(value) : Number(value);
      return <Slider id={id} row={row} value={n} onChange={(x) => onChange(row.toGame ? row.toGame(x) : String(x))} />;
    }
    default:
      // shown as typed, kept as getConfig gives it (a step's value is set and matched in that form)
      return <TextWell id={id} value={unescapeValue(value)} max={64} onCommit={(x) => onChange(escapeValue(x))} />;
  }
}

// the console lines of a step (ADVANCED): kept as typed, sent when the field is left
function ConsoleBox({ id, value, onCommit }: { id: string; value: string; onCommit(v: string): void }) {
  const [draft, setDraft] = useState(value);
  const focused = useRef(false);
  useEffect(() => {
    if (!focused.current) setDraft(value);
  }, [value]);
  return (
    <textarea
      className="st-text st-console"
      id={"st-" + id + "-ctl"}
      value={draft}
      rows={2}
      maxLength={MAX_CONSOLE}
      spellCheck={false}
      autoComplete="off"
      aria-labelledby={"st-" + id + "-key"}
      placeholder="INCLUDE cam1.cfg"
      onFocus={() => (focused.current = true)}
      onChange={(e) => setDraft(e.target.value)}
      onKeyDown={(e) => {
        // Esc leaves the field (the sheet's Esc then goes back)
        if (e.key === "Escape") (e.target as HTMLTextAreaElement).blur();
      }}
      onBlur={() => {
        focused.current = false;
        if (draft !== value) onCommit(draft);
      }}
    />
  );
}
