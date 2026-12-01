// Tab is moved by the page itself. The wasm client listens for keys on the window
// (capture phase) and preventDefault()s everything that is not a browser shortcut
// (API.md "Setup", the reserved list), Tab included, as soon as the runtime is up.
// The default focus move is therefore lost, and the page re-implements it: the
// visible focusable elements in DOM order, wrapping at both ends. Text fields keep
// their keys (the client leaves them alone while one has the focus). Links count (the
// documents' line under the queue, the sign-up's consent line); App.tsx follows them on
// Enter, which the client takes as well. An element with tabindex="-1" is out of the order, as
// the browser keeps it: the pointer's alone (the Server Browser's hidden way home round the
// wordmark), or one of a group with a single stop (the windows' tabs; the arrows move along those).
const NOT_OUT = ':not([tabindex="-1"])';
export const FOCUSABLE = ["a[href]", "button:not([disabled])", "input:not([disabled])", "textarea:not([disabled])", "[tabindex]"].map((s) => s + NOT_OUT).join(", ");

function visible(el: HTMLElement): boolean {
  if (el.hidden || el.closest("[hidden]")) return false;
  const style = getComputedStyle(el);
  if (style.visibility === "hidden" || style.display === "none") return false;
  const rect = el.getBoundingClientRect();
  return rect.width > 0 && rect.height > 0;
}

export function moveFocus(backwards: boolean, within?: HTMLElement | null) {
  const root = within || document;
  const all = Array.from(root.querySelectorAll<HTMLElement>(FOCUSABLE)).filter(
    (el) => el.id !== "canvas" && visible(el)
  );
  if (!all.length) return;
  const at = all.indexOf(document.activeElement as HTMLElement);
  let next: number;
  if (at < 0) next = backwards ? all.length - 1 : 0;
  else next = (at + (backwards ? -1 : 1) + all.length) % all.length;
  const el = all[next];
  el.focus({ preventScroll: true });
  // the client's key policy also takes the browser's own scroll-to-focus: inside a body
  // that scrolls (the Profile's), bring the row into view (a 1 px checkbox's whole row)
  if (insideScroller(el)) (el.closest<HTMLElement>(".field, .acts") ?? el).scrollIntoView?.({ block: "nearest" });
}

// whether the next Tab (or Shift+Tab) inside a region would wrap round to its other end: a
// region that is not the only one hands the focus on instead (the chat dock beside a sheet)
export function wouldWrap(backwards: boolean, within: HTMLElement | null): boolean {
  if (!within || within.hidden) return true;
  const all = Array.from(within.querySelectorAll<HTMLElement>(FOCUSABLE)).filter((el) => visible(el));
  if (!all.length) return true;
  const at = all.indexOf(document.activeElement as HTMLElement);
  return at < 0 || (backwards ? at === 0 : at === all.length - 1);
}

// a region the focus may move into: shown and with something to focus
export function focusableIn(el: HTMLElement | null): el is HTMLElement {
  return !!el && !el.hidden && Array.from(el.querySelectorAll<HTMLElement>(FOCUSABLE)).some((x) => visible(x));
}

function insideScroller(el: HTMLElement): boolean {
  for (let p = el.parentElement; p; p = p.parentElement) {
    const y = getComputedStyle(p).overflowY;
    if (y === "auto" || y === "scroll") return true;
  }
  return false;
}

export function isTextField(target: EventTarget | null): boolean {
  const el = target as HTMLElement | null;
  if (!el || !el.tagName) return false;
  const tag = el.tagName;
  return tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || el.isContentEditable;
}

// Copy: the wasm client takes Ctrl+C as a game key (it preventDefault()s it, see the top of this
// file), so a selection of the page's text could never be copied with the keyboard. With text
// selected outside a text field (those keep their keys anyway), Ctrl/Cmd+C and Ctrl+Insert are the
// browser's: this listener goes on the window before the client's (main.tsx, before the runtime
// loads) and keeps the key from it. A press on the canvas drops the selection (the client's
// mousedown is preventDefault()ed, which would keep it), so a drag there never copies or selects.
export function keepCopy(canvas: HTMLElement | null) {
  window.addEventListener(
    "keydown",
    (e) => {
      const copy = (e.ctrlKey || e.metaKey) && !e.altKey && (e.code === "KeyC" || e.code === "Insert");
      if (!copy || isTextField(e.target)) return;
      const selection = window.getSelection();
      if (!selection || selection.isCollapsed || !selection.toString().trim()) return;
      e.stopImmediatePropagation();
    },
    { capture: true }
  );
  canvas?.addEventListener("mousedown", () => window.getSelection()?.removeAllRanges());
}

// Find: the wasm client takes Ctrl+F, Ctrl+G and F3 as game keys (bindable), so the browser's find in
// page never opened, not even on the page's own screens (Tournaments, a team page, Leaderboards).
// Outside a game (no body.is-game) they are the browser's: this listener goes on the window before
// the client's (main.tsx) and keeps them from it. In a game the client keeps them, as before. Inside the page's own
// keys (data-aa-keys="page": Settings has its own FIND) and while a key capture waits (Controls, ADD KEY takes F3) the
// key goes on to the page's handlers.
export function findKeyKept(e: { code: string; ctrlKey: boolean; metaKey: boolean; altKey: boolean }, s: { inGame: boolean; pageKeys: boolean; capturing: boolean }): boolean {
  if (s.inGame || s.pageKeys || s.capturing) return false;
  const mod = (e.ctrlKey || e.metaKey) && !e.altKey;
  return (mod && (e.code === "KeyF" || e.code === "KeyG")) || (e.code === "F3" && !e.altKey);
}

export function keepFind() {
  window.addEventListener(
    "keydown",
    (e) => {
      if (isTextField(e.target)) return;
      const kept = findKeyKept(e, {
        inGame: document.body.classList.contains("is-game"),
        pageKeys: e.target instanceof Element && !!e.target.closest('[data-aa-keys="page"]'),
        capturing: !!document.querySelector(".st-keyadd.is-capturing")
      });
      if (kept) e.stopImmediatePropagation();
    },
    { capture: true }
  );
}

// A view's list that comes after the view (the Server Browser's board, still loading when it opens) takes the focus when
// it comes, so the arrows, Enter and Esc work with no click first. Only while no element has the focus: nothing, the body,
// or an element that left the page (a row the list drew again). A field or a button the player chose keeps it.
export function focusFree(active: { tagName?: string; isConnected?: boolean } | null | undefined): boolean {
  return !active || active.tagName === "BODY" || active.tagName === "HTML" || active.isConnected === false;
}

// The desktop client: a key that the game window got while the page has the keys (the webview did not have the system's
// focus: after the window came back to the front, for example). Out of a game the page has every key: it goes at once to
// the element with the focus (the body: the view's own key handler). In a game only a page element that takes keys gets
// it; until one has the focus the key waits (desktop.ts holdKeys).
export function hostKeyNow(s: { pageKeys: boolean; inGame: boolean; holding: boolean }): boolean {
  return !s.holding && (s.pageKeys || !s.inGame);
}
