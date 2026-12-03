// Replays > CLIPS: the third section of the Replays page, in My games' grammar
// (recent.css, replays.css): the board at the left, the focused clip's details at the right.
// - MY CLIPS: the player's clips, newest first, under a head for each day; a row: the time and the mode,
//   the title (the room or match under it), the length and where it came from. The details: the
//   facts, the link with COPY, PLAY (the clip as its link plays it), RENAME (in place) and DELETE
//   (asks once).
// - FROM TRONSTATS (a tab, only when the platform matched the player's tronstats.gg account): their
//   published tronstats clips. PLAY plays one in our viewer from the pickup match when the platform
//   has that match; else OPEN ON TRONSTATS opens it there in a new tab. A player who is not matched sees
//   no tab and no word about it.
// - Signed out: one calm line and SIGN IN. Clips off on the platform: no section at all (RecentGames), or the drafts
//   alone, which are on this device (also signed out, and where the platform's list does not read).
// - Keys (RecentGames hands them here): Up/Down move along the rows, Home / End, Enter plays.
import { forwardRef, useEffect, useImperativeHandle, useRef, useState } from "react";
import { clockText } from "../platform/history";
import { num, t } from "../i18n";
import { clipLink, type ClipsApi, type ClipsState } from "../platform/clips";
import { clipCopied } from "../platform/shareEvents";
import { cleanTitle, clipSeconds, TITLE_MAX, type MyClip, type TronstatsClip } from "../platform/clipsModel";
import { serverModeOf } from "../platform/recentModel";
import { dayGroups } from "../platform/pickupModel";
import { dayHead, modeWord, timeWords, whenWords } from "./RecentGames";
import { pickupModeWord } from "./PickupMatches";
import { Colored, stripColors } from "./Colored";
import { Icon } from "./Icons";
import { comboLabel } from "../platform/clipKey";
import { useClipPrefs } from "../platform/clipPrefs";
import { removeDraft, type ClipDraft } from "../platform/liveClips";

export interface ClipsHandle {
  key(e: KeyboardEvent): boolean;
  focusList(): void;
}

type Tab = "mine" | "tronstats";

// a clip's mode in the page's words, whatever the kind of round: a room's platform mode, a pickup
// match's, or the page's own (a device round)
export function clipModeWord(mode: string | null): string | null {
  return modeWord(serverModeOf(mode)) ?? pickupModeWord(mode) ?? modeWord(mode);
}

const KIND_WORD = { room: "clips.kind.room", pickup: "clips.kind.pickup", device: "clips.kind.device", tournament: "clips.kind.tournament" } as const;

interface ClipsSectionProps {
  clips: ClipsState;
  api: ClipsApi;
  canWatch: boolean;
  onSignIn(): void;
  onPlay(c: MyClip): void;
  onPlayTronstats(c: TronstatsClip): void;
  detail: boolean; // a phone: the details instead of the list
  onDetail(on: boolean): void;

  drafts?: ClipDraft[]; // the clip key's drafts from games (Clips v2), at the top of MY CLIPS
  onOpenDraft?(d: ClipDraft): void;
  draftNote?: { id: string; text: string } | null; // a draft that did not open: why
}

