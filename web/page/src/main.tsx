import "./desktopRoute";
import { createRoot } from "react-dom/client";
import { App } from "./App";
import { Tips } from "./components/Tips";
import { startAnalytics, watchErrors } from "./platform/analytics";
import { startGoogleTag } from "./googleTag";
import { isClipViewer, isDesktop } from "./aa/host/interface";
import { ClipViewerApp } from "./ClipViewerApp";
import "./styles/page.css";
import "./styles/shell.css";
import "./styles/first-minute.css";
import "./styles/lineup.css";
import "./styles/chat.css";
import "./styles/profile.css";
import "./styles/dock.css";
import "./styles/news.css";
import "./styles/settings.css";
import "./styles/servers.css";
import "./styles/hud.css";
import "./styles/boards.css";
import "./styles/recent.css";
import "./styles/replays.css";
import "./styles/tournaments.css";
import "./styles/history.css";
import "./styles/fort4all.css";
import "./styles/solo.css";
import "./styles/replay.css";
import "./styles/training.css";
import "./styles/embed.css";
import "./styles/tips.css";
import "./styles/viewer.css";
import { CLIP_EMBED, DISCORD, EMBED, dropCampaignCodes, frameAllowed, framed } from "./links";
import { startScrollHide } from "./fullscreen";
import { discordSdk } from "./discord";
import { keepIsolation } from "./isolation";
import { initLang } from "./i18n";
import { wantedTitle } from "./alerts";
import { keepCopy, keepFind } from "./keyboard";

// the rc_out cookie per tab (isolation.ts): a tab served unisolated by another tab's cookie
// loads once more, and nothing starts meanwhile
if (!frameAllowed({ framed: framed(), embed: EMBED, discord: DISCORD, host: location.hostname })) {
  console.warn("page: in a frame of another site: not started");
} else if (!keepIsolation()) start();

function start() {
  // in a social post's frame: one PLAY over the scene (links.ts, components/Embed.tsx)
  if (EMBED) document.body.classList.add("is-embed");
  // the clip card's player: the clip alone, no PLAY (components/ClipEmbed.tsx)
  if (CLIP_EMBED) document.body.classList.add("is-clip-embed");


  // a Discord Activity (src/discord.ts): the handshake with Discord at once; the page reaches
  // under a phone's notch and keeps clear of it with Discord's safe-area insets (the CSS's
  // var(--discord-safe-area-inset-*, env(...)))
  if (DISCORD) {
    document.body.classList.add("is-discord");
    document.querySelector('meta[name="viewport"]')?.setAttribute("content", "width=device-width, initial-scale=1, viewport-fit=cover");
    void discordSdk();
  }

  // the tab keeps the page's title: the client names its window "Armagetron Advanced"
  // (SDL_WM_SetCaption -> document.title, web/wasm/sdl_shim.cpp) once it starts
  keepTitle();

  // iPhone Safari: room to scroll, so its bars can fold away (fullscreen.ts)
  startScrollHide();

  // the desktop client's clip viewer: a second copy of the game over the running one, the
  // Replays page alone; no analytics (the game's page counts the player), no Google tag
  if (isClipViewer()) {
    document.documentElement.classList.add("is-desktop");
    document.body.classList.add("is-servers", "is-clip-viewer");
    document.getElementById("shell")?.classList.add("is-app");
    void initLang().then(() => createRoot(document.getElementById("root")!).render(<ClipViewerApp />));
    return;
  }

  // the page_view goes first (queued until the platform says whether analytics are on)
  startAnalytics();
  // what breaks (client_error): a lost WebGL context, an uncaught error of the page's own scripts
  watchErrors(document.getElementById("canvas") as HTMLCanvasElement | null);
  // Google Analytics, when the platform names a tag (consent first where the law wants it)
  // the desktop client: no Google tag; its look starts here
  if (isDesktop()) document.documentElement.classList.add("is-desktop");
  else startGoogleTag();
  // both have read the link's codes (?c=, ?ref=, utm_): off the address, so it reads as the site's own
  // and a copied or bookmarked link does not count the campaign again
  dropCampaignCodes();

  // index.html's two handlers live here: the Content-Security-Policy allows no inline script
  // (web/deploy). The canvas has no context menu; the poster fades in once loaded (it may have
  // loaded already, before this module ran)
  document.getElementById("canvas")?.addEventListener("contextmenu", (e) => e.preventDefault());
  // selected text copies with Ctrl+C, which the client takes otherwise (keyboard.ts)
  keepCopy(document.getElementById("canvas"));
  // outside a game, Ctrl+F / Ctrl+G / F3 find in the page, which the client takes otherwise (keyboard.ts)
  keepFind();
  const posterImage = document.querySelector<HTMLImageElement>("#poster img");
  if (posterImage) {
    const show = () => posterImage.parentElement?.classList.add("is-shown");
    if (posterImage.complete && posterImage.naturalWidth > 0) show();
    else posterImage.addEventListener("load", show, { once: true });
  }

  // index.html's page in words stays out of sight while the app starts (src/styles/shell.css), so
  // a slow load never shows it and then swaps it for the home screen; back if the start fails
  const shell = document.getElementById("shell");
  shell?.classList.add("is-app");

  // no StrictMode: its double-invoked effects would load the wasm runtime twice. The player's
  // language first (i18n/index.ts: English at once, another its own small chunk)
  void initLang()
    .then(() => createRoot(document.getElementById("root")!).render(
      <>
        <App />
        <Tips />
      </>
    ))
    .catch(() => shell?.classList.remove("is-app"));
}

// index.html's <title> back whenever something else writes one
// (the page's own changes, an opponent's arrival flashing it, go through wantedTitle(): alerts.ts)
function keepTitle() {
  const restore = () => {
    const title = wantedTitle();
    if (document.title !== title) document.title = title;
  };
  new MutationObserver(restore).observe(document.head, { subtree: true, childList: true, characterData: true });
}
