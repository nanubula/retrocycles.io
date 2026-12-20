// The download pages (src/legal/download.ts, download/ and download/classic/): which release and
// which files they offer, the visitor's system, the first-start steps while the builds are
// unsigned, and the pages themselves: built, unlisted, with their links one or two folders down.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import {
  detectSystem,
  editionFiles,
  pickRelease,
  releasesFrom,
  systemOnDevice,
  renderFirstStart,
  renderRelease,
  renderSystems,
  systemOrder,
  RELEASES_PAGE,
  type GhRelease
} from "../src/legal/download.ts";
import { releaseLabel, releaseName, releaseNumber, releaseVersion } from "../src/desktopVersion.ts";
import { renderDoc } from "../tools/legal-pages.ts";
import { sitemap } from "../tools/social.ts";
import { BUILT_DOCS, DOCS } from "../src/legal/config.ts";

const BASE = "https://github.com/nanubula/retrocycles.io/releases/download/";

function release(n: number, prerelease: boolean, ids: string[]): GhRelease {
  return {
    tag_name: "desktop." + n,
    prerelease,
    published_at: "2000-01-15T12:00:00Z",
    html_url: "https://github.com/nanubula/retrocycles.io/releases/tag/desktop." + n,
    assets: ids.map((id) => ({ name: `retrocycles-${releaseVersion(n)}-${id}`, size: 88 * 1048576, browser_download_url: `${BASE}desktop.${n}/retrocycles-${releaseVersion(n)}-${id}` }))
  };
}

const ALL = [
  "windows-x64-setup.exe",
  "windows-x64.zip",
  "windows-x64-classic-setup.exe",
  "windows-x64-classic.zip",
  "macos-arm64.dmg",
  "macos-arm64.zip",
  "macos-arm64-classic.dmg",
  "macos-x64.dmg",
  "macos-x64.zip",
  "macos-x64-classic.dmg",
  "linux-x64.AppImage",
  "linux-x64.tar.gz",
  "linux-x64.zip",
  "linux-x64-classic.AppImage",
  "linux-x64-classic.tar.gz"
];

const LIST = [
  release(100000, true, ALL),
  { tag_name: "desktop-channels", prerelease: true, assets: [] },
  release(90100, false, ALL),
  { ...release(110000, false, ALL), draft: true },
  release(90001, false, ALL),
  { tag_name: "v0.2.9-sty+ct+ap+io.4", prerelease: false, assets: [] }
];

test("stable takes the newest full desktop release; test takes pre-releases too; drafts and other tags never", () => {
  assert.equal(pickRelease(LIST, "stable")?.tag_name, "desktop.90100");
  assert.equal(pickRelease(LIST, "test")?.tag_name, "desktop.100000");
  assert.equal(pickRelease([LIST[1], LIST[5]], "stable"), null);
  assert.equal(pickRelease({ message: "API rate limit exceeded" }, "stable"), null);
  assert.deepEqual(releasesFrom([LIST[5]], "stable"), { state: "none" });
  assert.deepEqual(releasesFrom(null, "stable"), { state: "unknown" });
});

test("stable with only pre-releases takes the newest pre-release", () => {
  const only = [release(90000, true, ALL), release(80000, true, ALL), LIST[1]];
  const r = releasesFrom(only, "stable");
  assert.equal(r.state === "release" ? r.release.tag_name : r.state, "desktop.90000");
  assert.equal(releasesFrom(LIST, "stable").state === "release" && (releasesFrom(LIST, "stable") as { release: GhRelease }).release.tag_name, "desktop.90100");
});

