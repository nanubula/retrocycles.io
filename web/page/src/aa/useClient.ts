// One React hook around the wasm client: loads it once, mirrors the API's
// `state` object and the `scene`, `error`, `menuOpen`, `chatOpen` (+ its prefill), `consoleOpen`, `round` and `players` events into React
// state (and `authRequest`, until it is answered), toggles fullscreen on the `fullscreen` event, and polls the audio state. Everything the page knows about the client
// comes through here.
import { startTransition, useEffect, useRef, useState } from "react";
import { attachLog } from "../chat/log";
import { loadClient } from "./loader";
import { recordPrint, watchClient } from "../bugs/watch";
import { ARENA_TEST, installArenaTest, installCompetitiveArena } from "../arenaTest";
import { applyClassicLook } from "../settings/classicLook";
import { applyFrameRate, followInterfaceHud } from "../settings/hudStyle";
import { toggleFullscreen } from "../fullscreen";
import { NO_LINEUP, readLineup, type Lineup } from "../lineup";
import { isDesktop, partIsPage } from "./host/interface";
import type { Aa, AaAuthRequestEvent, AaChatOpenEvent, AaErrorEvent, AaPlayer, AaRoundEvent, AaSceneEvent, AaState, AudioState } from "./types";

export type LoadPhase = "loading" | "ready" | "failed";

// The desktop client's COMPETITIVE tier, which the Classic package starts in: the game's own look, no stadium around the
// arena. The site's stadium game (arenaTest.ts) would add its bowl and floodlights, about 14 draws a frame, and change the rim, the floor
// and the sky of every game while a session runs.
function competitiveDesktop(aa: Aa): boolean {
  return isDesktop() && aa.getConfig("BROWSER_QUALITY")?.value === "5";
}

export interface ClientView {
  aa: Aa | null;
  phase: LoadPhase;
  loadFraction: number | null;
  loadError: string;
  // the last `state` event (API.md "The state object"); null before `ready`
  state: AaState | null;
  // the last `scene` event: {state, transitioning}
  scene: AaSceneEvent | null;
  // the last `error` event's text and a counter so the same text can repeat
  error: { text: string; n: number } | null;
  // menuOpen events (the game's INGAME_MENU key), counted so each press toggles
  menuPresses: number;
  // the last menuOpen's way back: the desktop client opens this menu again on the lane the player left it by (a step
  // back out of Settings, host_menu_back); null for a press of the key
  menuBack: { act: string; id: number } | null;
  // the desktop client's own Esc menu chose a lane that is the page's (the `menuAct` event); a new object each time
  menuAct: { act: string; id: number | null } | null;
  // chatOpen events (the game's CHAT key, or a template instant chat), counted so each
  // press opens the chat line again, with the prefill of the last one; the first one in an
  // official room also shows the code of conduct
  chatPresses: number;
  chatPrefill: string;
  // the last chatOpen was a handover of the desktop client's own line (AaChatOpenEvent.handover)
  chatHandover: boolean;
  // consoleOpen events (the game's CONSOLE_INPUT key, ` by default), counted: each press
  // opens the chat panel on its Console view
  consolePresses: number;
  // the score table shown (the `scores` event: the game's SCORE key, a round's end, a new round);
  // the page draws it (setPageScores). The count says each show apart
  scores: { shown: boolean; n: number };
  // the `round` events of this page load, counted: the page's one definition of a round
  // (rounds started while playing, a round's end for the XP line; API.md "Events")
  rounds: { started: number; ended: number };
  // the `players` event: who is in the game now (the in-game menu's list)
  players: AaPlayer[];
  // the `lineup` event: the next round's lineup of a room with LINEUP 1 (lineup.ts); NO_LINEUP elsewhere
  lineup: Lineup;
  // the server's password request while it waits for auth()/authCancel(): a /login in the
  // chat or the Console, or a server that asks on its own (AuthPrompt.tsx)
  auth: AaAuthRequestEvent | null;
  audio: AudioState;
}

const INITIAL_STATE: AaState = {
  state: "idle",
  reason: "",
  resource: null,
  url: "",
  ice: null,
  netstate: 0,
  ping: null,
  gametime: null,
  fps: null,
  synced: false,
  authPending: false,
  sceneState: 0,
  sceneTransitioning: false,
  players: []
};


// how often the players' pings alone are news
const PINGS_MS = 3000;

