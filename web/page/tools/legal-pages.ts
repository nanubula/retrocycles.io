// The trust pages (about, code of conduct, privacy, terms, age, server operators) as static
// documents: web/page/<doc>/index.html are extra Vite HTML entries (dist/<doc>/index.html,
// served at /<doc>/), plain HTML and CSS, no script, no wasm. Before Vite processes them
// this plugin fills them in from src/legal/config.ts and the build:
//
//   <!--rc:head-->          charset, viewport, the documents' stylesheet, noindex while draft
//   <!--rc:top-->           the mark (back to the game) and the "play" line
//   <!--rc:draft-->         the "Draft - not yet reviewed" cell (legal documents, LEGAL.draft)
//   <!--rc:foot-->          the documents' navigation and the licence / build line
//   {{key}}                 a config or build value (escaped); missing -> a placeholder cell
//   {{key:mail}}            an email value as a mailto link
//   {{key:cap}}             a value that starts a sentence (its first letter capitalised)
//   {{todo:words}}          always a placeholder cell: a decision the operator must make
//   <!--rc:if flag-->A<!--rc:else-->B<!--rc:end-->   (flags: sourcePublic, repoWithStars,
//                           repoWithoutStars, sourceOffer, sourceArchive, ageConfirmation,
//                           commitKnown); not nested
//
//   <!--rc:download-->      the download pages' release line (src/legal/download.ts)
//   <!--rc:systems-->       their systems' columns and files
//   <!--rc:os-icons-->      the systems' marks as an SVG sprite
//   <!--rc:firststart-->    their install steps
//
// An `unlisted` document (src/legal/config.ts; operators, download) is built with noindex and stays
// out of the navigation and the sitemap. Three documents have a script: operators, its Apply form,
// and the two download pages. A document's id may have a folder in it (download/classic).
//
// The download pages take the desktop releases from the GitHub API when the build starts (no answer
// within 5 s: the page links the releases page). RC_DESKTOP_RELEASES names a JSON file of that
// answer to use instead (a test of the page before a release exists).
//
// The document's id is its <body data-doc="...">. Anything left unfilled ({{ or <!--rc:)
// fails the build. The licence texts (COPYING.txt, AUTHORS at the repository root) are
// emitted as /licenses/COPYING.txt and /licenses/AUTHORS.txt (served by the dev server too).
import { execSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { fileURLToPath } from "node:url";
import type { Plugin } from "vite";
import { BUILT_DOCS, DOCS, LEGAL, type LegalConfig } from "../src/legal/config.ts";
import { OS_SPRITE, RELEASES_API, releasesFrom, renderFirstStart, renderRelease, renderSystems, type Edition } from "../src/legal/download.ts";
import { attr, site } from "./social.ts";

const PAGE_ROOT = fileURLToPath(new URL("..", import.meta.url));
const REPO_ROOT = resolve(PAGE_ROOT, "../..");

const LICENSE_FILES: Record<string, string> = {
  "licenses/COPYING.txt": resolve(REPO_ROOT, "COPYING.txt"),
  "licenses/AUTHORS.txt": resolve(REPO_ROOT, "AUTHORS")
};

// what a missing value is called in its placeholder cell
const LABELS: Partial<Record<keyof LegalConfig | string, string>> = {
  operator: "operator name",
  contactEmail: "contact email",
  conductEmail: "conduct email",
  postalAddress: "postal address",
  governingLaw: "governing law and courts",
  effectiveDate: "effective date",
  privacyEffectiveDate: "effective date",
  operatorAgreementDate: "effective date",
  emailProvider: "email provider",
  guestRetention: "guest retention period",
  auditRetention: "audit log retention period",
  serverLogRetention: "game server log retention period",
  sourceRepoUrl: "public repository URL"
};

export interface BuildFacts {
  commit: string;
  buildDate: string;
  // the public repository's stars, read from GitHub when the bundle is built (RC_REPO_STARS
  // overrides it); null: not known, and About shows the link without a count
  stars: number | null;
  // the GitHub API's list of releases when the bundle is built; null or absent: not known
  desktop?: unknown;
}

function gitCommit(): string | null {
  try {
    const head = execSync("git rev-parse HEAD", { cwd: PAGE_ROOT, stdio: ["ignore", "pipe", "ignore"] }).toString().trim();
    if (!/^[0-9a-f]{40}$/.test(head)) return null;
    const dirty = execSync("git status --porcelain", { cwd: PAGE_ROOT, stdio: ["ignore", "pipe", "ignore"] }).toString().trim();
    return dirty ? head + "-dirty" : head;
  } catch {
    return null;
  }
}

export function buildFacts(): BuildFacts {
  const env = (process.env.RC_SOURCE_COMMIT || "").trim();
  const commit = /^[0-9a-f]{7,40}(-dirty)?$/.test(env) ? env : gitCommit() || "unknown";
  return { commit, buildDate: new Date().toISOString().slice(0, 10), stars: null };
}

function repoUrl(): string | null {
  return (process.env.RC_SOURCE_REPO_URL || "").trim() || LEGAL.sourceRepoUrl;
}

// "owner/name" of a GitHub repository URL, else null
function githubRepo(url: string | null): string | null {
  const m = url ? /^https:\/\/github\.com\/([\w.-]+\/[\w.-]+?)\/?$/.exec(url) : null;
  return m ? m[1] : null;
}

async function repoStars(): Promise<number | null> {
  const env = (process.env.RC_REPO_STARS ?? "").trim();
  if (/^\d+$/.test(env)) return Number(env);
  const repo = githubRepo(repoUrl());
  if (!repo) return null;
  try {
    const res = await fetch(`https://api.github.com/repos/${repo}`, {
      headers: { Accept: "application/vnd.github+json" },
      signal: AbortSignal.timeout(5000)
    });
    if (!res.ok) return null;
    const body = (await res.json()) as { stargazers_count?: unknown };
    return typeof body.stargazers_count === "number" ? body.stargazers_count : null;
  } catch {
    return null;
  }
}

async function desktopReleases(): Promise<unknown> {
  const file = (process.env.RC_DESKTOP_RELEASES || "").trim();
  if (file) return JSON.parse(readFileSync(file, "utf8"));
  // no list: the download pages are built with the links to the releases page only (the page's script reads the list
  // again in the browser), and the build says so
  const none = (why: string) => {
    console.warn("legal-pages: no desktop release list from GitHub (" + why + "): the download pages link the releases page only");
    return null;
  };
  try {
    const res = await fetch(RELEASES_API, {
      headers: { Accept: "application/vnd.github+json" },
      signal: AbortSignal.timeout(5000)
    });
    if (!res.ok) return none("HTTP " + res.status);
    const list: unknown = await res.json();
    return Array.isArray(list) ? list : none("not a list");
  } catch (e) {
    return none(e instanceof Error ? e.message : String(e));
  }
}

function esc(s: string): string {
  return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
}

function cell(text: string, title = "placeholder: to be filled in"): string {
  return `<span class="ph" title="${esc(title)}">${esc(text)}</span>`;
}

interface Values {
  text: Record<string, string | null>;
  pending: Set<string>;
  flags: Record<string, boolean>;
}

function values(facts: BuildFacts): Values {
  const repo = repoUrl();
  const commitKnown = facts.commit !== "unknown";
  const pureCommit = facts.commit.replace(/-dirty$/, "");
  const sourceUrl = repo && commitKnown ? LEGAL.sourceCommitUrl.replace("{repo}", repo.replace(/\/$/, "")).replace("{commit}", pureCommit) : null;
  const archive = LEGAL.sourceArchiveUrl && commitKnown ? LEGAL.sourceArchiveUrl.replace("{commit}", pureCommit) : null;
  const text: Record<string, string | null> = {
    operator: LEGAL.operator,
    contactEmail: LEGAL.contactEmail,
    conductEmail: LEGAL.conductEmail ?? LEGAL.contactEmail,
    postalAddress: LEGAL.postalAddress,
    governingLaw: LEGAL.governingLaw,
    effectiveDate: LEGAL.effectiveDate,
    privacyEffectiveDate: LEGAL.privacyEffectiveDate ?? LEGAL.effectiveDate,
    operatorAgreementVersion: LEGAL.operatorAgreementVersion,
    operatorAgreementDate: LEGAL.operatorAgreementDate,
    minimumAge: String(LEGAL.minimumAge),
    emailProvider: LEGAL.emailProvider,
    guestRetention: LEGAL.guestRetention,
    auditRetention: LEGAL.auditRetention,
    serverLogRetention: LEGAL.serverLogRetention,
    sourceRepoUrl: repo,
    sourceRepoName: repo ? githubRepo(repo) ?? repo.replace(/^https?:\/\//, "") : null,
    repoStars: facts.stars === null ? null : String(facts.stars),
    sourceUrl,
    sourceArchiveUrl: archive,
    siteHost: LEGAL.siteHost,
    commit: facts.commit,
    commitShort: facts.commit === "unknown" ? "unknown" : pureCommit.slice(0, 12) + (facts.commit.endsWith("-dirty") ? "-dirty" : ""),
    buildDate: facts.buildDate
  };
  return {
    text,
    pending: new Set(LEGAL.pending as string[]),
    flags: {
      sourcePublic: !!sourceUrl,
      repoWithStars: !!repo && facts.stars !== null,
      repoWithoutStars: !!repo && facts.stars === null,
      sourceOffer: !repo,
      sourceArchive: !!archive,
      ageConfirmation: LEGAL.requireAgeConfirmation,
      commitKnown,
      draft: LEGAL.draft
    }
  };
}

function token(v: Values, key: string, mode: string | undefined): string {
  if (key === "todo") return cell("[" + (mode || "to be decided") + "]", "placeholder: a decision for the operator");
  if (!(key in v.text)) throw new Error(`legal-pages: unknown token {{${key}}}`);
  const value = v.text[key];
  if (value === null || value === "") return cell("[" + (LABELS[key] || key) + "]");
  if (mode === "mail") {
    const link = `<a href="mailto:${esc(value)}">${esc(value)}</a>`;
    return v.pending.has(key) ? `<span class="ph" title="placeholder: a default awaiting a decision">${link}</span>` : link;
  }
  if (mode === "link") return `<a href="${esc(value)}">${esc(value)}</a>`;
  if (mode === "cap") return esc(value.charAt(0).toUpperCase() + value.slice(1));
  if (mode) throw new Error(`legal-pages: unknown mode {{${key}:${mode}}}`);
  return v.pending.has(key) ? cell(value, "placeholder: a default awaiting a decision") : esc(value);
}

// the text of the document's own <title> and description (after <!--rc:head-->), for its share tags
function ownTag(html: string, re: RegExp): string | null {
  const m = re.exec(html);
  return m ? m[1].replace(/&quot;/g, '"').replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&amp;/g, "&") : null;
}

// the canonical address (one URL per document: /<doc>/, the directory, which Caddy redirects
// /<doc> to) and what a posted link to it shows
function head(doc: string, html: string): string {
  const info = BUILT_DOCS.find((d) => d.id === doc)!;
  const url = site() + "/" + doc + "/";
  const title = ownTag(html, /<title>([^<]*)<\/title>/);
  const description = ownTag(html, /<meta name="description" content="([^"]*)">/);
  const meta = (key: "name" | "property", id: string, content: string | null) =>
    content ? `<meta ${key}="${id}" content="${attr(content)}">` : "";
  return [
    '<meta charset="utf-8">',
    '<meta name="viewport" content="width=device-width, initial-scale=1">',
    '<meta name="color-scheme" content="dark">',
    (LEGAL.draft && info.legal) || info.unlisted ? '<meta name="robots" content="noindex">' : "",
    `<link rel="canonical" href="${attr(url)}">`,
    meta("property", "og:type", "website"),
    meta("property", "og:site_name", "Retrocycles"),
    meta("property", "og:title", title),
    meta("property", "og:description", description),
    meta("property", "og:url", url),
    meta("property", "og:image", site() + "/share/card.jpg"),
    meta("property", "og:image:alt", "Lightcycles racing in the Retrocycles arena"),
    meta("name", "twitter:card", "summary_large_image"),
    '<link rel="icon" href="/favicon.ico" sizes="any">',
    '<link rel="icon" href="/favicon.svg" type="image/svg+xml">',
    '<link rel="stylesheet" href="/src/legal/docs.css">'
  ]
    .filter(Boolean)
    .join("\n");
}