export const ClipsSection = forwardRef<ClipsHandle, ClipsSectionProps>(function ClipsSection({ clips, api, canWatch, onSignIn, onPlay, onPlayTronstats, detail, onDetail, drafts = [], onOpenDraft, draftNote = null }, ref) {
  const clipPrefs = useClipPrefs();
  const linked = !!clips.tronstats?.linked;
  const [tab, setTab] = useState<Tab>("mine");
  const [focus, setFocus] = useState<string | null>(null);
  const [tsFocus, setTsFocus] = useState<string | null>(null);
  const listRef = useRef<HTMLDivElement>(null);
  const ts = tab === "tronstats" && linked;
  const tsClips = clips.tronstats?.clips ?? [];
  // a draft's row is "draft-<id>"; the first row (a draft, else a clip) has the focus at first
  const draftNow = focus?.startsWith("draft-") ? drafts.find((d) => "draft-" + d.id === focus) ?? null : !focus && !clips.clips.length ? drafts[0] ?? null : null;
  const now = draftNow ? null : clips.clips.find((c) => c.id === focus) ?? (drafts.length && !focus ? null : clips.clips[0] ?? null);
  const firstDraft = !focus && drafts.length ? drafts[0] : null;
  const draftShown = draftNow ?? (now ? null : firstDraft);
  const tsNow = tsClips.find((c) => c.id === tsFocus) ?? tsClips[0] ?? null;
  const rows = ts ? tsClips.map((c) => c.id) : [...drafts.map((d) => "draft-" + d.id), ...clips.clips.map((c) => c.id)];
  const nowRow = ts ? tsNow?.id ?? null : draftShown ? "draft-" + draftShown.id : now?.id ?? null;

  useEffect(() => {
    if (clips.tronstats && !linked && tab === "tronstats") setTab("mine");
  }, [clips.tronstats, linked, tab]);

  const focusRow = (id: string) => {
    if (ts) setTsFocus(id);
    else setFocus(id);
    requestAnimationFrame(() => listRef.current?.querySelector<HTMLElement>('[data-id="' + CSS.escape(id) + '"]')?.focus({ preventScroll: false }));
  };
  const play = () => {
    if (!canWatch) return;
    if (ts && tsNow) tsNow.pickup ? onPlayTronstats(tsNow) : window.open(tsNow.tronstatsUrl, "_blank", "noopener");
    else if (!ts && draftShown) onOpenDraft?.(draftShown);
    else if (!ts && now) onPlay(now);
  };

  useImperativeHandle(ref, () => ({
    key(e: KeyboardEvent) {
      if (e.key === "Escape" && detail) {
        e.preventDefault();
        onDetail(false);
        if (nowRow) focusRow(nowRow);
        return true;
      }
      if (!listRef.current?.contains(document.activeElement) || !rows.length) return false;
      const at = Math.max(0, rows.indexOf(nowRow ?? ""));
      let to = -1;
      if (e.key === "ArrowDown") to = Math.min(rows.length - 1, at + 1);
      else if (e.key === "ArrowUp") to = Math.max(0, at - 1);
      else if (e.key === "Home") to = 0;
      else if (e.key === "End") to = rows.length - 1;
      else if (e.key === "Enter") {
        e.preventDefault();
        play();
        return true;
      }
      if (to < 0) return false;
      e.preventDefault();
      focusRow(rows[to]);
      return true;
    },
    focusList() {
      if (nowRow) focusRow(nowRow);
    }
  }));

  const signedOut = clips.status === "signedOut";
  return (
    <>
      <div className={"rg-context" + (linked ? " has-tabs" : "")}>
        {linked && (
          <div className="sb-scopes rg-tabs" role="group" aria-label={t("clips.tabs")}>
            {(["mine", "tronstats"] as Tab[]).map((x) => (
              <button
                key={x}
                type="button"
                aria-pressed={tab === x}
                className={"sb-tab" + (tab === x ? " is-on" : "")}
                onClick={() => {
                  setTab(x);
                  onDetail(false);
                }}
              >
                {x === "mine" ? t("clips.tab.mine") : t("clips.tab.tronstats")}
                <span className="sb-tab-n">{num(x === "mine" ? clips.clips.length : tsClips.length)}</span>
              </button>
            ))}
          </div>
        )}
        {ts && clips.tronstats?.nickname && <span className="cl-as">{t("clips.ts.as", { name: clips.tronstats.nickname })}</span>}
      </div>

      <div className="sb-main rg-main">
        <section className="sb-board rg-board" aria-label={ts ? t("clips.tab.tronstats") : t("clips.list")}>
          {signedOut && !drafts.length ? (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{t("clips.signedOutH")}</h3>
              <p className="sb-none-say">{t("clips.signedOutSay")}</p>
              <div className="rg-none-acts">
                <button type="button" className="sb-act" onClick={onSignIn}>
                  {t("clip.signIn")}
                </button>
              </div>
            </div>
          ) : clips.status === "failed" && !drafts.length ? (
            <div className="sb-none rg-none">
              <p className="sb-none-say">{t("clips.loadFailed")}</p>
            </div>
          ) : clips.status !== "ready" && !drafts.length ? null : ts ? (
            !tsClips.length ? (
              <div className="sb-none rg-none">
                <h3 className="sb-none-h">{t("clips.ts.noneH")}</h3>
                <p className="sb-none-say">{t("clips.ts.noneSay")}</p>
              </div>
            ) : (
              <div className="rg-list" ref={listRef} role="listbox" aria-label={t("clips.tab.tronstats")}>
                {dayGroups(tsClips, (c) => (c.createdAt ?? 0) * 1000).map((g) => (
                  <div key={g.day} className="rg-day" role="group" aria-label={dayHead(g)}>
                    <div className="rg-day-h" aria-hidden="true">
                      {dayHead(g)}
                    </div>
                    {g.items.map((c) => (
                      <TronstatsRow key={c.id} c={c} on={c.id === tsNow?.id} onFocus={() => setTsFocus(c.id)} onOpen={() => (setTsFocus(c.id), onDetail(true))} onPlay={() => canWatch && (c.pickup ? onPlayTronstats(c) : window.open(c.tronstatsUrl, "_blank", "noopener"))} />
                    ))}
                  </div>
                ))}
              </div>
            )
          ) : !clips.clips.length && !drafts.length ? (
            <div className="sb-none rg-none">
              <h3 className="sb-none-h">{t("clips.noneH")}</h3>
              <p className="sb-none-say">{t("clips.noneSay", { key: comboLabel(clipPrefs.key) })}</p>
            </div>
          ) : (
            <div className="rg-list" ref={listRef} role="listbox" aria-label={t("clips.list")}>
              {drafts.length > 0 && (
                <div className="rg-day" role="group" aria-label={t("clips.drafts")}>
                  <div className="rg-day-h" aria-hidden="true">
                    {t("clips.drafts")}
                  </div>
                  {drafts.map((d) => {
                    const isOn = d.id === draftShown?.id;
                    return (
                      <div
                        key={d.id}
                        data-id={"draft-" + d.id}
                        className={"rg-row pk-row cl-row cl-draft" + (isOn ? " is-on" : "")}
                        role="option"
                        aria-selected={isOn}
                        tabIndex={isOn ? 0 : -1}
                        onFocus={() => setFocus("draft-" + d.id)}
                        onClick={() => {
                          setFocus("draft-" + d.id);
                          onDetail(true);
                        }}
                        onDoubleClick={() => canWatch && onOpenDraft?.(d)}
                      >
                        <span className="pk-at">
                          <span className="pk-time">{timeWords(d.at)}</span>
                        </span>
                        <span className="rg-name">
                          <span className="rg-name-line">
                            <span className="rg-name-text">{d.server || t("clips.draft")}</span>
                          </span>
                        </span>
                        <span className="pk-len">
                          <span className="pk-clock">{clockText(d.seconds)}</span>
                          <span className="pk-rounds">{t(d.kind === "room" ? "clips.kind.room" : d.kind === "pickup" ? "clips.kind.pickup" : "clips.kind.device")}</span>
                        </span>
                      </div>
                    );
                  })}
                </div>
              )}
              {dayGroups(clips.clips, (c) => c.createdAt * 1000).map((g) => (
                <div key={g.day} className="rg-day" role="group" aria-label={dayHead(g)}>
                  <div className="rg-day-h" aria-hidden="true">
                    {dayHead(g)}
                  </div>
                  {g.items.map((c) => {
                    const isOn = c.id === now?.id;
                    const mode = clipModeWord(c.mode);
                    return (
                      <div
                        key={c.id}
                        data-id={c.id}
                        className={"rg-row pk-row cl-row" + (isOn ? " is-on" : "")}
                        role="option"
                        aria-selected={isOn}
                        tabIndex={isOn ? 0 : -1}
                        onFocus={() => setFocus(c.id)}
                        onClick={() => {
                          setFocus(c.id);
                          onDetail(true);
                        }}
                        onDoubleClick={() => canWatch && onPlay(c)}
                      >
                        <span className="pk-at">
                          <span className="pk-time">{timeWords(c.createdAt * 1000)}</span>
                          {mode && <span className="pk-mode">{mode}</span>}
                        </span>
                        <span className="rg-name">
                          <span className="rg-name-line">
                            <span className={"rg-name-text" + (c.title ? "" : " cl-untitled")}>{c.title || t("clip.untitled")}</span>
                          </span>
                          <span className="sb-sub rg-sub is-always">
                            <span className="rg-sub-plain">
                              <Colored text={c.place} />
                            </span>
                          </span>
                        </span>
                        <span className="pk-len">
                          <span className="pk-clock">{clockText(clipSeconds(c))}</span>
                          <span className="pk-rounds">{t(KIND_WORD[c.kind])}</span>
                        </span>
                      </div>
                    );
                  })}
                </div>
              ))}
            </div>
          )}
        </section>

        <aside className="sb-detail rg-detail" aria-label={t("clips.detail")}>
          {(clips.status === "ready" || drafts.length > 0) &&
            (ts ? (
              tsNow && <TronstatsDetails key={tsNow.id} c={tsNow} canWatch={canWatch} onPlay={() => onPlayTronstats(tsNow)} />
            ) : draftShown ? (
              <DraftDetails key={draftShown.id} d={draftShown} canWatch={canWatch} note={draftNote?.id === draftShown.id ? draftNote.text : null} onOpen={() => onOpenDraft?.(draftShown)} />
            ) : (
              now && <ClipDetails key={now.id} c={now} api={api} clips={clips} canWatch={canWatch} onPlay={() => onPlay(now)} />
            ))}
        </aside>
      </div>
    </>
  );
});

