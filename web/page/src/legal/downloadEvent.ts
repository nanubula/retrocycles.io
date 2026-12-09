// The download pages' one usage event (platform-contract "Analytics events", download_clicked): a download link
// clicked, with the system, the file, Classic or not, and where the visitor came from (the link's ?c= campaign code,
// as a news post's link carries c=news, and the referrer reduced to news, site, other or direct). The pages send no
// page_view: they count in no visitor or page load number.
//
// The same rules as the game page's events (../platform/analytics.ts), without loading that module and React: nothing
// with Global Privacy Control, in an automated browser, without a platform whose features.analytics is on, or when
// the stored choice (the cookie question, Settings' USAGE STATISTICS, localStorage rc.cookies) says no. Where the
// platform says consent is needed, only after an Accept given on the game page: these pages ask no question.
import { RELEASES_PAGE, type System } from "./download.ts";

type Props = Record<string, string | boolean>;

const usage: Promise<string | null> = apiWhenOn();

// the platform's address when the event may go, else null
async function apiWhenOn(): Promise<string | null> {
  try {
    if ((navigator as Navigator & { globalPrivacyControl?: boolean }).globalPrivacyControl === true) return null;
    if (navigator.webdriver === true) return null;
    const stored = localStorage.getItem("rc.cookies");
    if (stored === "denied") return null;
    // platform.json is at the site's root (/, /2/): one level up from /download/, two from /download/classic/
    const root = document.body.dataset.doc === "download/classic" ? "../../" : "../";
    const page = await fetch(new URL(root + "platform.json", location.href), { cache: "no-cache" });
    if (!page.ok) return null;
    const apiUrl = (await page.json())?.apiUrl;
    if (typeof apiUrl !== "string" || !/^https?:\/\//.test(apiUrl)) return null;
    const api = apiUrl.replace(/\/+$/, "");
    const response = await fetch(api + "/v1/platform/config", { credentials: "include" });
    if (!response.ok) return null;
    const config = await response.json();
    if (config?.features?.analytics !== true) return null;
    if (config.googleAnalytics?.consentRequired === true && stored !== "granted") return null;
    return api;
  } catch {
    return null;
  }
}

export function campaign(search = location.search): string | undefined {
  const query = new URLSearchParams(search);
  const code = (query.get("c") ?? query.get("ref") ?? "").trim().toLowerCase();
  return /^[a-z0-9_-]{1,32}$/.test(code) ? code : undefined;
}

// where the visitor came from: a news post of this site, another page of it, another site (and its origin), or nothing said
export function cameFrom(referrer = document.referrer, here = location.href): { from: string; referrer?: string } {
  if (!referrer) return { from: "direct" };
  try {
    const url = new URL(referrer);
    const site = new URL(here);
    if (url.origin === site.origin) return { from: /^\/(2\/)?news(\/|$)/.test(url.pathname) ? "news" : "site" };
    const origin = (url.protocol + "//" + url.host).toLowerCase();
    return /^https?:\/\/[a-z0-9.-]{1,100}(:[0-9]{1,5})?$/.test(origin) ? { from: "other", referrer: origin } : { from: "other" };
  } catch {
    return { from: "direct" };
  }
}

// the file a link gets, by its name's ending (the release workflow's names, ./download.ts)
export function fileOf(href: string): string {
  if (href === RELEASES_PAGE) return "releases";
  const name = href.split(/[?#]/)[0].toLowerCase();
  if (name.endsWith("-setup.exe")) return "setup";
  if (name.endsWith(".zip")) return "zip";
  if (name.endsWith(".dmg")) return "dmg";
  if (name.endsWith(".appimage")) return "appimage";
  if (name.endsWith(".tar.gz")) return "targz";
  return "other";
}

let seq = 0;
// the page session: 128 random bits, base64url, this page load only
const page = (() => {
  const bytes = new Uint8Array(16);
  crypto.getRandomValues(bytes);
  return btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
})();

export function downloadClicked(system: System, href: string, classic: boolean): void {
  const came = cameFrom();
  const props: Props = { os: system, file: fileOf(href), classic, from: came.from };
  const code = campaign();
  if (code) props.campaign = code;
  if (came.referrer) props.referrer = came.referrer;
  const event = { seq: ++seq, name: "download_clicked", t: Date.now(), props };
  if (new URLSearchParams(location.search).get("analytics") === "debug") {
    console.info("analytics: " + JSON.stringify({ page, events: [event] }));
    return;
  }
  void usage.then((api) => {
    if (!api) return;
    const url = api + "/v1/events";
    const body = JSON.stringify({ page, events: [event] });
    try {
      // text/plain: a CORS "simple" request; a beacon survives the page going away (a link that opens another page)
      if (typeof navigator.sendBeacon === "function" && navigator.sendBeacon(url, body)) return;
      void fetch(url, { method: "POST", body, credentials: "include", keepalive: true, cache: "no-store", headers: { "Content-Type": "text/plain;charset=UTF-8" } }).catch(() => {});
    } catch {
      // dropped: never in the visitor's way
    }
  });
}
