// Is there a newer build of the page on the site than the one that runs here? A tab stays open over deploys (an event's
// page is open for hours), so a join that failed asks, and offers RELOAD. A build is known by what its index.html names:
// the client's version (<html data-client>, vite.config.ts) and the page's own script (assets/index-<hash>.js).
import { pageRoot } from "../links";
import { isDesktop } from "../aa/host/interface";
import { buildOf } from "./pageBuildOf";

// the build this page runs, as its own document says it (read once: scripts come and go later)
const running = typeof document === "undefined" ? null : buildOf(document.documentElement.outerHTML);

export async function newerBuild(): Promise<boolean> {
  if (isDesktop() || !running) return false;
  try {
    const response = await fetch(pageRoot(), { cache: "no-store", credentials: "omit" });
    if (!response.ok) return false;
    const there = buildOf(await response.text());
    return there !== null && there !== running;
  } catch {
    return false;
  }
}

// this page's build as its document names it (a bug report's client.build); null on the dev server
export function runningBuild(): string | null {
  return running;
}