// a draft from the clip key in a game: where and when, its seconds, FINISH THE CLIP (the viewer on its round with the
// CLIP panel on its window) and DELETE (asks once)
function DraftDetails({ d, canWatch, note, onOpen }: { d: ClipDraft; canWatch: boolean; note: string | null; onOpen(): void }) {
  const [sure, setSure] = useState(false);
  return (
    <div className="sb-d rg-d">
      <h3 className="sb-d-h">{d.server || t("clips.draft")}</h3>
      <p className="rg-d-sub">
        {[t("clips.draft"), whenWords(d.at)].filter(Boolean).map((x, i) => (
          <span key={i}>{x}</span>
        ))}
      </p>
      <div className="rg-d-result">
        <p className="cl-len">
          <span className="cl-len-n">{clockText(d.seconds)}</span>
          <span className="cl-len-word">{t(d.kind === "room" ? "clips.kind.room" : d.kind === "pickup" ? "clips.kind.pickup" : "clips.kind.device")}</span>
        </p>
      </div>
      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        {note && (
          <p className="cell rg-fail" role="alert">
            {note}
          </p>
        )}
        <div className="rg-d-row">
          <button type="button" className="sb-join rg-watch-act" disabled={!canWatch} onClick={onOpen}>
            {t("clips.draft.open")}
          </button>
          <button type="button" className={"sb-spectate rg-delete" + (sure ? " is-sure" : "")} onClick={() => (sure ? removeDraft(d.id) : setSure(true))} onBlur={() => setSure(false)}>
            {sure ? t("clips.deleteSure") : t("clips.delete")}
          </button>
        </div>
      </div>
    </div>
  );
}

