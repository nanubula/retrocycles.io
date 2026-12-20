// The Settings sheet's parts for settings profiles and My controls: the PROFILE switch in the plate and its menu, the band under the tabs while a
// profile is on, and CONTROLS' MY CONTROLS group (a row per control with its keys and what it does, ADD A CONTROL with
// its one question, and the press table that opens under a row the way the instant chats open: a line per press, a
// column per setting). The look is the sheet's own (settings.css): rows, small acts, quiet hints; a profile's rows carry
// a small mark in --st-profile. No HTML drag anywhere here: its drag loop froze the desktop app (WebView2 over the game).
import { useEffect, useMemo, useRef, useState, type KeyboardEvent as ReactKeyboardEvent, type ReactNode } from "react";
import { createPortal } from "react-dom";
import type { AaBinding } from "../../aa/types";
import { isDesktop } from "../../aa/host/interface";
import { t, type PlainKey } from "../../i18n";
import { actionOf, addColumn, autoName, controlColumns, copyLast, fillStep, freshSteps, MAX_CONSOLE, MAX_CONTROL_NAME, MAX_CONTROLS, MAX_SETS, maxSteps, removeColumn, settable, type Control, type ControlKind, type ControlWords, type Step } from "../../settings/controls";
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

// the words of a control's automatic name (autoName): PREDICT OBJECTS  OFF ⇄ ON, FIELD OF VIEW  90° → 110°
const controlWords = (profileName: (id: string) => string): ControlWords => ({
  label: settingLabel,
  value: settingWords,
  profile: profileName,
  profileKey: t("settings.profile.key"),
  presses: (n) => t("settings.mine.presses", { n })
});

type Start = "flip" | "cycle" | "profiles";

// a setting's value now (a page setting's, or the game's)
const nowIn = (store: SettingsStore) => (name: string): string => (PAGE_SETTINGS[name] ? PAGE_SETTINGS[name].get() : store.get(name).value);

// GO THROUGH VIEWS OR VALUES offers these first
const LIKELY = ["START_CAM_1", "START_FOV_1", "CAMERA_CUSTOM_BACK", "CAMERA_CUSTOM_RISE"];

