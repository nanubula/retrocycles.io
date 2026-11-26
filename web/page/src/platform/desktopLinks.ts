// The site's deep links on the desktop client: a clip's link (/clip/<token>) and a replay share link (/replay/<token>)
// open in the desktop page as on the site. The webview host opens those paths as the page (src/tron/gPageHostWin32.cpp
// sg_DeepLink, desktopRoute.ts), so the page only goes there. A link pasted anywhere outside a text field (Ctrl+V) opens; the links the
// desktop page makes for others to open are the site's (pageLinkBase).
import { isDesktop } from "../aa/host/interface";
import { DISCORD } from "../links";
import { pageSiteUrl } from "./session";
import { DESKTOP_ROUTE, deepLinkOf } from "./desktopLinksModel";

// the address the page's own links start with: the site's on the desktop client and in the Discord Activity (their own
// origins mean nothing to others)
export function pageLinkBase(origin: string, root: string): string {
  return isDesktop() || DISCORD ? pageSiteUrl().replace(/\/+$/, "") + "/" : origin + root;
}

const isTextField = (el: EventTarget | null) =>
  el instanceof HTMLElement && (el.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(el.tagName));

// Ctrl+V of a site link outside a text field and outside an open sheet (Settings takes its own pastes), and a
// retrocycles:// link the game was given (_route, src/tron/gDesktopLink.h)
export function listenForDesktopLinks(): () => void {
  if (!isDesktop()) return () => {};
  const webview = (window as unknown as { chrome: { webview: { addEventListener(t: "message", f: (e: { data: unknown }) => void): void; removeEventListener(t: "message", f: (e: { data: unknown }) => void): void } } }).chrome.webview;
  const message = (e: { data: unknown }) => {
    const text = String(e.data);
    if (!text.startsWith("_route\n")) return;
    const path = (JSON.parse(text.slice(7)) as { path?: unknown }).path;
    if (typeof path === "string" && DESKTOP_ROUTE.test(path)) location.assign(path);
  };
  webview.addEventListener("message", message);
  const paste = (e: ClipboardEvent) => {
    if (e.defaultPrevented || isTextField(e.target) || isTextField(document.activeElement)) return;
    if (document.activeElement?.closest?.('[data-aa-keys="page"]')) return;
    const path = deepLinkOf(e.clipboardData?.getData("text/plain") ?? "", pageSiteUrl());
    if (!path) return;
    e.preventDefault();
    location.assign(path);
  };
  window.addEventListener("paste", paste);
  return () => {
    window.removeEventListener("paste", paste);
    webview.removeEventListener("message", message);
  };
}
