// REPLAYS AND CLIPS' clip key: the key as a chip, CHANGE listens for the next
// key with its modifiers (Alt+F10, Ctrl+Shift+V; PRESS A KEY, ESC CANCELS), and the row's CHANGED puts F8 back. A key
// the browser keeps, or that a game control has (its key or one of its modifiers: the clip key also reaches the game),
// is refused and the row says why. The capture takes the key on the window before anything else.
import { useEffect, useRef, useState } from "react";
import type { AaBinding } from "../../aa/types";
import { checkCombo, comboLabel } from "../../platform/clipKey";
import { actionWords } from "../../settings/schema";
import { t } from "../../i18n";

const MODIFIER = /^(Shift|Control|Alt|Meta|OS)(Left|Right)?$/;

interface ClipKeyCellProps {
  id: string;
  value: string;
  bindings: AaBinding[];
  onChange(key: string): void;
  onRefused(why: string | null): void; // a line under the row (null: none)
}

export function ClipKeyCell({ id, value, bindings, onChange, onRefused }: ClipKeyCellProps) {
  const [listening, setListening] = useState(false);
  const cell = useRef<HTMLButtonElement>(null);
  const done = useRef({ onChange, onRefused, bindings });
  done.current = { onChange, onRefused, bindings };

  useEffect(() => {
    if (!listening) return;
    const take = (e: KeyboardEvent) => {
      e.preventDefault();
      e.stopImmediatePropagation();
      // a modifier waits for the key it modifies
      if (MODIFIER.test(e.code)) return;
      setListening(false);
      window.requestAnimationFrame(() => cell.current?.focus({ preventScroll: true }));
      if (e.code === "Escape" && !e.ctrlKey && !e.altKey && !e.shiftKey) return;
      const check = checkCombo(e, done.current.bindings);
      if (check.ok) {
        done.current.onRefused(null);
        done.current.onChange(check.key);
      } else if (check.why === "bound") done.current.onRefused(t("settings.clip.bound", { action: actionWords(check.action) }));
      else if (check.why === "reserved") done.current.onRefused(t("settings.keys.reserved"));
    };
    const swallow = (e: KeyboardEvent) => {
      e.preventDefault();
      e.stopImmediatePropagation();
    };
    // a press anywhere but the listening cell (whose click cancels by itself) cancels
    const press = (e: PointerEvent) => {
      if (!(e.target instanceof Element) || e.target !== cell.current) setListening(false);
    };
    window.addEventListener("keydown", take, true);
    window.addEventListener("keyup", swallow, true);
    window.addEventListener("pointerdown", press, true);
    return () => {
      window.removeEventListener("keydown", take, true);
      window.removeEventListener("keyup", swallow, true);
      window.removeEventListener("pointerdown", press, true);
    };
  }, [listening]);

  return (
    <div className="st-keys" id={"st-" + id + "-ctl"} role="group" aria-labelledby={"st-" + id + "-key"}>
      {listening ? (
        <button ref={cell} className="st-keycell st-keyadd is-capturing" type="button" data-nav="" aria-live="polite" aria-label={t("settings.keys.capture.aria")} onClick={() => setListening(false)}>
          {t("settings.keys.capture")}
          <span className="st-keyesc">{t("settings.keys.escCancels")}</span>
        </button>
      ) : (
        <button
          ref={cell}
          className="st-keycell st-keychip st-clipkey"
          type="button"
          data-nav=""
          aria-label={comboLabel(value) + ", " + t("settings.clip.change")}
          onClick={() => {
            onRefused(null);
            setListening(true);
          }}
        >
          <span className="st-keyname">{comboLabel(value)}</span>
          <span className="st-clipkey-do">{t("settings.clip.change")}</span>
        </button>
      )}
    </div>
  );
}
