// The pure part of desktopLinks.ts (tests/desktopLinks.test.ts)

// the site's paths the desktop page opens as the page itself (src/tron/gDesktopLink.c has the same routes)
export const DESKTOP_ROUTE = /^\/(?:clip\/[\w-]{8,64}|replay\/[\w-]{32}|pickup\/\d{1,18}|tournaments(?:\/teams?)?(?:\/[\w-]{1,64})?)$/;

// the desktop page's path for a pasted text that is one of the site's links (any of its pages, /2/ too), else null
export function deepLinkOf(text: string, siteUrl: string): string | null {
  let url: URL;
  try {
    url = new URL(text.trim());
  } catch {
    return null;
  }
  const site = (() => {
    try {
      return new URL(siteUrl).host;
    } catch {
      return "";
    }
  })();
  if (!/^https?:$/.test(url.protocol) || (url.host !== site && url.host !== "retrocycles.io" && url.host !== "www.retrocycles.io")) return null;
  const m = /\/(clip\/[\w-]{8,64}|replay\/[\w-]{32}|pickup\/\d{1,18})\/?$/.exec(url.pathname);
  return m ? "/" + m[1] : null;
}