// the site's root from a document's folder: ../ for /about/, ../../ for /download/classic/
function rootOf(doc: string): string {
  return "../".repeat(doc.split("/").length);
}

function top(doc: string): string {
  const root = rootOf(doc);
  return [
    '<header class="doc-top">',
    `<a class="doc-mark" href="${root}">Retrocycles</a>`,
    `<a class="doc-play" href="${root}">play</a>`,
    "</header>"
  ].join("\n");
}

function draft(doc: string): string {
  const info = BUILT_DOCS.find((d) => d.id === doc)!;
  if (!LEGAL.draft || !info.legal) return "";
  return '<p class="doc-draft" id="doc-draft">Draft - not yet reviewed</p>';
}

function foot(doc: string, v: Values): string {
  const root = rootOf(doc);
  const links = DOCS.map((d) =>
    d.id === doc
      ? `<a href="${root}${d.id}/" aria-current="page">${esc(d.title)}</a>`
      : `<a href="${root}${d.id}/">${esc(d.title)}</a>`
  ).join("\n");
  const build = `<a href="${root}about/#source">Source code</a>.`;
  return [
    '<footer class="doc-foot">',
    '<nav class="doc-nav" aria-label="Retrocycles.io documents">',
    links,
    "</nav>",
    `<p class="doc-licence">Armagetron Advanced is free software under the <a href="${root}licenses/COPYING.txt">GNU General Public License</a>, version 2 or later. ${build}</p>`,
    "</footer>"
  ].join("\n");
}

