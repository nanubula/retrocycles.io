// The page's tooltips (the browser's own title boxes looked bad). One for the whole page,
// mounted once: any element with a `data-tip` (or a `title`, but the page writes data-tip) gets it. While it shows, the title
// is held back (no second, native box) and the tip describes the element (aria-describedby); it comes back after.
// - Over the element, centred, under it where there is no room above, inside the window.
// - After TIP_WAIT of hover, at once when one was showing a moment ago (moving along a row of buttons), on a
//   keyboard focus; gone on a press, Esc, a scroll of what holds the element, or the pointer leaving; after a
//   press it stays away (and the title held) until the pointer leaves. Not on a touch screen.
// - A shortcut after two spaces ("Pause  Space") shows as key cells (at the tip's size);
//   a tip's lines are the text's lines.
import { useEffect, useLayoutEffect, useRef, useState } from "react";
import { createPortal } from "react-dom";

const TIP_WAIT = 450; // ms of hover before the first tip
const TIP_WARM = 600; // ms after a tip in which the next one shows at once
const GAP = 8; // px between the element and the tip, and the window's edge
const ID = "page-tip";

interface Shown {
  text: string;
  box: DOMRect;
}

// the element a tip belongs to: the nearest with a title or a data-tip (an SVG's own <title> is not one)
function owner(node: EventTarget | null): HTMLElement | null {
  let el = node instanceof Element ? node : null;
  while (el && el !== document.body) {
    // a title held back while its tip shows counts too (else the pointer on the button's own icon "left" it)
    if (el instanceof HTMLElement && (el.hasAttribute("data-tip") || el.hasAttribute("data-tip-title") || (el.getAttribute("title") ?? "").trim())) return el;
    el = el.parentElement;
  }
  return null;
}

export function Tips() {
  const [shown, setShown] = useState<Shown | null>(null);
  const tip = useRef<HTMLDivElement>(null);
  const [at, setAt] = useState<{ left: number; top: number } | null>(null);

  useEffect(() => {
    // held: the element whose title is held back (the pointer or the keyboard focus is on it); open: the tip shows,
    // or will, for it. A press, Esc or a scroll round it closes the tip and keeps the title held until the pointer
    // leaves, so the browser's own box never shows (it flickered, and the old box came back)
    let held: HTMLElement | null = null;
    let open = false;
    let timer = 0;
    let lastClosed = 0;
    const take = (el: HTMLElement) => {
      const title = el.getAttribute("title");
      if (title !== null) {
        el.dataset.tipTitle = title;
        el.removeAttribute("title");
      }
      el.setAttribute("aria-describedby", ID);
    };
    const give = (el: HTMLElement) => {
      const title = el.dataset.tipTitle;
      if (title !== undefined && !el.hasAttribute("title")) el.setAttribute("title", title);
      delete el.dataset.tipTitle;
      if (el.getAttribute("aria-describedby") === ID) el.removeAttribute("aria-describedby");
    };
    const textOf = (el: HTMLElement) => (el.dataset.tip ?? el.dataset.tipTitle ?? el.getAttribute("title") ?? "").trim();
    // the tip away; the title still held
    const close = () => {
      window.clearTimeout(timer);
      if (open) lastClosed = Date.now();
      open = false;
      setShown(null);
    };
    // the tip away and the title back: the pointer (or focus) left
    const release = () => {
      close();
      if (held) give(held);
      held = null;
    };
    const show = (el: HTMLElement, wait: number) => {
      if (el === held) return;
      release();
      const text = textOf(el);
      if (!text) return;
      held = el;
      take(el);
      open = true;
      const place = () => {
        if (held !== el || !open || !el.isConnected) return;
        setShown({ text, box: el.getBoundingClientRect() });
      };
      if (wait <= 0) place();
      else timer = window.setTimeout(place, wait);
    };
    const warm = () => (Date.now() - lastClosed < TIP_WARM ? 0 : TIP_WAIT);

    const over = (ev: PointerEvent) => {
      if (ev.pointerType === "touch") return;
      const el = owner(ev.target);
      if (el) show(el, warm());
      else if (held) release();
    };
    const out = (ev: PointerEvent) => {
      if (!held) return;
      const to = ev.relatedTarget instanceof Node ? ev.relatedTarget : null;
      if (!to || !held.contains(to)) release();
    };
    const focus = (ev: FocusEvent) => {
      const el = owner(ev.target);
      if (el && el === ev.target && el.matches(":focus-visible")) show(el, 0);
    };
    const unfocus = (ev: FocusEvent) => {
      if (held && ev.target === held && !held.matches(":hover")) release();
    };
    const key = (ev: KeyboardEvent) => {
      if (ev.key === "Escape" && open) close();
    };
    // only a scroll of what holds the element moves it from under its tip (the chat scrolling itself does not)
    const scroll = (ev: Event) => {
      if (!held || !open) return;
      const what = ev.target;
      if (what === document || what === window || (what instanceof Node && what.contains(held))) close();
    };
    document.addEventListener("pointerover", over, true);
    document.addEventListener("pointerout", out, true);
    document.addEventListener("pointerdown", close, true);
    document.addEventListener("focusin", focus, true);
    document.addEventListener("focusout", unfocus, true);
    document.addEventListener("keydown", key, true);
    window.addEventListener("scroll", scroll, true);
    window.addEventListener("blur", release);
    return () => {
      release();
      document.removeEventListener("pointerover", over, true);
      document.removeEventListener("pointerout", out, true);
      document.removeEventListener("pointerdown", close, true);
      document.removeEventListener("focusin", focus, true);
      document.removeEventListener("focusout", unfocus, true);
      document.removeEventListener("keydown", key, true);
      window.removeEventListener("scroll", scroll, true);
      window.removeEventListener("blur", release);
    };
  }, []);

  // placed once its size is known: over the element, else under it, inside the window
  useLayoutEffect(() => {
    if (!shown || !tip.current) {
      setAt(null);
      return;
    }
    const { width, height } = tip.current.getBoundingClientRect();
    const b = shown.box;
    let top = b.top - GAP - height;
    if (top < GAP) top = b.bottom + GAP;
    const left = Math.min(Math.max(GAP, b.left + b.width / 2 - width / 2), window.innerWidth - GAP - width);
    setAt({ left, top });
  }, [shown]);

  if (!shown) return null;
  // the text's lines; a shortcut after two spaces as key cells
  const lines = shown.text.split("\n").map((line) => {
    const cut = line.search(/\s{2,}\S+$/);
    if (cut < 0 || /\s{2,}/.test(line.slice(0, cut))) return { say: line, keys: [] as string[] };
    return { say: line.slice(0, cut).trim(), keys: line.slice(cut).trim().split(/\s+/) };
  });
  return createPortal(
    <div id={ID} role="tooltip" ref={tip} className={"page-tip" + (at ? " is-placed" : "")} style={at ? { left: at.left, top: at.top } : undefined}>
      {lines.map((l, i) => (
        <span key={i} className="page-tip-line">
          {l.say && <span>{l.say}</span>}
          {l.keys.map((k) => (
            <kbd key={k} className="page-tip-key">
              {k}
            </kbd>
          ))}
        </span>
      ))}
    </div>,
    document.body
  );
}