export function useClient(canvas: HTMLCanvasElement | null): ClientView {
  const [view, setView] = useState<ClientView>({
    aa: null,
    phase: "loading",
    loadFraction: null,
    loadError: "",
    state: null,
    scene: null,
    error: null,
    menuPresses: 0,
    menuBack: null,
    menuAct: null,
    scores: { shown: false, n: 0 },
    chatPresses: 0,
    chatPrefill: "",
    chatHandover: false,
    consolePresses: 0,
    rounds: { started: 0, ended: 0 },
    players: [],
    lineup: NO_LINEUP,
    auth: null,
    audio: "none"
  });
  const started = useRef(false);

  useEffect(() => {
    if (!canvas || started.current) return;
    started.current = true;
    let unsubscribe: Array<() => void> = [];
    let playersKey = "";
    let playersAt = 0;
    let audioTimer = 0;

    loadClient(canvas, {
      onProgress: (fraction) => setView((v) => ({ ...v, loadFraction: fraction })),
      // the flight recorder of a bug report (bugs/watch.ts): memory only
      onLog: recordPrint,
      // the Console view's log hears the game from its first line (chat/log.ts)
      onPrepared: attachLog
    })
      .then((aa) => {
        const first = safeState(aa) || INITIAL_STATE;
        setView((v) => ({ ...v, aa, phase: "ready", loadFraction: 1, state: first, audio: aa.getAudioState() }));
        unsubscribe = [
          // the flight recorder: the client's lines, state, frame rate and ping, the keys
          watchClient(aa),
          // games in the stadium arena (arenaTest.ts): first, so its state handler runs before the page reacts
          ...(ARENA_TEST ? [competitiveDesktop(aa) ? installCompetitiveArena(aa) : installArenaTest(aa)] : []),
          // a request ends with its answer or with the session (state.authPending goes false)
          aa.on("state", (s: AaState) => setView((v) => ({ ...v, state: s, auth: s.authPending ? v.auth : null }))),
          aa.on("authRequest", (e: AaAuthRequestEvent) => setView((v) => ({ ...v, auth: e }))),
          aa.on("scene", (e: AaSceneEvent) => setView((v) => ({ ...v, scene: e }))),
          aa.on("error", (e: AaErrorEvent) =>
            setView((v) => ({ ...v, error: { text: e.text, n: (v.error ? v.error.n : 0) + 1 } }))
          ),
          aa.on("menuOpen", (e: { back?: string; id?: number }) =>
            setView((v) => ({
              ...v,
              menuPresses: v.menuPresses + 1,
              menuBack: typeof e?.back === "string" && e.back ? { act: e.back, id: typeof e.id === "number" ? e.id : 0 } : null
            }))
          ),
          aa.on("menuAct", (e: { act?: string; id?: number }) =>
            setView((v) => ({ ...v, menuAct: { act: String(e?.act ?? ""), id: typeof e?.id === "number" ? e.id : null } }))
          ),
          aa.on("consoleOpen", () => setView((v) => ({ ...v, consolePresses: v.consolePresses + 1 }))),
          aa.on("scores", (e: { show?: boolean }) => setView((v) => ({ ...v, scores: { shown: !!e?.show, n: v.scores.n + 1 } }))),
          aa.on("chatOpen", (e: AaChatOpenEvent) =>
            setView((v) => ({
              ...v,
              chatPresses: v.chatPresses + 1,
              chatPrefill: e && typeof e.prefill === "string" ? e.prefill : "",
              chatHandover: !!e?.handover
            }))
          ),
          // the game's TOGGLE_FULLSCREEN key (p by default): toggled here, at once, while the
          // key press's user activation still allows it (not through React state)
          aa.on("fullscreen", toggleFullscreen),
          aa.on("players", (e: { players: AaPlayer[] }) => {
            const list = Array.isArray(e.players) ? e.players : [];
            // in a network game the pings alone change about twice a second: not worth a render of the page each time
            const key = JSON.stringify(list, (k, value) => (k === "ping" ? undefined : value));
            const at = performance.now();
            if (key === playersKey && at - playersAt < PINGS_MS) return;
            playersKey = key;
            playersAt = at;
            // not urgent: React works on it between the game's frames
            startTransition(() => setView((v) => ({ ...v, players: list })));
          }),
          aa.on("lineup", (e: unknown) => {
            const l = readLineup(e);
            if (l) setView((v) => ({ ...v, lineup: l }));
          }),
          aa.on("round", (e: AaRoundEvent) =>
            setView((v) => ({
              ...v,
              rounds:
                e.state === "started"
                  ? { ...v.rounds, started: v.rounds.started + 1 }
                  : e.state === "ended"
                    ? { ...v.rounds, ended: v.rounds.ended + 1 }
                    : v.rounds
            }))
          )
        ];
        // the page draws the score table (Scoreboard.tsx); a bundle without the call keeps the game's
        aa.setPageScores?.(true);
        // the desktop client's HUD part decides the HUD style, both ways
        followInterfaceHud(aa);
        // the CLASSIC look again (settings/classicLook.ts): some of its values are not saved
        applyClassicLook(aa);
        // the frame rate counter off unless the player turned it on (an older autoexec.cfg turns it on every start)
        // the desktop client's classic HUD shows the counter as the player set it, as the stock game does
        if (partIsPage(aa, "hud")) applyFrameRate(aa);
        // a closed or reloaded tab leaves its room now: disconnect() sends the logout at once, so the
        // server frees the slot and the login instead of keeping both until the connection times out
        const leave = () => {
          const s = safeState(aa);
          if (s && s.netstate !== 0) aa.disconnect();
        };
        window.addEventListener("pagehide", leave);
        unsubscribe.push(() => window.removeEventListener("pagehide", leave));
        // the audio device is created suspended until a user gesture (API.md unlockAudio)
        audioTimer = window.setInterval(() => {
          const audio = aa.getAudioState();
          setView((v) => (v.audio === audio ? v : { ...v, audio }));
        }, 1000);
      })
      .catch((err: Error) => {
        setView((v) => ({ ...v, phase: "failed", loadError: err.message }));
      });

    return () => {
      unsubscribe.forEach((off) => off());
      if (audioTimer) window.clearInterval(audioTimer);
    };
  }, [canvas]);

  return view;
}

function safeState(aa: Aa): AaState | null {
  try {
    return aa.getState();
  } catch {
    return null;
  }
}