// a download page's part, from the releases of the build (src/legal/download.ts); the browser
// renders the first three again (src/legal/downloadPage.ts) into the same elements
function downloadPart(doc: string, facts: BuildFacts, part: "release" | "systems" | "first" | "icons"): string {
  if (!doc.startsWith("download")) throw new Error(`legal-pages: a download part outside a download page (${doc})`);
  const edition: Edition = doc === "download/classic" ? "classic" : "standard";
  const releases = facts.desktop == null ? ({ state: "unknown" } as const) : releasesFrom(facts.desktop, "stable");
  if (part === "icons") return OS_SPRITE;
  if (part === "release") {
    return `<div class="dl-get" id="dl-get" data-state="${releases.state}">\n${renderRelease(edition, releases)}\n</div>`;
  }
  if (part === "systems") return `<div class="dl-systems-list" id="dl-systems">\n${renderSystems(edition, releases)}\n</div>`;
  const first = renderFirstStart(edition, releases);
  return `<section class="dl-install" id="first-start" aria-labelledby="first-start-head"${first ? "" : " hidden"}>\n${first}\n</section>`;
}

export function renderDoc(html: string, facts: BuildFacts): string {
  const m = /<body[^>]*\sdata-doc="([a-z-]+(?:\/[a-z-]+)*)"/.exec(html);
  if (!m) return html;
  const doc = m[1];
  if (!BUILT_DOCS.some((d) => d.id === doc)) throw new Error(`legal-pages: unknown document ${doc}`);
  const v = values(facts);
  let out = html.replace(/<!--rc:if ([a-zA-Z]+)-->([\s\S]*?)(?:<!--rc:else-->([\s\S]*?))?<!--rc:end-->/g, (_all, flag: string, yes: string, no?: string) => {
    if (!(flag in v.flags)) throw new Error(`legal-pages: unknown flag ${flag}`);
    return v.flags[flag] ? yes : no ?? "";
  });
  out = out
    .replace("<!--rc:head-->", head(doc, html))
    .replace("<!--rc:top-->", top(doc))
    .replace("<!--rc:download-->", () => downloadPart(doc, facts, "release"))
    .replace("<!--rc:systems-->", () => downloadPart(doc, facts, "systems"))
    .replace("<!--rc:os-icons-->", () => downloadPart(doc, facts, "icons"))
    .replace("<!--rc:firststart-->", () => downloadPart(doc, facts, "first"))
    .replace("<!--rc:draft-->", draft(doc))
    .replace("<!--rc:foot-->", foot(doc, v))
    .replace(/\{\{([a-zA-Z]+)(?::([^}]+))?\}\}/g, (_all, key: string, mode?: string) => token(v, key, mode));
  const left = /\{\{|<!--rc:/.exec(out);
  if (left) throw new Error(`legal-pages: unfilled template in ${doc}: ${out.slice(left.index, left.index + 60)}`);
  return out;
}

// the documents as Rollup inputs (beside the play page's index.html)
export function docInputs(): Record<string, string> {
  return Object.fromEntries(BUILT_DOCS.map((d) => [d.id, resolve(PAGE_ROOT, d.id, "index.html")]));
}

export function legalPages(): Plugin {
  const facts = buildFacts();
  return {
    name: "retrocycles-legal-pages",
    async buildStart() {
      [facts.stars, facts.desktop] = await Promise.all([repoStars(), desktopReleases()]);
      this.info("repository stars " + (facts.stars ?? "(unknown)"));
    },
    transformIndexHtml: {
      order: "pre",
      handler: (html) => renderDoc(html, facts)
    },
    configureServer(server) {
      server.middlewares.use((req, res, next) => {
        const path = (req.url || "").split("?")[0].replace(/^\//, "");
        const file = LICENSE_FILES[path];
        if (!file) return next();
        res.setHeader("Content-Type", "text/plain; charset=utf-8");
        res.end(readFileSync(file));
      });
    },
    generateBundle() {
      for (const [fileName, file] of Object.entries(LICENSE_FILES)) {
        this.emitFile({ type: "asset", fileName, source: readFileSync(file) });
      }
    }
  };
}
