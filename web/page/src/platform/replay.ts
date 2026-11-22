// The replay player as the page drives it: the client's
// replay calls behind one small interface. App owns the client: `began` tells it a
// replay holds the client now (its state machine leaves `replay` and the `disconnected` that
// replayClose() ends with to the viewer, and starts the attract scene again after it).
import type { Aa, ReplayFlyInput, ReplayState, ReplayViewSpec, RoundInfo } from "../aa/types";
import { STOCK_CAMERA } from "../settings/presets";

// the game's own graphics settings as the replay viewer's Graphics section uses them (App's settings store: saved
// with the player's settings, the same as the Settings sheet's); null for a value the client does not have
export interface GraphicsSettings {
  get(name: string): string | null;
  set(name: string, value: string): void;
  openAll?(): void; // the Settings sheet on its GRAPHICS tab
}

export interface ReplayEngine {
  load(bytes: ArrayBuffer): boolean; // the first round starts the replay; a later one is the next round
  play(): void;
  pause(): void;
  seek(t: number): void; // seconds from the round's start
  speed(x: number): void;
  step(seconds: number): void;
  state(): ReplayState | null;
  follow(playerId: number): boolean;
  camera(what: string): boolean; // "next", "prev", "mode", or a camera's name
  // the team names the arena shows (REPLAY_TEAMS, API.md "Replays"): the record's team name, the name
  // to show and its colour, side a first; [] shows none
  teams(list: ArenaTeam[]): void;
  // the names the cycles' name tags show (REPLAY_NAMES): the record's player name to the name to show;
  // {} shows the record's names
  names(map: Record<string, string>): void;
  // the replay's look in the game: the name labels over the cycles (their size in pixels of a 1080-line
  // picture; 0 the game's own labels; below 0 none), the broadcast explosion, no sparks and every cycle in the sound
  // mix (SOUND_SOURCES); put back at close()
  look(o: { namePx: number }): void;
  // each team's cycles in shades of its colour (REPLAY_SHADES): for records whose teammates share one colour;
  // replayState's players then carry their shade. Put back at close()
  shades(on: boolean): void;
  close(): void;
  onError(fn: (text: string) => void): () => void; // the client's refusals of a file (`replayLoad: ...`)
  // a round file's facts without playing it (its deaths, zones, scores); null: unreadable or an older client. A Promise
  // on the desktop client
  info(bytes: ArrayBuffer): RoundInfo | null | Promise<RoundInfo | null>;
  // the scripted cameras (orbit, chase, fly, pose); false: an older client, the game's cameras only
  view(spec: ReplayViewSpec): boolean;
  canView: boolean;
  fly(input: ReplayFlyInput): void;
  // the game's own HUD over the replay (SHOW_HUD), put back when the replay closes
  hud(on: boolean): void;
  // a clip's video being drawn: the High quality at full resolution, frames on the animation frame (no Auto
  // that steps down while the device is busy); false puts the player's settings back
  render?(on: boolean): void;
  // a clip's camera: the stock custom camera (settings/presets.ts STOCK_CAMERA), the same for every viewer,
  // instead of the player's own; false puts theirs back (close() and leaving the page too)
  stockCamera?(on: boolean): void;
}

export interface ArenaTeam {
  record: string; // the team's name in the record ("Team gold")
  name: string;
  colour?: string; // #rrggbb; none: the team's colour in the game
}

