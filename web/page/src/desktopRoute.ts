// The desktop client's deep links (src/tron/gPageHostWin32.cpp sg_DeepLink): the webview's folder has no file for a site
// path such as /clip/<token>, so the host opens index.html?route=<path> instead. Before anything reads the address (the
// first import of main.tsx), the path comes back: relative URLs keep the folder's root (a <base>), and the address
// is the site's path, as App, pageRoot and the links read it there.
import { DESKTOP_ROUTE } from "./platform/desktopLinksModel";

if (typeof window !== "undefined" && (window as unknown as { __rcDesktop?: unknown }).__rcDesktop) {
  const query = new URLSearchParams(location.search);
  const route = query.get("route");
  if (route && DESKTOP_ROUTE.test(route)) {
    const base = document.createElement("base");
    base.href = location.origin + "/";
    document.head.prepend(base);
    query.delete("route");
    const rest = query.toString();
    history.replaceState(history.state, "", route + (rest ? "?" + rest : "") + location.hash);
  }
}
