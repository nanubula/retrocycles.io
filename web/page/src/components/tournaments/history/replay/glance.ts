// The viewer's glance in a replay (pure, no page imports, so the tests run it): the player's own glance keys
// (GLANCE_* of player 1, the same as in a game) look to the side or back while the camera is on a cycle
// (replayGlance, web/wasm/API.md). The replay's own keys come first: a glance key that is also one of them does
// what the replay key does, so the transport and the cameras always work as the keys list says.
import type { AaBinding, GlanceWay } from "../../../../aa/types";

const ACTION_WAY: Record<string, GlanceWay> = {
  GLANCE_LEFT: "left",
  GLANCE_RIGHT: "right",
  GLANCE_BACK: "back",
  GLANCE_FORWARD: "forward"
};
const WAY_ORDER: GlanceWay[] = ["left", "right", "back", "forward"];

// the keys (KeyboardEvent.key, letters in lower case) the replay viewer takes itself (Replay.tsx key()); F only where
// the viewer has its full screen button (not the desktop client)
const REPLAY_KEYS = new Set([" ", "k", "ArrowLeft", "ArrowRight", "[", "]", ",", ".", "-", "=", "+", "Home", "End", "1", "2", "3", "4", "5", "6", "7", "o", "z", "x", "v", "h", "c", "b", "?", "/", "Escape"]);

export function replayTakes(key: string, desktop: boolean): boolean {
  const k = key.length === 1 ? key.toLowerCase() : key;
  return REPLAY_KEYS.has(k) || (!desktop && k === "f");
}

// the key a KeyboardEvent.code gives on a US layout (null: none the replay viewer reads)
const CODE_KEYS: Record<string, string> = {
  Space: " ",
  BracketLeft: "[",
  BracketRight: "]",
  Comma: ",",
  Period: ".",
  Minus: "-",
  Equal: "=",
  Slash: "/",
  NumpadAdd: "+",
  NumpadSubtract: "-",
  NumpadDivide: "/",
  NumpadDecimal: ".",
  Escape: "Escape",
  Home: "Home",
  End: "End",
  ArrowLeft: "ArrowLeft",
  ArrowRight: "ArrowRight"
};
export function keyOfCode(code: string): string | null {
  if (/^Key[A-Z]$/.test(code)) return code.slice(3).toLowerCase();
  if (/^(Digit|Numpad)\d$/.test(code)) return code.slice(-1);
  return CODE_KEYS[code] ?? null;
}

export interface GlanceKey {
  code: string;
  way: GlanceWay;
  binding: AaBinding;
}

// player 1's glance keys that glance in the replay (a key the replay takes does not), left, right, back, forward
export function glanceKeys(bindings: readonly AaBinding[], desktop: boolean): GlanceKey[] {
  const out: GlanceKey[] = [];
  for (const b of bindings) {
    const way = ACTION_WAY[b.action];
    if (!way || b.player !== 1 || !b.code) continue;
    const key = keyOfCode(b.code);
    if (key !== null && replayTakes(key, desktop)) continue;
    out.push({ code: b.code, way, binding: b });
  }
  return out.sort((a, b) => WAY_ORDER.indexOf(a.way) - WAY_ORDER.indexOf(b.way));
}

// the glance keys held down now (by their code), so each key up ends its own glance once
export class HeldGlances {
  private held = new Map<string, GlanceWay>();
  private send: (way: GlanceWay, down: boolean) => void;
  constructor(send: (way: GlanceWay, down: boolean) => void) {
    this.send = send;
  }
  // a key went down: true if it is a glance key (held already: a repeat, taken without a second press)
  // (keys: read only for a new press, so a repeat costs nothing)
  down(code: string, keys: () => readonly GlanceKey[]): boolean {
    if (this.held.has(code)) return true;
    const k = keys().find((x) => x.code === code);
    if (!k) return false;
    this.held.set(code, k.way);
    this.send(k.way, true);
    return true;
  }
  // a key went up: true if it ended a glance
  up(code: string): boolean {
    const way = this.held.get(code);
    if (way === undefined) return false;
    this.held.delete(code);
    this.send(way, false);
    return true;
  }
  // the window lost the focus, or the viewer closes: every held glance ends
  clear(): void {
    for (const code of [...this.held.keys()]) this.up(code);
  }
  get size(): number {
    return this.held.size;
  }
}