function TronstatsRow({ c, on, onFocus, onOpen, onPlay }: { c: TronstatsClip; on: boolean; onFocus(): void; onOpen(): void; onPlay(): void }) {
  const mode = clipModeWord(c.mode);
  return (
    <div data-id={c.id} className={"rg-row pk-row cl-row" + (on ? " is-on" : "")} role="option" aria-selected={on} tabIndex={on ? 0 : -1} onFocus={onFocus} onClick={onOpen} onDoubleClick={onPlay}>
      <span className="pk-at">
        <span className="pk-time">{c.createdAt ? timeWords(c.createdAt * 1000) : ""}</span>
        {mode && <span className="pk-mode">{mode}</span>}
      </span>
      <span className="rg-name">
        <span className="rg-name-line">
          <span className={"rg-name-text" + (c.title ? "" : " cl-untitled")}>{c.title || t("clip.untitled")}</span>
        </span>
        <span className="sb-sub rg-sub is-always">
          {!c.published && <span>{t("clips.ts.unpublished")}</span>}
          {c.kills !== null && <span>{t("clips.ts.kills", { n: c.kills })}</span>}
          {c.focus && <span className="rg-sub-plain">{c.focus}</span>}
        </span>
      </span>
      <span className="pk-len">
        <span className="pk-clock">{c.seconds !== null ? clockText(c.seconds) : ""}</span>
        <span className="pk-rounds">{c.pickup ? t("clips.kind.pickup") : t("clips.ts.site")}</span>
      </span>
    </div>
  );
}

