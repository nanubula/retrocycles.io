// "Report a problem": from the game's menu or the Settings sheet, a panel in the middle of the screen over
// what was open. The player's words ("What happened?"), "Send a picture of the game view" (one JPEG of the game's
// canvas, taken as the panel opens and shown small beside the box; not on the desktop client, whose game is not the
// page's canvas; the page's own HUD is not in it), SHOW WHAT IS SENT (the whole report, as text), SEND (also Ctrl+Enter).
// Then a thank-you and the report's ID ("BR-..."), or why it did not go.
// The panel is modal: the page behind it is inert and Tab stays in it. The player's words are App's
// (draft), so an Esc does not lose them: they go only when a report is sent. Esc closes what is shown (the report
// text) and then the panel; while a report is sending, Esc and CANCEL do nothing, so its ID is never lost.
import { useEffect, useRef, useState, type KeyboardEvent as ReactKeyboardEvent } from "react";
import type { Aa } from "../aa/types";
import { isDesktop } from "../aa/host/interface";
import { touchPrimary } from "../compact";
import { t } from "../i18n";
import { TEXT_MAX, reportText } from "../bugs/report";
import { captureCanvas, makeReport, sendReport, type ReportPlace, type SendResult } from "../bugs/send";

interface BugReportProps {
  aa: Aa | null;
  canvas: HTMLCanvasElement | null;
  place: ReportPlace;
  /** the player's words, kept by App until a report is sent */
  draft: string;
  onDraft(text: string): void;
  onClose(): void;
}

type Phase = { kind: "edit" } | { kind: "sending" } | { kind: "done"; result: SendResult; withShot: boolean };

const FOCUSABLE = "button, textarea, input, [href], [tabindex]:not([tabindex='-1'])";

function failText(result: SendResult, withShot: boolean): string {
  if (result.ok) return "";
  switch (result.why) {
    case "notOpen":
      return t("game.bug.notOpen");
    case "tooBig":
      return withShot ? t("game.bug.tooBig") : t("game.bug.tooBigNoShot");
    case "tooMany":
      return t("game.bug.tooMany");
    case "network":
      return t("game.bug.network");
    default:
      return t("game.bug.failed");
  }
}

// everything on the page except the panel's own branch, made inert while it is open; gives back what it changed
function inertOthers(panel: HTMLElement): () => void {
  const changed: HTMLElement[] = [];
  for (let node: HTMLElement | null = panel; node && node !== document.body; node = node.parentElement) {
    const parent: HTMLElement | null = node.parentElement;
    if (!parent) break;
    for (const sibling of Array.from(parent.children)) {
      if (sibling === node || !(sibling instanceof HTMLElement) || sibling.inert) continue;
      if (sibling.tagName === "SCRIPT" || sibling.tagName === "STYLE") continue;
      sibling.inert = true;
      changed.push(sibling);
    }
  }
  return () => {
    for (const el of changed) el.inert = false;
  };
}

