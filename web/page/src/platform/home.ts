// What plays behind the home menu: GET /v1/home, asked once the home screen has drawn, then every ten
// minutes; the last good answer is kept for the next start (homeModel.ts), so a list can start before the platform
// answers. Without the platform (community mode) the scene plays. The dev server takes `?home=<url>` in place of the
// platform's address (a test's own answer; never in a build).
import { useEffect, useState } from "react";
import { getHome } from "./client";
import { platformState, subscribePlatform } from "./session";
import { SCENE, chooseBackground, parseHome, readStored, writeStored, type HomeBackground, type KeyStore } from "./homeModel";

export type { HomeBackground, HomeSegment, SegmentsBackground } from "./homeModel";

const ASK_AGAIN_MS = 10 * 60 * 1000;
const now = () => Date.now() / 1000;

function storage(): KeyStore | null {
  try {
    return localStorage;
  } catch {
    return null;
  }
}

function devOverride(): string | null {
  if (!import.meta.env.DEV) return null;
  return new URLSearchParams(location.search).get("home");
}

// the platform's answer: the background, or "failed" (no answer, or no platform to ask)
async function ask(): Promise<HomeBackground | "failed"> {
  const override = devOverride();
  try {
    if (override) {
      const r = await fetch(override, { cache: "no-store" });
      return r.ok ? parseHome(await r.json()) : "failed";
    }
    const p = await settled();
    if (p.mode !== "platform") return "failed";
    return parseHome(await getHome(p.apiUrl));
  } catch {
    return "failed";
  }
}

// the platform's state once it is known (community or platform)
function settled(): Promise<ReturnType<typeof platformState>> {
  return new Promise((resolve) => {
    const p = platformState();
    if (p.mode !== "loading") return resolve(p);
    const off = subscribePlatform(() => {
      const q = platformState();
      if (q.mode === "loading") return;
      off();
      resolve(q);
    });
  });
}

// the background behind the home menu; `drawn`: the home screen is on screen (the first ask waits for it)
export function useHomeBackground(drawn: boolean): HomeBackground {
  const [stored] = useState(() => readStored(storage(), now()));
  const [fresh, setFresh] = useState<HomeBackground | "failed" | null>(null);
  const [, setTick] = useState(0);
  useEffect(() => {
    if (!drawn) return;
    let live = true;
    const once = () =>
      void ask().then((bg) => {
        if (!live) return;
        if (bg !== "failed") writeStored(storage(), bg);
        setFresh((was) => (bg === "failed" && was && was !== "failed" ? was : bg));
      });
    // after the first paint of the home screen
    const first = window.setTimeout(once, 0);
    const again = window.setInterval(once, ASK_AGAIN_MS);
    // an answer's `until` passes while the page is open
    const tick = window.setInterval(() => setTick((n) => n + 1), 60 * 1000);
    return () => {
      live = false;
      window.clearTimeout(first);
      window.clearInterval(again);
      window.clearInterval(tick);
    };
  }, [drawn]);
  return drawn ? chooseBackground(stored, fresh, now()) : SCENE;
}
