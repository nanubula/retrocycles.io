// The desktop game's quit question: Esc on the home screen with nothing else open asks once (App.tsx). QUIT has the
// focus: Esc again or Enter quits, Left / Right / Tab move between the two, a press outside or CANCEL closes it. The
// game quits as on Shift+Esc (hostQuit). Not in the browser.
// Ask is the same box for another question: the replay viewer's "Leave the replay?" (Replay.tsx), where Esc again
// closes it (escape "no") and Enter on the focused LEAVE leaves.
import { useEffect, useRef, type KeyboardEvent as ReactKeyboardEvent } from "react";
import { t } from "../i18n";
import { hostQuit } from "../aa/host/interface";

export function QuitAsk({ onCancel }: { onCancel(): void }) {
  return <Ask id="quit-ask" say={t("home.quit.ask")} yes={t("home.quit.yes")} no={t("home.quit.no")} onYes={hostQuit} onNo={onCancel} escape="yes" />;
}

export interface AskProps {
  id: string; // the box's id; its buttons are <id>-yes and <id>-no
  say: string;
  yes: string;
  no: string;
  onYes(): void;
  onNo(): void;
  escape: "yes" | "no"; // what Esc does; its key cell shows on that button. YES has the first focus
}

export function Ask({ id, say, yes, no, onYes, onNo, escape }: AskProps) {
  const box = useRef<HTMLDivElement>(null);
  const yesRef = useRef<HTMLButtonElement>(null);
  const noRef = useRef<HTMLButtonElement>(null);
  const back = useRef<Element | null>(null);

  useEffect(() => {
    back.current = document.activeElement;
    yesRef.current?.focus({ preventScroll: true });
    const away = (e: PointerEvent) => {
      if (box.current && e.target instanceof Node && !box.current.contains(e.target)) onNo();
    };
    document.addEventListener("pointerdown", away, true);
    return () => {
      document.removeEventListener("pointerdown", away, true);
      // the focus back where it was (the menu's lane), unless the press outside put it somewhere
      const was = back.current;
      if (was instanceof HTMLElement && was.isConnected && (document.activeElement === document.body || box.current?.contains(document.activeElement))) was.focus({ preventScroll: true });
    };
  }, [onNo]);

  // the page's keys here (data-aa-keys): the client takes Enter and Space otherwise
  const keys = (e: ReactKeyboardEvent<HTMLDivElement>) => {
    e.stopPropagation();
    if (e.repeat) {
      e.preventDefault();
      return;
    }
    if (e.key === "Escape") {
      e.preventDefault();
      if (escape === "yes") onYes();
      else onNo();
    } else if (e.key === "Enter" || e.key === " ") {
      e.preventDefault();
      if (document.activeElement === noRef.current) onNo();
      else onYes();
    } else if (e.key === "ArrowLeft" || e.key === "ArrowRight" || e.key === "Tab") {
      e.preventDefault();
      (document.activeElement === yesRef.current ? noRef : yesRef).current?.focus({ preventScroll: true });
    }
  };

  const esc = <kbd className="quit-ask-key">{t("common.esc")}</kbd>;
  return (
    <div className="quit-ask" id={id} ref={box} role="alertdialog" aria-modal="true" aria-labelledby={id + "-say"} data-aa-keys="page" onKeyDown={keys}>
      <p className="quit-ask-say" id={id + "-say"}>
        {say}
      </p>
      <div className="quit-ask-acts">
        <button className="quit-ask-act is-ink" id={id + "-yes"} type="button" ref={yesRef} onClick={onYes}>
          {yes}
          {escape === "yes" && esc}
        </button>
        <button className="quit-ask-act" id={id + "-no"} type="button" ref={noRef} onClick={onNo}>
          {no}
          {escape === "no" && esc}
        </button>
      </div>
    </div>
  );
}