// the address of a clip's link, COPY beside it
function ClipLink({ token, id }: { token: string; id: string }) {
  const url = clipLink(token, id);
  const field = useRef<HTMLInputElement>(null);
  const [copied, setCopied] = useState(false);
  useEffect(() => {
    if (!copied) return;
    const timer = window.setTimeout(() => setCopied(false), 2200);
    return () => window.clearTimeout(timer);
  }, [copied]);
  const copy = async () => {
    try {
      await navigator.clipboard.writeText(url);
      setCopied(true);
      clipCopied();
    } catch {
      field.current?.focus();
      field.current?.select();
    }
  };
  return (
    <div className="rg-link">
      <label className="dc-well rg-link-well">
        <input ref={field} readOnly value={url} aria-label={t("clip.link")} onFocus={(e) => e.currentTarget.select()} spellCheck={false} />
      </label>
      <button type="button" className={"sb-bookmark rg-copy" + (copied ? " is-on" : "")} onClick={() => void copy()} aria-live="polite">
        <Icon name={copied ? "check" : "copy"} className="sb-bookmark-icon" />
        {copied ? t("clip.copied") : t("recent.sh.copy")}
      </button>
    </div>
  );
}

function ClipDetails({ c, api, clips, canWatch, onPlay }: { c: MyClip; api: ClipsApi; clips: ClipsState; canWatch: boolean; onPlay(): void }) {
  const [renaming, setRenaming] = useState(false);
  const [title, setTitle] = useState(c.title);
  const [sure, setSure] = useState(false);
  const [busy, setBusy] = useState(false);
  const [failed, setFailed] = useState(false);
  const input = useRef<HTMLInputElement>(null);
  useEffect(() => {
    if (renaming) input.current?.select();
  }, [renaming]);
  const mode = clipModeWord(c.mode);
  const rename = async () => {
    const next = cleanTitle(title);
    if (next === c.title) return setRenaming(false);
    setBusy(true);
    setFailed(false);
    try {
      await api.rename(c.id, next);
      clips.changed({ renamed: { id: c.id, title: next } });
      setRenaming(false);
    } catch {
      setFailed(true);
    } finally {
      setBusy(false);
    }
  };
  const remove = async () => {
    if (!sure) return setSure(true);
    setSure(false);
    setBusy(true);
    setFailed(false);
    try {
      await api.remove(c.id);
      clips.changed({ removed: c.id });
    } catch {
      setFailed(true);
      setBusy(false);
    }
  };
  return (
    <div className="sb-d rg-d">
      {renaming ? (
        <form
          className="cl-rename"
          onSubmit={(e) => {
            e.preventDefault();
            void rename();
          }}
        >
          <label className="dc-well cl-rename-well">
            <input
              ref={input}
              value={title}
              maxLength={TITLE_MAX}
              aria-label={t("clips.renameLabel")}
              placeholder={t("clip.titlePlaceholder")}
              spellCheck={false}
              autoComplete="off"
              disabled={busy}
              onChange={(e) => setTitle(e.target.value)}
              onKeyDown={(e) => {
                if (e.key === "Escape") {
                  e.preventDefault();
                  e.stopPropagation();
                  setRenaming(false);
                  setTitle(c.title);
                }
              }}
            />
          </label>
          <div className="rg-d-row is-two cl-rename-acts">
            <button type="submit" className="sb-spectate" disabled={busy}>
              {t("clips.renameSave")}
            </button>
            <button
              type="button"
              className="sb-spectate"
              onClick={() => {
                setRenaming(false);
                setTitle(c.title);
              }}
            >
              {t("clips.renameCancel")}
            </button>
          </div>
        </form>
      ) : (
        <h3 className={"sb-d-h" + (c.title ? "" : " cl-untitled")}>{c.title || t("clip.untitled")}</h3>
      )}
      <p className="rg-d-sub">
        {[mode, stripColors(c.place), c.startedAt ? whenWords(c.startedAt * 1000) : null].filter(Boolean).map((x, i) => (
          <span key={i}>{x}</span>
        ))}
      </p>
      <div className="rg-d-result">
        <p className="cl-len">
          <span className="cl-len-n">{clockText(clipSeconds(c))}</span>
          <span className="cl-len-word">{t(KIND_WORD[c.kind])}</span>
        </p>
        <p className="rg-d-facts">
          <span>{t("clip.range", { from: clockText(c.from), to: clockText(c.to) })}</span>
          <span>
            {t("clips.made")} {whenWords(c.createdAt * 1000)}
          </span>
        </p>
      </div>
      {c.players.length > 0 && <p className="sb-d-quiet cl-players">{c.players.map(stripColors).join(", ")}</p>}

      <div className="sb-d-body rg-d-body rg-link-body">
        <h4 className="sb-roster-h">{t("clip.link")}</h4>
        <ClipLink token={c.token} id={c.id} />
      </div>

      <div className="sb-d-acts rg-d-acts">
        {!canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        {failed && (
          <p className="cell rg-fail" role="alert">
            {t("clips.failed")}
          </p>
        )}
        <div className="rg-d-row">
          <button type="button" className="sb-join rg-watch-act" disabled={!canWatch} onClick={onPlay}>
            {t("clips.play")}
          </button>
          <button type="button" className="sb-spectate" disabled={busy || renaming} onClick={() => setRenaming(true)}>
            {t("clips.rename")}
          </button>
          <button type="button" className={"sb-spectate rg-delete" + (sure ? " is-sure" : "")} disabled={busy} onClick={() => void remove()} onBlur={() => setSure(false)}>
            {sure ? t("clips.deleteSure") : t("clips.delete")}
          </button>
        </div>
      </div>
    </div>
  );
}

function TronstatsDetails({ c, canWatch, onPlay }: { c: TronstatsClip; canWatch: boolean; onPlay(): void }) {
  const mode = clipModeWord(c.mode);
  const here = !!c.pickup;
  return (
    <div className="sb-d rg-d">
      <h3 className={"sb-d-h" + (c.title ? "" : " cl-untitled")}>{c.title || t("clip.untitled")}</h3>
      <p className="rg-d-sub">
        {[mode, c.createdAt ? whenWords(c.createdAt * 1000) : null].filter(Boolean).map((x, i) => (
          <span key={i}>{x}</span>
        ))}
      </p>
      <div className="rg-d-result">
        {c.seconds !== null && (
          <p className="cl-len">
            <span className="cl-len-n">{clockText(c.seconds)}</span>
            {c.kills !== null && <span className="cl-len-word">{t("clips.ts.kills", { n: c.kills })}</span>}
            {!c.published && <span className="cl-len-word">{t("clips.ts.unpublished")}</span>}
          </p>
        )}
      </div>
      <div className="sb-d-body rg-d-body" />
      <div className="sb-d-acts rg-d-acts">
        {here && !canWatch && <p className="sb-d-why">{t("recent.noPlayer")}</p>}
        <div className={"rg-d-row cl-ts-acts" + (here ? "" : " is-one")}>
          {here && (
            <button type="button" className="sb-join rg-watch-act" disabled={!canWatch} onClick={onPlay}>
              {t("clips.play")}
            </button>
          )}
          <a className={here ? "sb-bookmark cl-out" : "sb-join cl-out"} href={c.tronstatsUrl} target="_blank" rel="noopener noreferrer">
            {t("clips.ts.open")}
            <Icon name="arrow-right" className="sb-bookmark-icon" />
          </a>
        </div>
      </div>
    </div>
  );
}