export function MyControls({ store, bindings, capture, notes, onCapture }: MineProps) {
  const cs = useControls();
  const p = useProfiles();
  const [openId, setOpenId] = useState<string | null>(null);
  // ADD A CONTROL: the question, then the picker (one on / off setting, or the settings the views go through)
  const [adding, setAdding] = useState<"ask" | "flip" | "views" | null>(null);
  const [notice, setNotice] = useState<PlainKey | null>(null);
  if (!cs) return null;
  const list = cs.list();
  const profiles = p?.list() ?? [];
  const profileName = (id: string) => (id === MAIN ? t("settings.profile.main") : profiles.find((x) => x.id === id)?.name ?? "?");

  // a new control opens its table and asks for its key at once (Esc: no key yet, the control stays)
  const make = (kind: ControlKind, steps: Step[]) => {
    const c = cs.add(kind, "", steps);
    setAdding(null);
    if (!c) return setNotice("settings.mine.full");
    setOpenId(c.id);
    onCapture({ action: actionOf(c.n), player: 1, replace: null });
    window.requestAnimationFrame(() => document.getElementById("st-" + controlRowId(c.n))?.scrollIntoView?.({ block: "nearest" }));
  };

  const ask = () => {
    setNotice(null);
    if (adding) return setAdding(null);
    if (list.length >= MAX_CONTROLS) return setNotice("settings.mine.full");
    setAdding("ask");
  };

  const start = (kind: Start) => {
    setNotice(null);
    if (kind === "flip") return setAdding("flip");
    if (kind === "cycle") return setAdding("views");
    if (!profiles.length) return setNotice("settings.mine.needProfiles");
    make("profiles", [MAIN, ...profiles.map((x) => x.id)].slice(0, maxSteps("profiles")).map((id) => ({ name: "", set: {}, console: "", profile: id })));
  };

  const remove = (c: Control) => {
    for (const b of bindings) if (b.action === actionOf(c.n)) store.unbind(b.keysym);
    cs.remove(c.id);
    setOpenId(null);
  };

  const choices: Array<{ kind: Start; say: PlainKey; like: PlainKey }> = [
    { kind: "flip", say: "settings.mine.flip", like: "settings.mine.flipLike" },
    { kind: "cycle", say: "settings.mine.cycle", like: "settings.mine.cycleLike" },
    ...(p ? [{ kind: "profiles" as const, say: "settings.mine.profiles" as const, like: "settings.mine.profilesLike" as const }] : [])
  ];

  return (
    <div className="st-mine">
      <p className="st-group-say">{t("settings.mine.say")}</p>
      {list.map((c) => {
        const rowId = controlRowId(c.n);
        const note = notes[rowId];
        const open = openId === c.id;
        const auto = autoName(c.steps, controlWords(profileName));
        return (
          <div className={"st-mine-one" + (open ? " is-open" : "")} key={c.id}>
            <RowShell
              id={rowId}
              label={
                // the player's name over what it does; else what it does is its name
                c.name || !auto ? (
                  <>
                    <span className="st-mine-name">{c.name || t("settings.mine.unnamed", { n: c.n })}</span>
                    <span className="st-mine-sum">{auto || t("settings.mine.empty")}</span>
                  </>
                ) : (
                  <span className="st-mine-name">{auto}</span>
                )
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
            {open && (
              <ControlEditor
                key={c.id}
                c={c}
                store={store}
                profiles={p ? profiles.map((x) => ({ value: x.id, label: x.name })) : null}
                words={controlWords(profileName)}
                onChange={(patch) => cs.update(c.id, patch)}
                onDelete={() => remove(c)}
                onDone={() => setOpenId(null)}
              />
            )}
          </div>
        );
      })}
      <RowShell id="my-controls-add" label="" hint={notice ? t(notice) : undefined}>
        <button className="st-act" type="button" data-nav="" aria-expanded={!!adding} onClick={ask}>
          <Icon name="plus" className="st-act-mark" />
          {t("settings.mine.add")}
        </button>
      </RowShell>
      {adding === "ask" && (
        <div
          className="st-pick st-ask"
          role="group"
          aria-labelledby="st-my-controls-ask"
          onKeyDown={(e) => {
            if (e.key !== "Escape") return;
            e.preventDefault();
            e.stopPropagation();
            setAdding(null);
          }}
        >
          <p className="st-ask-q" id="st-my-controls-ask">
            {t("settings.mine.ask")}
          </p>
          <div className="st-pick-list">
            {choices.map((x, i) => (
              <button key={x.kind} className="st-pick-item" type="button" data-nav="" autoFocus={i === 0} onClick={() => start(x.kind)}>
                <span>{t(x.say)}</span>
                <span className="st-pick-tab">{t(x.like)}</span>
              </button>
            ))}
          </div>
        </div>
      )}
      {adding === "flip" && (
        <SettingPicker
          id="my-controls-pick"
          onOff
          onPick={(name) => {
            make("flip", [
              { name: "", set: { [name]: "0" }, console: "", profile: "" },
              { name: "", set: { [name]: "1" }, console: "", profile: "" }
            ]);
          }}
          onCancel={() => setAdding("ask")}
        />
      )}
      {adding === "views" && <SettingsPicker id="my-controls-views" onDone={(names) => make("cycle", freshSteps(names, nowIn(store)))} onCancel={() => setAdding("ask")} />}
    </div>
  );
}

// ---- the pickers: the sheet's FIND, limited to the rows a control may set ----------------------------

function findPicks(q: string, keep: (name: string) => boolean): Array<{ name: string; placed: Placed }> {
  const words = q.toLocaleLowerCase().replace(/_/g, " ").split(/\s+/).filter(Boolean);
  return PICKS.filter((x) => keep(x.name)).filter((x) => {
    if (!words.length) return true;
    const hay = [t(x.placed.row.label), x.name, ...(x.placed.row.keywords ?? [])].join(" ").toLocaleLowerCase().replace(/_/g, " ");
    return words.every((w) => hay.includes(w));
  });
}

function PickFind({ id, q, onQ, onEnter, onCancel }: { id: string; q: string; onQ(q: string): void; onEnter(): void; onCancel(): void }) {
  return (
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
        onChange={(e) => onQ(e.target.value)}
        onKeyDown={(e) => {
          if (e.key === "Escape") {
            e.preventDefault();
            e.stopPropagation();
            onCancel();
          } else if (e.key === "Enter") {
            e.preventDefault();
            e.stopPropagation();
            onEnter();
          }
        }}
      />
    </div>
  );
}

// where a pick lives in Settings, for its hover: CAMERA › STARTING CAMERA
const pickWhere = (x: { placed: Placed }) => t(("settings.tab." + x.placed.tab) as PlainKey) + " › " + t(x.placed.row.label);

// a pick's name as the game knows it (PREDICT_OBJECTS); a page setting has none, so it keeps its Settings label
const pickName = (x: { name: string; placed: Placed }) => (PAGE_SETTINGS[x.name] ? t(x.placed.row.label) : x.name);


// one setting
function SettingPicker({ id, onOff: only, exclude, onPick, onCancel }: { id: string; onOff?: boolean; exclude?: string[]; onPick(name: string): void; onCancel(): void }) {
  const [q, setQ] = useState("");
  const hits = useMemo(() => findPicks(q, (n) => (!only || onOff(n)) && !exclude?.includes(n)).slice(0, 8), [q, only, exclude]);
  return (
    <div className="st-pick" id={"st-" + id}>
      <PickFind id={id} q={q} onQ={setQ} onEnter={() => hits.length && onPick(hits[0].name)} onCancel={onCancel} />
      {hits.length === 0 && <p className="st-group-say">{t("settings.mine.none")}</p>}
      <div className="st-pick-list">
        {hits.map((x) => (
          <button key={x.name} className="st-pick-item" type="button" data-nav="" data-tip={pickWhere(x)} aria-description={pickWhere(x)} onClick={() => onPick(x.name)}>
            <span className="st-pick-game">{pickName(x)}</span>
          </button>
        ))}
      </div>
    </div>
  );
}

// the settings a new table goes through: the likely ones first, each picked or not, then MAKE THE CONTROL
function SettingsPicker({ id, onDone, onCancel }: { id: string; onDone(names: string[]): void; onCancel(): void }) {
  const [q, setQ] = useState("");
  const [picked, setPicked] = useState<string[]>([]);
  const hits = useMemo(() => {
    const found = findPicks(q, (n) => !picked.includes(n));
    if (!q.trim()) found.sort((a, b) => (LIKELY.includes(b.name) ? 1 : 0) - (LIKELY.includes(a.name) ? 1 : 0));
    // the picked ones stay at the top, whatever is typed
    return [...PICKS.filter((x) => picked.includes(x.name)), ...found].slice(0, Math.max(8, picked.length + 4));
  }, [q, picked]);
  const flip = (name: string) => setPicked((now) => (now.includes(name) ? now.filter((x) => x !== name) : now.length < MAX_SETS ? [...now, name] : now));
  return (
    <div className="st-pick" id={"st-" + id}>
      <p className="st-ask-q">{t("settings.mine.which")}</p>
      <PickFind id={id} q={q} onQ={setQ} onEnter={() => (picked.length && !q.trim() ? onDone(picked) : hits.find((x) => !picked.includes(x.name)) && flip(hits.find((x) => !picked.includes(x.name))!.name))} onCancel={onCancel} />
      <div className="st-pick-list">
        {hits.map((x) => {
          const on = picked.includes(x.name);
          return (
            <button key={x.name} className={"st-pick-item" + (on ? " is-on" : "")} type="button" data-nav="" aria-pressed={on} data-tip={pickWhere(x)} aria-description={pickWhere(x)} onClick={() => flip(x.name)}>
              <span className="st-pick-name">
                <span className="st-pick-box" aria-hidden="true">
                  {on && <Icon name="check" />}
                </span>
                <span className="st-pick-game">{pickName(x)}</span>
              </span>
            </button>
          );
        })}
      </div>
      <div className="st-mine-foot">
        <span className="st-mine-gap" />
        <button className="st-act" type="button" onClick={onCancel}>
          {t("settings.mine.back")}
        </button>
        <button className="st-act st-act-ink" type="button" disabled={!picked.length} onClick={() => onDone(picked)}>
          {t("settings.mine.make")}
        </button>
      </div>
    </div>
  );
}

// ---- the editor: a table, a line per press and a column per setting -----------------------------

interface EditorProps {
  c: Control;
  store: SettingsStore;
  profiles: ShownOption[] | null; // null: this game has no profiles
  words: ControlWords;
  onChange(patch: Partial<Pick<Control, "name" | "steps">>): void;
  onDelete(): void;
  onDone(): void;
}

function ControlEditor({ c, store, profiles, words, onChange, onDelete, onDone }: EditorProps) {
  const [picking, setPicking] = useState(false);
  const [sure, setSure] = useState(false);
  // a PROFILE or CONSOLE column shows when a press uses it, or once it is added
  const [withProfile, setWithProfile] = useState(false);
  const [withConsole, setWithConsole] = useState(false);
  const base = "mc-" + c.id;
  const steps = c.steps;
  const cols = controlColumns(steps);
  const profileCol = steps.some((s) => s.profile) || withProfile;
  const consoleCol = steps.some((s) => s.console) || withConsole;
  const setSteps = (next: Step[]) => onChange({ steps: next });
  const setStep = (i: number, patch: Partial<Step>) => setSteps(steps.map((s, j) => (j === i ? { ...s, ...patch } : s)));
  const move = (from: number, to: number) => {
    if (to < 0 || to >= steps.length || from === to) return;
    const next = [...steps];
    const [s] = next.splice(from, 1);
    next.splice(to, 0, s);
    setSteps(next);
    window.requestAnimationFrame(() => document.getElementById("st-" + base + "-p" + to + "-more")?.focus({ preventScroll: true }));
  };
  const profileOptions: ShownOption[] = [{ value: "", label: t("settings.mine.noProfile") }, { value: MAIN, label: t("settings.profile.main") }, ...(profiles ?? [])];
  // a setting starts at the value it has now
  const now = nowIn(store);
  const addPress = () => {
    setSteps([...steps, copyLast(steps)]);
    window.requestAnimationFrame(() => document.getElementById("st-" + base + "-p" + steps.length + "-more")?.focus({ preventScroll: true }));
  };
  // a fresh table (every press the same) says how to use it; the console hint only with a console column
  const same = steps.length > 1 && cols.length > 0 && steps.every((s) => cols.every((k) => s.set[k] === steps[0].set[k]));
  const headCell = (id: string, label: string, onRemove: () => void) => (
    <th scope="col" key={id}>
      <span className="st-press-head">
        {label}
        <button className="st-press-x" type="button" aria-label={t("settings.mine.removeColumn", { name: label })} data-tip={t("settings.mine.removeColumn", { name: label })} onClick={onRemove}>
          <Icon name="x" />
        </button>
      </span>
    </th>
  );
  // a cell's own label for its control (the control is labelled by "st-<id>-key")
  const cellKey = (id: string, label: string, i: number) => (
    <span className="st-vh" id={"st-" + id + "-key"}>
      {label} {t("settings.mine.press", { n: i + 1 })}
    </span>
  );

  return (
    <div className="st-mine-edit">
      <RowShell id={base + "-name"} label={t("settings.mine.name")}>
        <TextWell id={base + "-name"} value={c.name} max={MAX_CONTROL_NAME} placeholder={autoName(steps, words) || t("settings.mine.unnamed", { n: c.n })} onCommit={(x) => onChange({ name: x })} />
      </RowShell>
      {same ? <p className="st-hint st-press-help">{t("settings.mine.tableNew")}</p> : !cols.length && !profileCol && !consoleCol ? <p className="st-hint st-press-help">{t("settings.mine.tableEmpty")}</p> : null}
      <div className="st-press-box">
        <table className="st-press">
          <thead>
            <tr>
              <th scope="col" className="st-press-n">
                <span className="st-vh">{t("settings.mine.pressCol")}</span>
              </th>
              {cols.map((name) => headCell(name, settingLabel(name), () => setSteps(removeColumn(steps, name))))}
              {profileCol &&
                headCell("profile", t("settings.profile.key"), () => {
                  setWithProfile(false);
                  setSteps(steps.map((s) => ({ ...s, profile: "" })));
                })}
              {consoleCol &&
                headCell("console", t("settings.mine.console"), () => {
                  setWithConsole(false);
                  setSteps(steps.map((s) => ({ ...s, console: "" })));
                })}
            </tr>
          </thead>
          <tbody>
            {steps.map((s, i) => {
              const pid = base + "-p" + i;
              return (
                <tr className="st-press-line" key={i} id={"st-" + pid}>
                  <th scope="row" className="st-press-n">
                    <span className="st-press-id">
                      <span className="st-press-num">{i + 1}</span>
                      {s.name && (
                        <span className="st-press-name" data-tip={s.name}>
                          {s.name}
                        </span>
                      )}
                      <PressMenu
                        id={pid + "-more"}
                        n={i + 1}
                        items={[
                          { say: t("settings.mine.useNow"), off: !cols.length, run: () => setStep(i, fillStep(s, cols, now)) },
                          { say: t("settings.mine.up"), off: i === 0, run: () => move(i, i - 1) },
                          { say: t("settings.mine.down"), off: i === steps.length - 1, run: () => move(i, i + 1) },
                          { say: t("settings.mine.remove"), off: steps.length <= 1, run: () => setSteps(steps.filter((_, j) => j !== i)) }
                        ]}
                      />
                    </span>
                  </th>
                  {cols.map((name) => {
                    const id = pid + "-" + name;
                    return (
                      <td key={name}>
                        {cellKey(id, settingLabel(name), i)}
                        {name in s.set ? (
                          <StepValue id={id} name={name} value={s.set[name]} onChange={(v) => setStep(i, { set: { ...s.set, [name]: v } })} />
                        ) : (
                          <button
                            className="st-press-unset"
                            id={"st-" + id + "-ctl"}
                            type="button"
                            data-nav=""
                            aria-labelledby={"st-" + id + "-key"}
                            data-tip={t("settings.mine.unset")}
                            disabled={Object.keys(s.set).length >= MAX_SETS}
                            onClick={() => setStep(i, { set: { ...s.set, [name]: now(name) } })}
                          >
                            —
                          </button>
                        )}
                      </td>
                    );
                  })}
                  {profileCol && (
                    <td>
                      {cellKey(pid + "-profile", t("settings.profile.key"), i)}
                      <Choice id={pid + "-profile"} options={profileOptions} value={s.profile} words={profileOptions.find((o) => o.value === s.profile)?.label ?? "?"} onChange={(v) => setStep(i, { profile: v })} />
                    </td>
                  )}
                  {consoleCol && (
                    <td className="st-press-console">
                      {cellKey(pid + "-console", t("settings.mine.console"), i)}
                      <ConsoleBox id={pid + "-console"} value={s.console} onCommit={(x) => setStep(i, { console: x })} />
                    </td>
                  )}
                </tr>
              );
            })}
          </tbody>
        </table>
      </div>
      <div className="st-mine-foot st-press-adds">
        {steps.length < maxSteps(c.kind) && (
          <button className="st-act" type="button" onClick={addPress}>
            <Icon name="plus" className="st-act-mark" />
            {t("settings.mine.addPress")}
          </button>
        )}
        {cols.length < MAX_SETS && (
          <button className="st-act" type="button" aria-expanded={picking} onClick={() => setPicking(!picking)}>
            <Icon name="plus" className="st-act-mark" />
            {t("settings.mine.addSetting")}
          </button>
        )}
        {!profileCol && profiles && profiles.length > 0 && (
          <button className="st-act" type="button" onClick={() => setWithProfile(true)}>
            <Icon name="plus" className="st-act-mark" />
            {t("settings.profile.key")}
          </button>
        )}
        {!consoleCol && (
          <button className="st-act" type="button" onClick={() => setWithConsole(true)}>
            <Icon name="plus" className="st-act-mark" />
            {t("settings.mine.console")}
          </button>
        )}
      </div>
      {picking && (
        <SettingPicker
          id={base + "-pick"}
          exclude={cols}
          onPick={(name) => {
            setSteps(addColumn(steps, name, now(name)));
            setPicking(false);
          }}
          onCancel={() => setPicking(false)}
        />
      )}
      {consoleCol && <p className="st-hint st-press-hint">{t("settings.mine.consoleHint")}</p>}
      <div className="st-mine-foot">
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

// a line's acts: a small menu by its number. It stands over the sheet (fixed, out of the table's scroll box): Up / Down
// between its items, Esc and Tab close it, a press off it or a scroll closes it
function PressMenu({ id, n, items }: { id: string; n: number; items: Array<{ say: string; off: boolean; run(): void }> }) {
  const [at, setAt] = useState<{ left: number; top: number; up: boolean; host: Element } | null>(null);
  const button = useRef<HTMLButtonElement>(null);
  const menu = useRef<HTMLDivElement>(null);
  const shut = (focus: boolean) => {
    setAt(null);
    if (focus) window.requestAnimationFrame(() => button.current?.focus({ preventScroll: true }));
  };
  useEffect(() => {
    if (!at) return;
    const away = (e: Event) => {
      if (!menu.current?.contains(e.target as Node) && !button.current?.contains(e.target as Node)) setAt(null);
    };
    const scrolled = (e: Event) => {
      if (!menu.current?.contains(e.target as Node)) setAt(null);
    };
    const resized = () => setAt(null);
    window.addEventListener("pointerdown", away, true);
    window.addEventListener("scroll", scrolled, true);
    window.addEventListener("resize", resized);
    menu.current?.querySelector<HTMLElement>("button:not(:disabled)")?.focus({ preventScroll: true });
    return () => {
      window.removeEventListener("pointerdown", away, true);
      window.removeEventListener("scroll", scrolled, true);
      window.removeEventListener("resize", resized);
    };
  }, [at]);
  const open = () => {
    const r = button.current?.getBoundingClientRect();
    // the menu goes under MY CONTROLS itself, out of the table's sticky cells (they would draw over it)
    const host = button.current?.closest(".st-mine");
    if (!r || !host) return;
    // under the button, or over it when the window has no room below
    const up = r.bottom + 220 > window.innerHeight;
    setAt({ left: r.left, top: up ? window.innerHeight - r.top + 4 : r.bottom + 4, up, host });
  };
  const keys = (e: ReactKeyboardEvent<HTMLDivElement>) => {
    if (e.key === "Escape" || e.key === "Tab") {
      e.preventDefault();
      e.stopPropagation();
      shut(true);
      return;
    }
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      e.preventDefault();
      e.stopPropagation();
      const all = Array.from(menu.current?.querySelectorAll<HTMLElement>("button:not(:disabled)") ?? []);
      const i = all.indexOf(document.activeElement as HTMLElement);
      all[(i + (e.key === "ArrowDown" ? 1 : -1) + all.length) % all.length]?.focus({ preventScroll: true });
    }
  };
  return (
    <>
      <button
        ref={button}
        className="st-press-more"
        id={"st-" + id}
        type="button"
        aria-haspopup="menu"
        aria-expanded={!!at}
        aria-label={t("settings.mine.pressMenu", { n })}
        data-tip={t("settings.mine.pressMenu", { n })}
        onClick={() => (at ? shut(false) : open())}
      >
        <Icon name="more" />
      </button>
      {at &&
        createPortal(
          <div className="st-pmenu st-press-menu" ref={menu} role="menu" aria-label={t("settings.mine.pressMenu", { n })} style={at.up ? { left: at.left, bottom: at.top } : { left: at.left, top: at.top }} onKeyDown={keys}>
            {items.map((x) => (
              <button
                key={x.say}
                className="st-pmenu-item"
                type="button"
                role="menuitem"
                disabled={x.off}
                onClick={() => {
                  shut(true);
                  x.run();
                }}
              >
                {x.say}
              </button>
            ))}
          </div>,
          at.host
        )}
    </>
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
      return <Slider id={id} row={row} value={n} steady onChange={(x) => onChange(row.toGame ? row.toGame(x) : String(x))} />;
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
