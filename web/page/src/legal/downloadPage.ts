// The download pages in the browser (/download/, /download/classic/; ./download.ts). The build
// already wrote the release line, the systems' columns and the install steps from the releases GitHub
// listed then, and the page works without this script (three columns alike, all the steps). With it:
// the visitor's system is marked and its download is the solid one, the install steps show
// one system at a time (the visitor's, or the one just downloaded, with "Your download starts"), and
// the release comes from the list of now (the GitHub API; ?channel=test takes pre-releases too). The
// list is kept for 10 minutes in the tab: the API answers 60 requests an hour to one address.
import {
  RELEASES_API,
  RELEASES_PAGE,
  SYSTEM_NAME,
  detectSystem,
  systemOnDevice,
  releasesFrom,
  renderFirstStart,
  renderRelease,
  renderSystems,
  type Channel,
  type Edition,
  type System
} from "./download";
import { downloadClicked } from "./downloadEvent";

const KEEP_MS = 10 * 60 * 1000;

const body = document.body;
const edition: Edition = body.dataset.doc === "download/classic" ? "classic" : "standard";
const channel: Channel = new URLSearchParams(location.search).get("channel") === "test" ? "test" : "stable";
const release = document.getElementById("dl-get");
const systems = document.getElementById("dl-systems");
const install = document.getElementById("first-start");

function yourSystem(): System | "phone" | null {
  const nav = navigator as Navigator & { userAgentData?: { platform?: string } };
  const found = detectSystem(nav.userAgent, nav.userAgentData?.platform || nav.platform || "");
  // an iPad that asks for the desktop site says Macintosh (it always has touch)
  if (found === "macos" && nav.maxTouchPoints > 1) return "phone";
  // an Android device that asks for it says Linux: touch, and no pointer that hovers
  return systemOnDevice(found, nav.maxTouchPoints, matchMedia("(hover: none) and (pointer: coarse)").matches);
}

const found = yourSystem();
const yours: System | null = found === "phone" ? null : found;
// the install steps' system, and whether a download of it just started
let shown: System = yours ?? "windows";
let started = false;

// the build's columns: the visitor's system marked
function markYours() {
  if (yours) systems?.querySelector(`.dl-sys[data-system="${yours}"]`)?.classList.add("is-yours");
}

function showSteps() {
  if (!install) return;
  for (const note of install.querySelectorAll<HTMLElement>(".dl-note")) note.hidden = note.dataset.system !== shown;
  for (const tab of install.querySelectorAll<HTMLButtonElement>("[data-tab]")) tab.setAttribute("aria-pressed", String(tab.dataset.tab === shown));
  const line = document.getElementById("dl-started");
  if (line) {
    line.hidden = !started;
    line.textContent = started ? `Your ${SYSTEM_NAME[shown]} download starts. Then:` : "";
  }
}

function goToSteps(system: System, download: boolean) {
  shown = system;
  started = download;
  showSteps();
  if (!install || install.hidden) return;
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  install.scrollIntoView({ behavior: still ? "auto" : "smooth", block: "start" });
  install.querySelector<HTMLElement>("#first-start-head")?.focus({ preventScroll: true });
}

function cached(): unknown {
  try {
    const kept = JSON.parse(sessionStorage.getItem("rc-desktop-releases-" + channel) || "null") as { at: number; list: unknown } | null;
    return kept && Date.now() - kept.at < KEEP_MS ? kept.list : null;
  } catch {
    return null;
  }
}

async function fetchList(): Promise<unknown> {
  const res = await fetch(RELEASES_API, { headers: { Accept: "application/vnd.github+json" }, signal: AbortSignal.timeout(8000) });
  if (!res.ok) return null;
  const list: unknown = await res.json();
  if (!Array.isArray(list)) return null;
  // keep only what the page reads
  const slim = list.map((r) => ({
    tag_name: r.tag_name,
    draft: r.draft,
    prerelease: r.prerelease,
    published_at: r.published_at,
    html_url: r.html_url,
    assets: Array.isArray(r.assets) ? r.assets.map((a: Record<string, unknown>) => ({ name: a.name, size: a.size, browser_download_url: a.browser_download_url })) : []
  }));
  try {
    sessionStorage.setItem("rc-desktop-releases-" + channel, JSON.stringify({ at: Date.now(), list: slim }));
  } catch {
    // a full or blocked store: the page works without it
  }
  return slim;
}

async function load(): Promise<void> {
  let list = cached();
  if (!list) {
    try {
      list = await fetchList();
    } catch {
      // no answer, or the site's connect-src does not allow the API: the build's links stay
      return;
    }
  }
  const now = releasesFrom(list, channel);
  if (now.state === "unknown" || !release || !systems || !install) return;
  release.dataset.state = now.state;
  release.innerHTML = renderRelease(edition, now);
  systems.innerHTML = renderSystems(edition, now, yours);
  const steps = renderFirstStart(edition, now);
  install.innerHTML = steps;
  install.hidden = !steps;
  showSteps();
}

if (release && systems && install) {
  body.classList.add("dl-js");
  if (found === "phone") document.getElementById("dl-phone")?.removeAttribute("hidden");
  markYours();
  showSteps();
  document.addEventListener("click", (e) => {
    const target = e.target as Element | null;
    const tab = target?.closest<HTMLButtonElement>("[data-tab]");
    if (tab) {
      shown = tab.dataset.tab as System;
      started = false;
      return showSteps();
    }
    const link = target?.closest<HTMLAnchorElement>("a[data-get], a[data-help]");
    if (!link) return;
    if (link.dataset.help !== undefined) {
      e.preventDefault();
      return goToSteps((link.dataset.help as System) || shown, false);
    }
    // counted (./downloadEvent.ts), the releases page too: the click that has no file to get
    if (link.dataset.get) downloadClicked(link.dataset.get as System, link.href, edition === "classic");
    // the releases page is no download: it opens on GitHub
    if (link.href === RELEASES_PAGE) return;
    goToSteps(link.dataset.get as System, true);
  });
  void load();
}
