// Wires the account sync (configSync.ts) to the page: runs for a signed-in, registered player once
// the game is ready; a guest or a signed-out player makes no config call at all. Only App and the
// hooks talk to aa; the calls themselves are in platform/client.ts.
import { useEffect, useRef } from "react";
import type { Aa } from "../aa/types";
import { isDesktop } from "../aa/host/interface";
import { withHeldHudValues, withPlayerHudValues } from "../compact";
import { getMyConfig, putMyConfig } from "../platform/client";
import { LANGS, setLang, useLang } from "../i18n";
import type { Lang } from "../i18n";
import { onSettingsChanged } from "./changed";
import { createConfigSync } from "./configSync";
import type { ConfigSync } from "./configSync";
import { applyFrameRate, noteFrameRateSetting, setAliveCount, setClassicKillFeed, setHudStyle, setKillFeed, setRubberGlow, useHudStyle } from "./hudStyle";
import type { SettingsStore } from "./store";
import { SYNC_STATE_KEY } from "./sync";
import { controls, CONTROLS_KEY } from "./controls";
import { PAGE_SETTINGS } from "./pageSettings";
import { profiles, PROFILES_KEY } from "./profiles";

// the desktop client keeps its own HUD style: it is INTERFACE_HUD there (hudStyle.ts followInterfaceHud), a part of the
// interface as INTERFACE_CHAT and INTERFACE_SCORES are, which stay on the device; the Classic package starts with the
// classic one. The account's value is kept here as it came ("" for none) and goes back unchanged, so the browser keeps its
// choice; before the first one came, this device's own, as a page before this one sent it
const HUD_KEY = "rc.hudStyle";
const ACCOUNT_HUD_KEY = "rc.accountHudStyle";
// IMPORT_KEEP_ON_SYNC (src/tron/gSettingsImport.cpp): old settings were imported on this device
const IMPORT_KEEP = "IMPORT_KEEP_ON_SYNC";
// the account that import belongs to (configSync.ts importUser)
const IMPORT_USER_KEY = "rc.importKeepUser";

function readLocal(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function writeLocal(key: string, value: string | null) {
  try {
    if (value === null) localStorage.removeItem(key);
    else localStorage.setItem(key, value);
  } catch {
    // blocked storage: as not kept
  }
}

function accountHud(own: string | null): string | null {
  try {
    const kept = localStorage.getItem(ACCOUNT_HUD_KEY);
    return kept === null ? own : kept || null;
  } catch {
    return own;
  }
}

function setAccountHud(value: string | null) {
  try {
    localStorage.setItem(ACCOUNT_HUD_KEY, value ?? "");
  } catch {
    // blocked storage: read again from the account next time
  }
}

export interface ConfigSyncUser {
  id: string;
  isGuest: boolean;
}

export function useConfigSync(aa: Aa | null, ready: boolean, apiUrl: string | null, user: ConfigSyncUser | null, store: SettingsStore): void {
  const storeRef = useRef(store);
  storeRef.current = store;
  const sync = useRef<ConfigSync | null>(null);
  const hud = useHudStyle();
  const lang = useLang();
  const userId = user && !user.isGuest ? user.id : null;

  useEffect(() => {
    if (!aa || !ready || !apiUrl || !userId) return;
    const s = createConfigSync({
      userId,
      get: () => getMyConfig(apiUrl),
      put: (text, version, keepalive) => putMyConfig(apiUrl, text, version, keepalive),
      exportConfig: () => withPlayerHudValues(aa.exportConfig()),
      // a settings profile that is on (profiles.ts) steps aside: the account's are MAIN's values
      importConfig: (text) => {
        const run = () => aa.importConfig(withHeldHudValues(text));
        return profiles()?.around(run) ?? run();
      },
      readPage(key) {
        if (key === HUD_KEY && isDesktop()) return accountHud(storeRef.current.page(key));
        // the profiles and the controls keep their own storage; a page setting a profile sets goes as MAIN's
        if (key === PROFILES_KEY || key === CONTROLS_KEY) return readLocal(key);
        const main = profiles()?.mainValue(key);
        if (main !== undefined && PAGE_SETTINGS[key]) return PAGE_SETTINGS[key].stored(main);
        return storeRef.current.page(key);
      },
      writePage(key, value) {
        if (key === PROFILES_KEY || key === CONTROLS_KEY) {
          writeLocal(key, value);
          if (key === PROFILES_KEY) profiles()?.reload();
          else controls()?.reload();
          return;
        }
        // a page setting a profile sets: MAIN's value changes under it
        const p = profiles();
        if (p && PAGE_SETTINGS[key] && p.sets(key)) {
          p.around(() => this.writePage(key, value));
          return;
        }
        // the page's own setters, so what is on screen follows at once
        if (key === HUD_KEY && isDesktop()) setAccountHud(value);
        else if (key === HUD_KEY) setHudStyle(value === "classic" ? "classic" : "modern");
        else if (key === "rc.showFps") {
          noteFrameRateSetting("SHOW_FPS", value === "1" ? "1" : "0");
          applyFrameRate(aa, value === "1");
        } else if (key === "rc.lang" && value) {
          if (LANGS.some((l) => l.id === value)) void setLang(value as Lang);
        } else if (key === "rc.rubberGlow") setRubberGlow(value !== "off");
        else if (key === "rc.aliveCount") setAliveCount(value === "1");
        else if (key === "rc.killFeed") setKillFeed(value !== "off");
        else if (key === "rc.killFeedClassic") setClassicKillFeed(value === "1");
        else storeRef.current.setPage(key, value);
      },
      // the desktop client: the account's HUD style is kept as it came at the first read, also when it is this device's
      accountPage(page) {
        if (isDesktop() && HUD_KEY in page) setAccountHud(page[HUD_KEY]);
      },
      applied: () => storeRef.current.touch(),
      keepLocal: () => aa.getConfig(IMPORT_KEEP)?.value === "1",
      keptLocal() {
        aa.setConfig(IMPORT_KEEP, "0");
        aa.saveConfig();
      },
      importUser: () => readLocal(IMPORT_USER_KEY),
      setImportUser: (id) => writeLocal(IMPORT_USER_KEY, id),
      loadState: () => {
        try {
          return localStorage.getItem(SYNC_STATE_KEY);
        } catch {
          return null;
        }
      },
      saveState: (text) => {
        try {
          localStorage.setItem(SYNC_STATE_KEY, text);
        } catch {
          // blocked storage: synced again next time
        }
      },
      setTimer: (fn, ms) => window.setTimeout(fn, ms),
      clearTimer: (id) => window.clearTimeout(id),
      log: (line) => console.info(line)
    });
    sync.current = s;
    const off = onSettingsChanged(() => s.changed());
    const leave = () => void s.flush(true);
    window.addEventListener("pagehide", leave);
    void s.start();
    return () => {
      off();
      window.removeEventListener("pagehide", leave);
      s.stop();
      sync.current = null;
    };
  }, [aa, ready, apiUrl, userId]);

  // the HUD style and the language change without the store (Settings sets them itself)
  useEffect(() => {
    sync.current?.changed();
  }, [hud, lang]);
}