test("each edition gets its own files, main file first; update zips of macOS and Linux are not offered", () => {
  const r = pickRelease(LIST, "stable")!;
  const standard = editionFiles(r, "standard").map((f) => [f.system, f.main, f.name]);
  assert.deepEqual(standard, [
    ["windows", true, "retrocycles-0.9.1-windows-x64-setup.exe"],
    ["windows", false, "retrocycles-0.9.1-windows-x64.zip"],
    ["macos", true, "retrocycles-0.9.1-macos-arm64.dmg"],
    ["macos", false, "retrocycles-0.9.1-macos-x64.dmg"],
    ["linux", true, "retrocycles-0.9.1-linux-x64.AppImage"],
    ["linux", false, "retrocycles-0.9.1-linux-x64.tar.gz"]
  ]);
  const classic = editionFiles(r, "classic").map((f) => f.name);
  assert.ok(classic.every((n) => n.includes("-classic")));
  assert.equal(classic.length, 6);
  assert.equal(editionFiles(r, "classic")[0].url, BASE + "desktop.90100/retrocycles-0.9.1-windows-x64-classic-setup.exe");
});

test("a release's number is its version, the same rule as desktop/release/version.sh", () => {
  assert.equal(releaseVersion(90000), "0.9.0");
  assert.equal(releaseVersion(90001), "0.9.0.1");
  assert.equal(releaseVersion(100000), "0.10.0");
  assert.equal(releaseVersion(1020304), "1.2.3.4");
  assert.equal(releaseLabel(90000), "0.9.0 beta");
  assert.equal(releaseLabel(1000000), "1.0.0");
  assert.equal(releaseName("desktop.90000"), "Retrocycles 0.9.0 beta");
  assert.equal(releaseName("a build"), "a build");
  assert.equal(releaseNumber("desktop.090000"), null);
});

test("the visitor's system from the browser's words", () => {
  assert.equal(detectSystem("Mozilla/5.0 (Windows NT 10.0; Win64; x64)", "Win32"), "windows");
  assert.equal(detectSystem("Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7)", "MacIntel"), "macos");
  assert.equal(detectSystem("Mozilla/5.0 (X11; Linux x86_64)", "Linux x86_64"), "linux");
  assert.equal(detectSystem("Mozilla/5.0 (Linux; Android 14; Pixel 8) Mobile"), "phone");
  assert.equal(detectSystem("Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X)"), "phone");
  assert.equal(detectSystem("Mozilla/5.0 (X11; CrOS x86_64 14541.0.0)"), null);
  assert.deepEqual(systemOrder("linux"), ["linux", "windows", "macos"]);
});