// REPLAY_TEAMS's value: "record=name[=#rrggbb]" entries split by ";" (the separators left out of the names)
export function arenaTeams(list: ArenaTeam[]): string {
  const clean = (s: string) => s.replace(/[;=]/g, " ").trim();
  return list
    .filter((t) => clean(t.record) && clean(t.name))
    .map((t) => clean(t.record) + "=" + clean(t.name) + (t.colour && /^#[0-9a-fA-F]{6}$/.test(t.colour) ? "=" + t.colour : ""))
    .join(";");
}

// REPLAY_NAMES's value: "record=name" entries split by ";" (the separators left out of the names)
export function playerNames(map: Record<string, string>): string {
  const clean = (s: string) => s.replace(/[;=]/g, " ").trim();
  return Object.entries(map)
    .filter(([record, name]) => clean(record) && clean(name) && clean(record) !== clean(name))
    .map(([record, name]) => clean(record) + "=" + clean(name))
    .join(";");
}

// a player's colour as the replay state gives it (the game's 0..15 a channel) in CSS
export function cycleColour(c: readonly number[]): string {
  const ch = (v: number) => Math.round(Math.max(0, Math.min(15, v)) * 17);
  return "rgb(" + ch(c[0] ?? 0) + "," + ch(c[1] ?? 0) + "," + ch(c[2] ?? 0) + ")";
}

// the cameras the viewer offers, in the game's order (API.md replayCamera)
export const CAMERAS = ["smart", "follow", "custom", "inside", "free", "server", "smartin"] as const;
export type CameraName = (typeof CAMERAS)[number];

// the client's player; null for a bundle built without it
export function aaReplayEngine(aa: Aa, hooks: { began(): void; idle?(): void }): ReplayEngine | null {
  if (!aa.replayLoad || !aa.replayState || !aa.replayClose) return null;
  // the game's own console lines over the play (the record's setting changes, "Creating grid...")
  // stay off while a replay plays: the viewer's chat panel has them (as in a game, App.tsx). Taken
  // and set by hud() once the replay runs, not at the first load: the attract scene is still the
  // backdrop then, its TEXT_OUT reads its own 0 and a value set during it is lost at its end
  let textOut: string | null = null;
  let hudWas: string | null = null;
  // the settings look() changed and their values before
  const lookWas = new Map<string, string>();
  const setLook = (name: string, value: string) => {
    const item = aa.getConfig(name);
    if (!item) return;
    if (!lookWas.has(name)) lookWas.set(name, item.value);
    if (item.value !== value) aa.setConfig(name, value);
  };
  // the settings render() pins and their values before
  const renderWas = new Map<string, string>();
  const RENDER: [string, string][] = [
    ["BROWSER_QUALITY", "3"],
    ["BROWSER_RENDER_SCALE", "1"],
    ["UNCAPPED_FPS", "0"]
  ];
  // the player's camera settings while stockCamera() holds the stock ones
  const cameraWas = new Map<string, string>();
  const ownCamera = () => {
    for (const [name, value] of cameraWas) aa.setConfig(name, value);
    cameraWas.clear();
  };
  // leaving the page: the player's own values back before anything saves them (look() and render() too)
  if (typeof window !== "undefined")
    window.addEventListener("pagehide", () => {
      ownCamera();
      for (const [name, value] of [...lookWas, ...renderWas]) aa.setConfig(name, value);
    });
  return {
    load(bytes) {
      const first = aa.replayState!() === null;
      if (first) hooks.began();
      return aa.replayLoad!(bytes);
    },
    play: () => aa.replayPlay?.(),
    pause: () => aa.replayPause?.(),
    seek: (t) => aa.replaySeek?.(t),
    speed: (x) => aa.replaySpeed?.(x),
    step: (s) => aa.replayStep?.(s),
    state: () => aa.replayState!(),
    follow: (id) => aa.replayFollow?.(id) ?? false,
    camera: (what) => aa.replayCamera?.(what) ?? false,
    teams(list) {
      if (aa.getConfig("REPLAY_TEAMS")) aa.setConfig("REPLAY_TEAMS", arenaTeams(list));
    },
    names(map) {
      if (aa.getConfig("REPLAY_NAMES")) aa.setConfig("REPLAY_NAMES", playerNames(map));
    },
    look({ namePx }) {
      // above 0: the viewer's labels at that size; 0: the game's own; below: none
      setLook("REPLAY_NAME_PX", String(namePx > 0 ? namePx : namePx === 0 ? 0 : -1));
      setLook("EXPLOSION_STYLE", "1");
      setLook("SPARKS", "0");
      // the mixer drops the quietest sounds while more than SOUND_SOURCES play (eSound.cpp fill_audio: a loudness
      // threshold that jumps up fast and comes down slowly). Far from the play (the opening wide view) every cycle is
      // equally quiet, so all of them went off and on together: the sound broke up, a third of it silence. A replay
      // mixes every cycle (32 is the stock value since; this keeps a player's lower one out of a replay)
      setLook("SOUND_SOURCES", "32");
    },
    shades(on) {
      setLook("REPLAY_SHADES", on ? "1" : "0");
    },
    close() {
      if (aa.replayState!() !== null) aa.replayClose!();
      else hooks.idle?.(); // nothing to close: no `disconnected` will come
      if (textOut !== null) aa.setConfig("TEXT_OUT", textOut);
      if (aa.getConfig("REPLAY_TEAMS")) aa.setConfig("REPLAY_TEAMS", "");
      if (aa.getConfig("REPLAY_NAMES")) aa.setConfig("REPLAY_NAMES", "");
      for (const [name, value] of lookWas) aa.setConfig(name, value);
      lookWas.clear();
      for (const [name, value] of renderWas) aa.setConfig(name, value);
      renderWas.clear();
      ownCamera();
      if (hudWas !== null) aa.setConfig("SHOW_HUD", hudWas);
      textOut = null;
      hudWas = null;
    },
    info(bytes) {
      if (!aa.replayInfo) return null;
      try {
        const info = aa.replayInfo(bytes);
        return info instanceof Promise ? info.catch(() => null) : info ?? null;
      } catch {
        return null;
      }
    },
    view: (spec) => aa.replayView?.(spec) ?? false,
    canView: typeof aa.replayView === "function",
    fly: (input) => aa.replayFly?.(input),
    stockCamera(on) {
      if (!on) return ownCamera();
      for (const [name, value] of Object.entries(STOCK_CAMERA)) {
        const item = aa.getConfig(name);
        if (!item) continue;
        if (!cameraWas.has(name)) cameraWas.set(name, item.value);
        if (item.value !== value) aa.setConfig(name, value);
      }
    },
    render(on) {
      if (on) {
        for (const [name, value] of RENDER) {
          const item = aa.getConfig(name);
          if (!item) continue;
          if (!renderWas.has(name)) renderWas.set(name, item.value);
          if (item.value !== value) aa.setConfig(name, value);
        }
      } else {
        for (const [name, value] of renderWas) aa.setConfig(name, value);
        renderWas.clear();
      }
    },
    hud(on) {
      if (aa.replayState!() === null) return;
      const text = aa.getConfig("TEXT_OUT");
      if (text && textOut === null) textOut = text.value;
      if (text && text.value !== "0") aa.setConfig("TEXT_OUT", "0");
      const item = aa.getConfig("SHOW_HUD");
      if (!item) return;
      if (hudWas === null) hudWas = item.value;
      aa.setConfig("SHOW_HUD", on ? hudWas : "0");
    },
    onError(fn) {
      return aa.on("error", ((e: { text?: string }) => {
        if (e && typeof e.text === "string" && e.text.startsWith("replayLoad")) fn(e.text);
      }) as never);
    }
  };
}
