// Wires the settings profiles (profiles.ts) and My controls (controls.ts) to the page: made once the game is
// ready, before the account sync starts (App calls this first), and the game's `control` event (a key bound to
// CONTROL_n, API.md) runs the control. Only App and the hooks talk to aa.
import { useEffect, useRef, useSyncExternalStore } from "react";
import type { Aa } from "../aa/types";
import { noteSettingsChanged } from "./changed";
import { controls, createControls, onControlsSet, setControls, type Controls } from "./controls";
import { PAGE_SETTINGS } from "./pageSettings";
import { createProfiles, MAIN, onProfilesSet, profiles, setProfiles, type Profiles } from "./profiles";
import type { SettingsStore } from "./store";

function load(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function save(key: string, value: string | null) {
  try {
    if (value === null) localStorage.removeItem(key);
    else localStorage.setItem(key, value);
  } catch {
    // blocked storage: kept for this page load
  }
}

export function useMyControls(aa: Aa | null, ready: boolean, store: SettingsStore): void {
  const storeRef = useRef(store);
  storeRef.current = store;

  useEffect(() => {
    if (!aa || !ready) return;
    const value = (name: string): string | null => {
      const page = PAGE_SETTINGS[name];
      if (page) return page.get();
      const item = storeRef.current.get(name);
      return item.known ? item.value : null;
    };
    // profiles need the game's holds that end in any order (aa_hold_version 2): an older game (a desktop client from
    // before) has My controls but no profiles, and no profile steps
    const withProfiles = (aa.holdVersion?.() ?? 0) >= 2;
    const p = withProfiles
      ? createProfiles({
          value,
          saved: (name) => aa.getConfig(name)?.saved ?? null,
          setEngine: (set, hold, restore) => storeRef.current.setHeld(set, hold, restore),
          restoreAll: () => storeRef.current.restoreHolds(),
          setPage: (key, v) => PAGE_SETTINGS[key]?.set(v),
          load,
          save,
          changed: () => {
            storeRef.current.touch();
            noteSettingsChanged();
          }
        })
      : null;
    const c = createControls({
      value,
      set(name, v) {
        const page = PAGE_SETTINGS[name];
        if (page) {
          p?.route(name, v);
          page.set(v);
        } else storeRef.current.set(name, v);
      },
      console: (line) => storeRef.current.console(line),
      profile: () => p?.activeId() ?? MAIN,
      useProfile: (id) => {
        if (p && (id === MAIN || p.list().some((x) => x.id === id))) p.use(id);
      },
      load,
      save,
      changed: () => {
        storeRef.current.touch();
        noteSettingsChanged();
      }
    });
    setProfiles(p);
    setControls(c);
    p?.init();
    const off = aa.on("control", (e: { n?: number }) => {
      const n = Number(e?.n);
      if (Number.isInteger(n)) c.press(n);
    });
    return () => {
      off();
      setControls(null);
      setProfiles(null);
    };
  }, [aa, ready]);
}

// the profiles and the controls for a component: re-renders on every change
export function useProfiles(): Profiles | null {
  useSyncExternalStore(
    (fn) => {
      const a = onProfilesSet(fn);
      let b = profiles()?.subscribe(fn);
      const c = onProfilesSet(() => {
        b?.();
        b = profiles()?.subscribe(fn);
      });
      return () => {
        a();
        b?.();
        c();
      };
    },
    () => (profiles()?.version() ?? -1) + ":" + (profiles() ? 1 : 0),
    () => "-1"
  );
  return profiles();
}

export function useControls(): Controls | null {
  useSyncExternalStore(
    (fn) => {
      const a = onControlsSet(fn);
      let b = controls()?.subscribe(fn);
      const c = onControlsSet(() => {
        b?.();
        b = controls()?.subscribe(fn);
      });
      return () => {
        a();
        b?.();
        c();
      };
    },
    () => (controls()?.version() ?? -1) + ":" + (controls() ? 1 : 0),
    () => "-1"
  );
  return controls();
}