test("the release line and the columns: a release links its files, the visitor's marked; no release links nothing; no list links the releases page", () => {
  const r = releasesFrom(LIST, "stable");
  assert.match(renderRelease("standard", r), /Version <b>0\.9\.1 beta<\/b>/);

  const cols = renderSystems("standard", r, "macos");
  assert.ok(cols.indexOf('data-system="windows"') < cols.indexOf('data-system="macos"'), "the columns keep their order");
  assert.match(cols, /<li class="dl-sys is-yours" data-system="macos">/);
  assert.match(cols, /macos-arm64\.dmg" data-get="macos"><span>Download<span class="dl-hide"> for macOS/);
  assert.match(cols, /windows-x64\.zip" data-get="windows">Portable zip<\/a>/);
  assert.match(cols, /macos-x64\.dmg" data-get="macos">Intel Mac disk image<\/a>/);
  assert.match(cols, /href="#first-linux" data-help="linux">How to install/);

  const none = renderRelease("classic", { state: "none" });
  assert.match(none, /The first release is not out yet/);
  assert.ok(none.includes('href="../../"'), "the browser game from download/classic/");
  assert.ok(!renderSystems("classic", { state: "none" }).includes("data-get"), "no download link");
  assert.equal(renderFirstStart("classic", { state: "none" }), "");

  assert.equal(renderSystems("standard", { state: "unknown" }).split(`href="${RELEASES_PAGE}" data-get=`).length - 1, 3);
});

test("the first start: the unsigned steps go with one flag per system; Linux always has its commands", () => {
  const r = releasesFrom(LIST, "stable");
  const unsigned = renderFirstStart("classic", r, { windows: true, macos: true });
  assert.match(unsigned, /Windows protected your PC/);
  assert.match(unsigned, /More info/);
  assert.match(unsigned, /Run anyway/);
  assert.match(unsigned, /Open Anyway/);
  // the Classic package's app is Retrocycles too; only its files say classic
  assert.match(unsigned, /xattr -dr com\.apple\.quarantine &quot;\/Applications\/Retrocycles\.app&quot;/);
  assert.match(unsigned, /<b>Retrocycles\.exe<\/b>/);
  assert.ok(!unsigned.includes("Retrocycles Classic") && !unsigned.includes("retrocycles-classic<"));
  assert.match(unsigned, /chmod \+x retrocycles-0\.9\.1-linux-x64-classic\.AppImage/);
  assert.match(unsigned, /\.\/Retrocycles\/retrocycles</);
  assert.match(unsigned, /sudo apt install libwebkit2gtk-4\.1-0/);
  // Ubuntu 20.04 and Debian 11 have only WebKitGTK 4.0: the game's older page helper
  assert.match(unsigned, /sudo apt install libwebkit2gtk-4\.0-37/);
  const signed = renderFirstStart("standard", r, { windows: false, macos: false });
  assert.ok(!/Windows protected|Run anyway|Open Anyway|quarantine|Smart App Control/.test(signed));
  assert.match(signed, /chmod \+x retrocycles-0\.9\.1-linux-x64\.AppImage/);
  // with no list the commands name the file by its pattern
  assert.match(renderFirstStart("standard", { state: "unknown" }), /chmod \+x retrocycles-\*-linux-x64\.AppImage/);
});

test("the two pages are built, unlisted and fill in from the build's releases", () => {
  const FACTS = { commit: "0123456789abcdef0123456789abcdef01234567", buildDate: new Date(0).toISOString().slice(0, 10), stars: null, desktop: LIST };
  for (const id of ["download", "download/classic"]) {
    assert.ok(BUILT_DOCS.some((d) => d.id === id), id + " is built");
    assert.ok(!DOCS.some((d) => d.id === id), id + " is not listed");
    const html = renderDoc(readFileSync(new URL(`../${id}/index.html`, import.meta.url), "utf8"), FACTS);
    assert.match(html, /<meta name="robots" content="noindex">/);
    assert.match(html, new RegExp(`<link rel="canonical" href="https://retrocycles\\.io/${id}/">`));
    assert.match(html, /data-state="release"/);
    assert.match(html, /id="first-start"/);
    assert.match(html, /<symbol id="os-linux"/);
    assert.match(html, /id="dl-systems"/);
    assert.ok(html.indexOf('id="dl-systems"') < html.indexOf('class="dl-why"') && html.indexOf('class="dl-why"') < html.indexOf('id="first-start"'), "the downloads come first");
    const root = id === "download" ? "../" : "../../";
    assert.ok(html.includes(`href="${root}about/"`), "the foot links from the page's folder");
  }
  assert.ok(!sitemap(() => null).includes("/download/"));
});

test("no page or component links the download pages yet", () => {
  for (const file of ["../index.html", "../how-to-play/index.html", "../about/index.html", "../src/components/Docs.tsx"]) {
    assert.ok(!readFileSync(new URL(file, import.meta.url), "utf8").includes("download/"), file);
  }
});

test("a tablet or phone that asks for the desktop site is no computer", () => {
  // Android Chrome's desktop site: X11 Linux, touch only
  const android = detectSystem("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36");
  assert.equal(android, "linux");
  assert.equal(systemOnDevice(android, 5, true), "phone");
  // a Linux laptop with a touch screen and a trackpad
  assert.equal(systemOnDevice("linux", 10, false), "linux");
  assert.equal(systemOnDevice("windows", 10, true), "windows");
});