export function BugReport({ aa, canvas, place, draft, onDraft, onClose }: BugReportProps) {
  const [withShot, setWithShot] = useState(false);
  const [shot, setShot] = useState<string | null>(null);
  const [shown, setShown] = useState<string | null>(null);
  const [phase, setPhase] = useState<Phase>({ kind: "edit" });
  const box = useRef<HTMLDivElement>(null);
  const field = useRef<HTMLTextAreaElement>(null);
  const canShot = !isDesktop() && !!canvas;
  const touch = touchPrimary();
  const sending = phase.kind === "sending";

  useEffect(() => {
    const back = document.activeElement;
    const restore = box.current ? inertOthers(box.current) : () => {};
    const end = field.current?.value.length ?? 0;
    field.current?.focus({ preventScroll: true });
    field.current?.setSelectionRange(end, end);
    // the game as it was when the player asked (kept only if the box is checked)
    if (canShot) void captureCanvas(canvas).then(setShot);
    return () => {
      // the page first, then the focus back where it was (an inert element takes no focus)
      restore();
      if (back instanceof HTMLElement && back.isConnected) back.focus({ preventScroll: true });
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  // after a send: the focus on CLOSE once sent, else on SEND again (the button is enabled by then)
  useEffect(() => {
    if (phase.kind !== "done") return;
    box.current?.querySelector<HTMLElement>(phase.result.ok ? "#bug-report-close" : "#bug-report-send")?.focus({ preventScroll: true });
  }, [phase]);

  const report = () => makeReport(aa, canvas, draft, place, withShot ? shot : null);

  const show = async () => {
    if (shown !== null) {
      setShown(null);
      return;
    }
    setShown(reportText(await report()));
  };

  const send = async () => {
    if (sending || (phase.kind === "done" && phase.result.ok)) return;
    setPhase({ kind: "sending" });
    const body = await report();
    const result = await sendReport(body);
    if (result.ok) onDraft("");
    setPhase({ kind: "done", result, withShot: !!body.screenshot });
    setShown(null);
  };

  const close = () => {
    if (!sending) onClose();
  };
  const escape = () => {
    if (sending) return;
    if (shown !== null) setShown(null);
    else onClose();
  };
  const keys = (e: ReactKeyboardEvent<HTMLDivElement>) => {
    // the page's keys here: neither the game nor the page under the panel acts on them
    e.stopPropagation();
    if (e.key === "Tab") {
      // Tab goes round the panel's own controls
      const all = Array.from(box.current?.querySelectorAll<HTMLElement>(FOCUSABLE) ?? []).filter((el) => !(el as HTMLButtonElement).disabled && el.offsetParent !== null);
      if (all.length === 0) return;
      const first = all[0];
      const last = all[all.length - 1];
      if (e.shiftKey && (document.activeElement === first || !box.current?.contains(document.activeElement))) {
        e.preventDefault();
        last.focus();
      } else if (!e.shiftKey && (document.activeElement === last || !box.current?.contains(document.activeElement))) {
        e.preventDefault();
        first.focus();
      }
      return;
    }
    if (e.key === "Enter" && (e.ctrlKey || e.metaKey)) {
      e.preventDefault();
      void send();
      return;
    }
    if (e.key !== "Escape") return;
    e.preventDefault();
    if (!e.repeat) escape();
  };
  // Esc with the focus outside the panel (on the page's body): the panel still closes first
  const escapeNow = useRef(escape);
  escapeNow.current = escape;
  useEffect(() => {
    const outside = (e: KeyboardEvent) => {
      if (e.key !== "Escape" || (e.target instanceof Node && box.current?.contains(e.target))) return;
      e.preventDefault();
      e.stopPropagation();
      if (!e.repeat) escapeNow.current();
      box.current?.querySelector<HTMLElement>("#bug-report-close")?.focus({ preventScroll: true });
    };
    document.addEventListener("keydown", outside, true);
    return () => document.removeEventListener("keydown", outside, true);
  }, []);

  const done = phase.kind === "done" ? phase.result : null;
  const fail = done && !done.ok ? failText(done, phase.kind === "done" && phase.withShot) : "";
  // one live region for the whole panel, there from the start, so a screen reader says each change
  const status = sending ? t("game.bug.sending") : done?.ok ? `${t("game.bug.sent")} ${done.id}` : fail;
  return (
    <div className="bug-sheet" id="bug-report" ref={box} role="dialog" aria-modal="true" aria-labelledby="bug-report-title" aria-busy={sending} data-aa-keys="page" onKeyDown={keys}>
      <h2 className="bug-title" id="bug-report-title">
        {t("game.bug.title")}
      </h2>
      <p className="vh" role="status" aria-live="polite">
        {status}
      </p>
      {done?.ok ? (
        <div className="bug-done">
          <p className="bug-say">{t("game.bug.sent")}</p>
          <p className="bug-id" id="bug-report-id">
            {done.id}
          </p>
        </div>
      ) : (
        <>
          <label className="bug-label" htmlFor="bug-report-text">
            {t("game.bug.what")}
          </label>
          <textarea
            className="bug-text"
            id="bug-report-text"
            ref={field}
            rows={5}
            maxLength={TEXT_MAX}
            value={draft}
            readOnly={sending}
            onChange={(e) => onDraft(e.target.value)}
          />
          <p className="bug-hint">{t("game.bug.hint")}</p>
          {canShot && (
            <div className="bug-shot-row">
              <label className={"dc-check bug-check" + (withShot ? " is-checked" : "")} htmlFor="bug-report-shot">
                <input className="dc-check-input" id="bug-report-shot" type="checkbox" checked={withShot} disabled={!shot || sending} onChange={(e) => setWithShot(e.target.checked)} />
                <span className="dc-check-box" aria-hidden="true">
                  <svg viewBox="0 0 16 16" focusable="false">
                    <path d="M3 8.5 6.5 12 13 4.5" />
                  </svg>
                </span>
                <span className="dc-check-key">{t("game.bug.screenshot")}</span>
              </label>
              {shot && <img className={"bug-shot" + (withShot ? " is-on" : "")} id="bug-report-shot-preview" src={shot} alt="" />}
            </div>
          )}
          {fail && (
            <p className="bug-fail" id="bug-report-fail">
              {fail}
            </p>
          )}
          {shown !== null && (
            <pre className="bug-shown" id="bug-report-shown" tabIndex={0}>
              {shown}
            </pre>
          )}
        </>
      )}
      <div className="bug-acts">
        {!done?.ok && (
          <>
            <button className="quit-ask-act is-ink" id="bug-report-send" type="button" aria-disabled={sending} onClick={() => void send()}>
              {sending ? t("game.bug.sending") : t("game.bug.send")}
            </button>
            <button className="quit-ask-act" id="bug-report-show" type="button" aria-pressed={shown !== null} aria-disabled={sending} onClick={() => !sending && void show()}>
              {shown !== null ? t("game.bug.hide") : t("game.bug.show")}
            </button>
          </>
        )}
        <button className="quit-ask-act" id="bug-report-close" type="button" aria-disabled={sending} onClick={close}>
          {done?.ok ? t("game.bug.close") : t("game.bug.cancel")}
          {!touch && <kbd className="quit-ask-key">{t("common.esc")}</kbd>}
        </button>
      </div>
    </div>
  );
}
