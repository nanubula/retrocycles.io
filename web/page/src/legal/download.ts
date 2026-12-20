// The download pages (/download/ for Retrocycles, /download/classic/ for its Classic package): which
// release and which files they offer, and their parts as HTML. tools/legal-pages.ts renders the
// parts when the site is built (<!--rc:download-->, <!--rc:systems-->, <!--rc:firststart--> and
// <!--rc:os-icons-->) from the releases that GitHub listed then; ./downloadPage.ts renders them again in
// the browser from the list of now.
//
// Where the files are (desktop/release/README.md): each release is a GitHub release `desktop.N` of
// the public repository, never "latest". A test release is a pre-release; a promotion to stable
// makes it a full release. So the newest full `desktop.N` is the stable release. The page reads the
// list from the GitHub API, which answers with CORS. The channel files (stable.json on the
// release `desktop-channels`) cannot be read: a release file redirects to another host with no
// CORS header. The file names are the release workflow's (package_release.sh, package_mac.sh).
//
// UNSIGNED: while a system's builds have no code signature, its "first start" says how to get past
// the system's warning. Set a system to false when its builds are signed.
export const UNSIGNED = { windows: true, macos: true };

import { releaseLabel, releaseNumber, releaseVersion } from "../desktopVersion.ts";

export const DESKTOP_REPO = "nanubula/retrocycles.io";
export const RELEASES_PAGE = `https://github.com/${DESKTOP_REPO}/releases`;
export const RELEASES_API = `https://api.github.com/repos/${DESKTOP_REPO}/releases?per_page=100`;

export type Edition = "standard" | "classic";
export type System = "windows" | "macos" | "linux";
export type Channel = "stable" | "test";

export const SYSTEMS: System[] = ["windows", "macos", "linux"];

// what the GitHub API gives for a release, as far as the page reads it
export interface GhAsset {
  name: string;
  size: number;
  browser_download_url: string;
}

export interface GhRelease {
  tag_name: string;
  draft?: boolean;
  prerelease?: boolean;
  published_at?: string | null;
  html_url?: string;
  assets?: GhAsset[];
}

export interface DesktopFile {
  system: System;
  main: boolean;
  label: string;
  name: string;
  url: string;
  size: number;
}

// "none": the list has no release for the channel. "unknown": there was no list (no answer, a
// refusal, a build with no network); the page then sends the player to the releases page.
export type Releases = { state: "none" } | { state: "unknown" } | { state: "release"; release: GhRelease };

// the package of each file: Intel Macs have their own (macos-x64). A browser cannot tell an Intel Mac from an Apple silicon one
// (Safari says "Intel Mac OS X" on both), so the macOS column offers both: Apple silicon as its button, Intel as a link.
const FILES: { system: System; main: boolean; pkg: string; suffix: string; label: string }[] = [
  { system: "windows", main: true, pkg: "windows-x64", suffix: "-setup.exe", label: "Installer" },
  { system: "windows", main: false, pkg: "windows-x64", suffix: ".zip", label: "Portable zip" },
  { system: "macos", main: true, pkg: "macos-arm64", suffix: ".dmg", label: "Apple silicon disk image" },
  { system: "macos", main: false, pkg: "macos-x64", suffix: ".dmg", label: "Intel Mac disk image" },
  { system: "linux", main: true, pkg: "linux-x64", suffix: ".AppImage", label: "AppImage" },
  { system: "linux", main: false, pkg: "linux-x64", suffix: ".tar.gz", label: "tar.gz archive" }
];

export const SYSTEM_NAME: Record<System, string> = { windows: "Windows", macos: "macOS", linux: "Linux" };

const NEEDS: Record<System, string> = {
  windows: "Windows 10 or 11, 64-bit.",
  macos: "macOS 11 or later. Apple silicon (M1 or later), or an Intel Mac with the Intel disk image.",
  linux: "64-bit PC (x86_64), Ubuntu 20.04, Debian 11 or newer, with WebKitGTK."
};

// the app's name, in both packages: the Classic package installs as Retrocycles too, and replaces the other
const APP = "Retrocycles";

// the newest release of the channel in an API answer: stable takes full releases only, test takes
// pre-releases too. Drafts and other tags (the server's, desktop-channels) never count.
export function pickRelease(list: unknown, channel: Channel): GhRelease | null {
  if (!Array.isArray(list)) return null;
  let best: GhRelease | null = null;
  let bestN = -1;
  for (const r of list as GhRelease[]) {
    if (!r || typeof r.tag_name !== "string" || r.draft) continue;
    if (channel === "stable" && r.prerelease) continue;
    const n = releaseNumber(r.tag_name);
    if (n !== null && n > bestN) {
      best = r;
      bestN = n;
    }
  }
  return best;
}

// stable with no full release yet: the newest pre-release, so the page (and the links to it) never says "not out yet"
// while one can be downloaded
export function releasesFrom(list: unknown, channel: Channel): Releases {
  if (!Array.isArray(list)) return { state: "unknown" };
  const release = pickRelease(list, channel) ?? (channel === "stable" ? pickRelease(list, "test") : null);
  return release ? { state: "release", release } : { state: "none" };
}

// the files of one edition in a release, in the page's order (each system's main file first); a
// file the release does not have is left out
export function editionFiles(release: GhRelease, edition: Edition): DesktopFile[] {
  const n = releaseNumber(release.tag_name);
  if (n === null) return [];
  const assets = new Map((release.assets ?? []).map((a) => [a.name, a]));
  const out: DesktopFile[] = [];
  for (const f of FILES) {
    const name = `retrocycles-${releaseVersion(n)}-${f.pkg}${edition === "classic" ? "-classic" : ""}${f.suffix}`;
    const a = assets.get(name);
    if (!a || typeof a.browser_download_url !== "string" || !/^https:\/\//.test(a.browser_download_url)) continue;
    out.push({ system: f.system, main: f.main, label: f.label, name, url: a.browser_download_url, size: a.size });
  }
  return out;
}

// the visitor's system from the browser's own words; "phone" for a phone or a tablet
export function detectSystem(userAgent: string, platform = ""): System | "phone" | null {
  const ua = userAgent || "";
  if (/Android|iPhone|iPad|iPod|Mobile/i.test(ua)) return "phone";
  const p = (platform || "").toLowerCase();
  // an iPad that asks for the desktop site says Macintosh, but has touch: the caller checks maxTouchPoints
  if (p.startsWith("win") || /Windows NT/.test(ua)) return "windows";
  if (p.startsWith("mac") || /Macintosh|Mac OS X/.test(ua)) return "macos";
  if (p.startsWith("linux") || /Linux|X11/.test(ua)) return /CrOS/.test(ua) ? null : "linux";
  return null;
}

// a tablet or phone that asks for the desktop site says Macintosh (iPad) or X11 Linux (Android): a screen with touch
// points and no pointer that hovers (no mouse, no trackpad) is no computer to install on
export function systemOnDevice(found: System | "phone" | null, touchPoints: number, touchOnly: boolean): System | "phone" | null {
  if ((found === "macos" || found === "linux") && touchPoints > 1 && touchOnly) return "phone";
  return found;
}

export function sizeText(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return "";
  return Math.max(1, Math.round(bytes / 1048576)) + " MB";
}

export function dateText(iso: string | null | undefined): string {
  if (!iso) return "";
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return "";
  return d.toLocaleDateString("en-US", { month: "long", day: "numeric", year: "numeric", timeZone: "UTC" });
}

function esc(s: string): string {
  return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
}

// the systems in the page's order: the visitor's first, then the others in their usual order
export function systemOrder(yours: System | null): System[] {
  return yours ? [yours, ...SYSTEMS.filter((s) => s !== yours)] : SYSTEMS;
}


// The systems' marks, one SVG sprite per page (<!--rc:os-icons-->): the Windows mark drawn as its four
// squares, the Apple and Tux marks from Simple Icons (CC0, simpleicons.org). Each is used by
// osIcon() wherever a system is named on a button or a column.
export const OS_SPRITE =
  '<svg class="dl-sprite" aria-hidden="true" focusable="false">' +
  '<symbol id="os-windows" viewBox="0 0 24 24"><path d="M0 0h11.2v11.2H0zM12.8 0H24v11.2H12.8zM0 12.8h11.2V24H0zM12.8 12.8H24V24H12.8z"/></symbol>' +
  '<symbol id="os-macos" viewBox="0 0 24 24"><path d="M12.152 6.896c-.948 0-2.415-1.078-3.96-1.04-2.04.027-3.91 1.183-4.961 3.014-2.117 3.675-.546 9.103 1.519 12.09 1.013 1.454 2.208 3.09 3.792 3.039 1.52-.065 2.09-.987 3.935-.987 1.831 0 2.35.987 3.96.948 1.637-.026 2.676-1.48 3.676-2.948 1.156-1.688 1.636-3.325 1.662-3.415-.039-.013-3.182-1.221-3.22-4.857-.026-3.04 2.48-4.494 2.597-4.559-1.429-2.09-3.623-2.324-4.39-2.376-2-.156-3.675 1.09-4.61 1.09zM15.53 3.83c.843-1.012 1.4-2.427 1.245-3.83-1.207.052-2.662.805-3.532 1.818-.78.896-1.454 2.338-1.273 3.714 1.338.104 2.715-.688 3.559-1.701"/></symbol>' +
  '<symbol id="os-linux" viewBox="0 0 24 24"><path d="M12.504 0c-.155 0-.315.008-.48.021-4.226.333-3.105 4.807-3.17 6.298-.076 1.092-.3 1.953-1.05 3.02-.885 1.051-2.127 2.75-2.716 4.521-.278.832-.41 1.684-.287 2.489a.424.424 0 00-.11.135c-.26.268-.45.6-.663.839-.199.199-.485.267-.797.4-.313.136-.658.269-.864.68-.09.189-.136.394-.132.602 0 .199.027.4.055.536.058.399.116.728.04.97-.249.68-.28 1.145-.106 1.484.174.334.535.47.94.601.81.2 1.91.135 2.774.6.926.466 1.866.67 2.616.47.526-.116.97-.464 1.208-.946.587-.003 1.23-.269 2.26-.334.699-.058 1.574.267 2.577.2.025.134.063.198.114.333l.003.003c.391.778 1.113 1.132 1.884 1.071.771-.06 1.592-.536 2.257-1.306.631-.765 1.683-1.084 2.378-1.503.348-.199.629-.469.649-.853.023-.4-.2-.811-.714-1.376v-.097l-.003-.003c-.17-.2-.25-.535-.338-.926-.085-.401-.182-.786-.492-1.046h-.003c-.059-.054-.123-.067-.188-.135a.357.357 0 00-.19-.064c.431-1.278.264-2.55-.173-3.694-.533-1.41-1.465-2.638-2.175-3.483-.796-1.005-1.576-1.957-1.56-3.368.026-2.152.236-6.133-3.544-6.139zm.529 3.405h.013c.213 0 .396.062.584.198.19.135.33.332.438.533.105.259.158.459.166.724 0-.02.006-.04.006-.06v.105a.086.086 0 01-.004-.021l-.004-.024a1.807 1.807 0 01-.15.706.953.953 0 01-.213.335.71.71 0 00-.088-.042c-.104-.045-.198-.064-.284-.133a1.312 1.312 0 00-.22-.066c.05-.06.146-.133.183-.198.053-.128.082-.264.088-.402v-.02a1.21 1.21 0 00-.061-.4c-.045-.134-.101-.2-.183-.333-.084-.066-.167-.132-.267-.132h-.016c-.093 0-.176.03-.262.132a.8.8 0 00-.205.334 1.18 1.18 0 00-.09.4v.019c.002.089.008.179.02.267-.193-.067-.438-.135-.607-.202a1.635 1.635 0 01-.018-.2v-.02a1.772 1.772 0 01.15-.768c.082-.22.232-.406.43-.533a.985.985 0 01.594-.2zm-2.962.059h.036c.142 0 .27.048.399.135.146.129.264.288.344.465.09.199.14.4.153.667v.004c.007.134.006.2-.002.266v.08c-.03.007-.056.018-.083.024-.152.055-.274.135-.393.2.012-.09.013-.18.003-.267v-.015c-.012-.133-.04-.2-.082-.333a.613.613 0 00-.166-.267.248.248 0 00-.183-.064h-.021c-.071.006-.13.04-.186.132a.552.552 0 00-.12.27.944.944 0 00-.023.33v.015c.012.135.037.2.08.334.046.134.098.2.166.268.01.009.02.018.034.024-.07.057-.117.07-.176.136a.304.304 0 01-.131.068 2.62 2.62 0 01-.275-.402 1.772 1.772 0 01-.155-.667 1.759 1.759 0 01.08-.668 1.43 1.43 0 01.283-.535c.128-.133.26-.2.418-.2zm1.37 1.706c.332 0 .733.065 1.216.399.293.2.523.269 1.052.468h.003c.255.136.405.266.478.399v-.131a.571.571 0 01.016.47c-.123.31-.516.643-1.063.842v.002c-.268.135-.501.333-.775.465-.276.135-.588.292-1.012.267a1.139 1.139 0 01-.448-.067 3.566 3.566 0 01-.322-.198c-.195-.135-.363-.332-.612-.465v-.005h-.005c-.4-.246-.616-.512-.686-.71-.07-.268-.005-.47.193-.6.224-.135.38-.271.483-.336.104-.074.143-.102.176-.131h.002v-.003c.169-.202.436-.47.839-.601.139-.036.294-.065.466-.065zm2.8 2.142c.358 1.417 1.196 3.475 1.735 4.473.286.534.855 1.659 1.102 3.024.156-.005.33.018.513.064.646-1.671-.546-3.467-1.089-3.966-.22-.2-.232-.335-.123-.335.59.534 1.365 1.572 1.646 2.757.13.535.16 1.104.021 1.67.067.028.135.06.205.067 1.032.534 1.413.938 1.23 1.537v-.043c-.06-.003-.12 0-.18 0h-.016c.151-.467-.182-.825-1.065-1.224-.915-.4-1.646-.336-1.77.465-.008.043-.013.066-.018.135-.068.023-.139.053-.209.064-.43.268-.662.669-.793 1.187-.13.533-.17 1.156-.205 1.869v.003c-.02.334-.17.838-.319 1.35-1.5 1.072-3.58 1.538-5.348.334a2.645 2.645 0 00-.402-.533 1.45 1.45 0 00-.275-.333c.182 0 .338-.03.465-.067a.615.615 0 00.314-.334c.108-.267 0-.697-.345-1.163-.345-.467-.931-.995-1.788-1.521-.63-.4-.986-.87-1.15-1.396-.165-.534-.143-1.085-.015-1.645.245-1.07.873-2.11 1.274-2.763.107-.065.037.135-.408.974-.396.751-1.14 2.497-.122 3.854a8.123 8.123 0 01.647-2.876c.564-1.278 1.743-3.504 1.836-5.268.048.036.217.135.289.202.218.133.38.333.59.465.21.201.477.335.876.335.039.003.075.006.11.006.412 0 .73-.134.997-.268.29-.134.52-.334.74-.4h.005c.467-.135.835-.402 1.044-.7zm2.185 8.958c.037.6.343 1.245.882 1.377.588.134 1.434-.333 1.791-.765l.211-.01c.315-.007.577.01.847.268l.003.003c.208.199.305.53.391.876.085.4.154.78.409 1.066.486.527.645.906.636 1.14l.003-.007v.018l-.003-.012c-.015.262-.185.396-.498.595-.63.401-1.746.712-2.457 1.57-.618.737-1.37 1.14-2.036 1.191-.664.053-1.237-.2-1.574-.898l-.005-.003c-.21-.4-.12-1.025.056-1.69.176-.668.428-1.344.463-1.897.037-.714.076-1.335.195-1.814.12-.465.308-.797.641-.984l.045-.022zm-10.814.049h.01c.053 0 .105.005.157.014.376.055.706.333 1.023.752l.91 1.664.003.003c.243.533.754 1.064 1.189 1.637.434.598.77 1.131.729 1.57v.006c-.057.744-.48 1.148-1.125 1.294-.645.135-1.52.002-2.395-.464-.968-.536-2.118-.469-2.857-.602-.369-.066-.61-.2-.723-.4-.11-.2-.113-.602.123-1.23v-.004l.002-.003c.117-.334.03-.752-.027-1.118-.055-.401-.083-.71.043-.94.16-.334.396-.4.69-.533.294-.135.64-.202.915-.47h.002v-.002c.256-.268.445-.601.668-.838.19-.201.38-.336.663-.336zm7.159-9.074c-.435.201-.945.535-1.488.535-.542 0-.97-.267-1.28-.466-.154-.134-.28-.268-.373-.335-.164-.134-.144-.333-.074-.333.109.016.129.134.199.2.096.066.215.2.36.333.292.2.68.467 1.167.467.485 0 1.053-.267 1.398-.466.195-.135.445-.334.648-.467.156-.136.149-.267.279-.267.128.016.034.134-.147.332a8.097 8.097 0 01-.69.468zm-1.082-1.583V5.64c-.006-.02.013-.042.029-.05.074-.043.18-.027.26.004.063 0 .16.067.15.135-.006.049-.085.066-.135.066-.055 0-.092-.043-.141-.068-.052-.018-.146-.008-.163-.065zm-.551 0c-.02.058-.113.049-.166.066-.047.025-.086.068-.14.068-.05 0-.13-.02-.136-.068-.01-.066.088-.133.15-.133.08-.031.184-.047.259-.005.019.009.036.03.03.05v.02h.003z"/></symbol>' +
  "</svg>";

export function osIcon(system: System, cls = "dl-os"): string {
  return `<svg class="${cls}" aria-hidden="true" focusable="false"><use href="#os-${system}"/></svg>`;
}

const ARROW =
  '<svg class="dl-arrow" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><path d="M12 4v12M6 11l6 6 6-6M5 20h14"/></svg>';

// the file's words under a button: what the file is and its size, apart by a gap
function fileLine(f: DesktopFile): string {
  const size = sizeText(f.size);
  return `<span>${esc(f.label)}</span>` + (size ? `<span>${esc(size)}</span>` : "");
}

// the title's line: the release's name, its day, its notes, apart by gaps; or why there is nothing to get
export function renderRelease(edition: Edition, releases: Releases): string {
  if (releases.state === "release") {
    const release = releases.release;
    const page = release.html_url && /^https:\/\//.test(release.html_url) ? release.html_url : RELEASES_PAGE;
    const date = dateText(release.published_at);
    const n = releaseNumber(release.tag_name);
    return (
      `<p class="dl-release"><span>Version <b>${esc(n === null ? release.tag_name : releaseLabel(n))}</b></span>` +
      (date ? `<span>${esc(date)}</span>` : "") +
      `<a href="${esc(page)}">Release notes</a></p>`
    );
  }
  if (releases.state === "none") {
    return `<p class="dl-release dl-none">The first release is not out yet. <a href="${browserGame(edition)}">Play in the browser</a> until then.</p>`;
  }
  return `<p class="dl-release">The files are on the releases page on GitHub.</p>`;
}

// the systems' columns, in their usual order: each system's mark, what it needs, its main file as a
// button, then one line with what that file is, the other files and the way to the install steps.
// `yours` is marked, never moved.
export function renderSystems(edition: Edition, releases: Releases, yours: System | null = null): string {
  const release = releases.state === "release" ? releases.release : null;
  const files = release ? editionFiles(release, edition) : [];
  const lines: string[] = [`<ul class="dl-cols">`];
  for (const system of SYSTEMS) {
    const main = files.find((f) => f.system === system && f.main);
    const others = files.filter((f) => f.system === system && !f.main);
    const out: string[] = [`<li class="dl-sys${yours === system ? " is-yours" : ""}" data-system="${system}">`];
    out.push(`<div class="dl-sys-head">${osIcon(system)}<h3 class="dl-sys-name">${SYSTEM_NAME[system]}</h3><span class="dl-sys-yours">Your system</span></div>`);
    out.push(`<p class="dl-needs">${esc(NEEDS[system])}</p>`);
    if (main) {
      out.push(`<a class="dl-btn" href="${esc(main.url)}" data-get="${system}"><span>Download<span class="dl-hide"> for ${SYSTEM_NAME[system]}</span></span>${ARROW}</a>`);
    } else if (releases.state === "none") {
      out.push(`<p class="dl-btn is-out">Not out yet</p>`);
    } else {
      // no list, or a release without this system's files: the releases page has them
      out.push(`<a class="dl-btn" href="${RELEASES_PAGE}" data-get="${system}"><span>Releases on GitHub</span>${ARROW}</a>`);
    }
    if (releases.state !== "none") {
      const links = others.map((f) => `<a href="${esc(f.url)}" data-get="${system}">${esc(f.label)}</a>`);
      links.push(`<a href="#first-${system}" data-help="${system}">How to install</a>`);
      out.push(`<p class="dl-more">${main ? `<span class="dl-file">${fileLine(main)}</span>` : ""}${links.join("")}</p>`);
    }
    out.push(`</li>`);
    lines.push(out.join("\n"));
  }
  lines.push(`</ul>`);
  return lines.join("\n");
}

// the browser game, from the page's folder
function browserGame(edition: Edition): string {
  return edition === "classic" ? "../../" : "../";
}

const DISTROS: [string, string][] = [
  // the same commands as the game's install screen (src/tron/gPageHostLinuxWire.cpp)
  ["Debian, Ubuntu, Mint, Pop!_OS", "sudo apt install libwebkit2gtk-4.1-0"],
  ["Ubuntu 20.04, Debian 11, Mint 20", "sudo apt install libwebkit2gtk-4.0-37"],
  ["Fedora", "sudo dnf install webkit2gtk4.1"],
  ["Arch, Manjaro, EndeavourOS", "sudo pacman -S webkit2gtk-4.1"],
  ["openSUSE", "sudo zypper install libwebkit2gtk-4_1-0"]
];

function code(s: string): string {
  return `<code class="dl-cmd">${esc(s)}</code>`;
}

// a system's steps in two parts, side by side where there is room: what to do, and the rest
const NOTE_MAIN = `<div class="dl-note-main">`;
const NOTE_MORE = `</div><div class="dl-note-more">`;
const NOTE_END = `</div></section>`;

// what to do at the first start on each system, in the install section: the unsigned steps while UNSIGNED
// says so. Without script all three show; with it one system at a time, the visitor's or the downloaded one.
export function renderFirstStart(edition: Edition, releases: Releases, unsigned = UNSIGNED): string {
  if (releases.state === "none") return "";
  const app = APP;
  const files = releases.state === "release" ? editionFiles(releases.release, edition) : [];
  const fileName = (system: System, main: boolean, fallback: string) =>
    files.find((f) => f.system === system && f.main === main)?.name ?? fallback;
  const classic = edition === "classic" ? "-classic" : "";
  const appImage = fileName("linux", true, `retrocycles-*-linux-x64${classic}.AppImage`);
  const tarball = fileName("linux", false, `retrocycles-*-linux-x64${classic}.tar.gz`);
  const launcher = "retrocycles";
  const out: string[] = [];
  out.push(`<div class="dl-install-head">`);
  out.push(`<h2 id="first-start-head" tabindex="-1">How to install</h2>`);
  out.push(`<div class="dl-tabs" aria-label="System">${SYSTEMS.map((s) => `<button type="button" data-tab="${s}">${osIcon(s, "dl-tab-os")}${SYSTEM_NAME[s]}</button>`).join("")}</div>`);
  out.push(`</div>`);
  out.push(`<p class="dl-started" id="dl-started" role="status" hidden></p>`);

  const win = [`<section class="dl-note" id="first-windows" data-system="windows" aria-label="Windows">`];
  win.push(`<h3>Windows</h3>`);
  win.push(NOTE_MAIN);
  if (unsigned.windows) {
    win.push(`<p>This release does not have a code signature yet. Windows warns you before the first start.</p>`);
    win.push(`<ol class="dl-steps">`);
    win.push(`<li>Open the installer. If your browser warns you about the file, select <b>Keep</b>.</li>`);
    win.push(`<li>Windows shows <b>Windows protected your PC</b>. Select <b>More info</b>.</li>`);
    win.push(`<li>Select <b>Run anyway</b>.</li>`);
    win.push(`</ol>`);
  } else {
    win.push(`<p>Open the installer.</p>`);
  }
  win.push(NOTE_MORE);
  win.push(`<p class="dl-quiet">The portable zip: extract all the files, then open <b>${esc(app)}.exe</b> in the Retrocycles folder.${unsigned.windows ? " Windows shows the same warning." : ""}</p>`);
  if (unsigned.windows) {
    win.push(`<p class="dl-quiet">With Smart App Control on (Windows 11), Windows blocks the game and does not show Run anyway. Play in the browser until the signed release is out.</p>`);
  }
  win.push(NOTE_END);
  out.push(win.join("\n"));

  const mac = [`<section class="dl-note" id="first-macos" data-system="macos" aria-label="macOS">`];
  mac.push(`<h3>macOS</h3>`);
  mac.push(NOTE_MAIN);
  if (unsigned.macos) {
    mac.push(`<p>Apple did not check this release yet (no notarization). macOS stops the first start.</p>`);
  }
  mac.push(`<ol class="dl-steps">`);
  mac.push(`<li>Open the disk image. Drag <b>${esc(app)}</b> to <b>Applications</b>.</li>`);
  if (unsigned.macos) {
    mac.push(`<li>Open ${esc(app)} from Applications. macOS says that it cannot open it. Select <b>Done</b>.</li>`);
    mac.push(`<li>Open <b>System Settings</b>, then <b>Privacy &amp; Security</b>. Scroll down to <b>Security</b>. Next to the message about ${esc(app)}, select <b>Open Anyway</b>.</li>`);
    mac.push(`<li>Select <b>Open Anyway</b> again and type your password. The game starts.</li>`);
  } else {
    mac.push(`<li>Open ${esc(app)} from Applications.</li>`);
  }
  mac.push(`</ol>`);
  if (unsigned.macos) {
    mac.push(NOTE_MORE);
    mac.push(`<p class="dl-quiet">On macOS 14 and earlier, you can also Control-click ${esc(app)} in Applications, select <b>Open</b>, then select <b>Open</b> again.</p>`);
    mac.push(`<p class="dl-quiet">Or, in Terminal:</p>`);
    mac.push(`<p>${code(`xattr -dr com.apple.quarantine "/Applications/${app}.app"`)}</p>`);
  }
  mac.push(NOTE_END);
  out.push(mac.join("\n"));

  const linux = [`<section class="dl-note" id="first-linux" data-system="linux" aria-label="Linux">`];
  linux.push(`<h3>Linux</h3>`);
  linux.push(NOTE_MAIN);
  linux.push(`<p>The AppImage: make it executable, then start it.</p>`);
  linux.push(`<p>${code(`chmod +x ${appImage}`)}${code(`./${appImage}`)}</p>`);
  linux.push(`<p>The archive: extract it, then start ${esc(launcher)} in the Retrocycles folder.</p>`);
  linux.push(`<p>${code(`tar -xzf ${tarball}`)}${code(`./Retrocycles/${launcher}`)}</p>`);
  linux.push(NOTE_MORE);
  linux.push(`<p class="dl-quiet">The menus use WebKitGTK 4.1 from your system. If it is not installed, the game shows the command for your system, and you can play with the classic menus until you install it.</p>`);
  linux.push(`<dl class="dl-distros">`);
  for (const [names, command] of DISTROS) linux.push(`<dt>${esc(names)}</dt><dd>${code(command)}</dd>`);
  linux.push(`</dl>`);
  linux.push(NOTE_END);
  out.push(linux.join("\n"));
  return out.join("\n");
}
