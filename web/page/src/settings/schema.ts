// What the Settings sheet shows: seven tabs by task, each a few groups of
// rows, every row one game setting (or a page one) with the control that suits its value
//. Pure data: the sheet renders it, FIND searches it, COPY and the paste
// review sort a user.cfg line into its tab with it, and a row whose value is not `def` says
// CHANGED. `def` is the stock value a fresh browser has (the game's default, or what the
// browser's first-run config sets; web/wasm/browser_user.cfg).
// Every word here is a key of the catalogue (i18n/en/settings.ts), rendered with t() by the sheet:
// a label is "settings.row.<id>", a hint "settings.row.<id>.hint".
import { ARENA_TEST } from "../arenaTest";
import { num, t, type PlainKey } from "../i18n";

export type TabId = "player" | "controls" | "camera" | "graphics" | "hud" | "sound" | "replays" | "advanced" | "interface";

export const TABS: Array<{ id: TabId; title: PlainKey }> = [
  { id: "player", title: "settings.tab.player" },
  { id: "controls", title: "settings.tab.controls" },
  { id: "camera", title: "settings.tab.camera" },
  { id: "graphics", title: "settings.tab.graphics" },
  { id: "hud", title: "settings.tab.hud" },
  { id: "sound", title: "settings.tab.sound" },
  // the player's games on this device and the clips
  { id: "replays", title: "settings.tab.replays" },
  { id: "advanced", title: "settings.tab.advanced" },
  // the desktop client only (Settings.tsx): each part CLASSIC or the page's
  { id: "interface", title: "settings.tab.interface" }
];

// an option's words: a key, or text no language changes ("2×", "60 fps")
export type Option = { value: string; label: PlainKey } | { value: string; raw: string };

export function optionText(o: Option): string {
  return "raw" in o ? o.raw : t(o.label);
}

// the row ids that have a label key (yes() makes its label from the id)
type RowKeyId<K = PlainKey> = K extends `settings.row.${infer R}` ? R : never;

interface RowBase {
  id: string;
  // a setting the graphics quality tiers write (gBrowserQuality.cpp): changing it here makes
  // the quality CUSTOM first, or the tier would write it back
  tier?: boolean;
  label: PlainKey;
  // a quiet sentence under the row (only where the words alone don't say it)
  hint?: PlainKey;
  // words FIND also matches (what a veteran might type: "fov", "vsync", "enemies")
  keywords?: string[];
  // greyed (with this note) while another row says so: SHOW_HUD off greys the meters
  needs?: { name: string; value: string; note: PlainKey };
  // shown at all only while another row says so (the frame cap, with the frame rate uncapped); not: while it says
  // anything else
  showWhen?: { name: string; value: string; not?: boolean };
  // the game's own HUD: shown only while the HUD style is CLASSIC (the page draws those; settings/hudStyle.ts)
  classicHud?: boolean;
  // the page's own HUD: shown only while the HUD style is MODERN (the rubber warning glow)
  modernHud?: boolean;
  // a 0.4 HUD's part: shown only while CLASSIC has a 0.4 HUD (settings/hudChoice.ts)
  hud04?: boolean;
  // shown only while no 0.4 HUD is on: MODERN, or CLASSIC with the 0.2.9 HUD
  hudNot04?: boolean;
  // only in the desktop client (the browser's window is the browser's)
  desktopOnly?: boolean;
  // only in the browser (the setting is in the browser build only: UNCAPPED_FPS, gBrowserWasm.cpp)
  browserOnly?: boolean;
  // not in the desktop client on macOS (its fullscreen keeps the display's mode: rSDL3.cpp)
  notMac?: boolean;
  // only in the desktop client on macOS (NATIVE_RETINA: rScreen.cpp)
  macOnly?: boolean;
  // on the desktop client, shown while this says so in place of showWhen (the frame cap: no UNCAPPED_FPS there)
  deskShowWhen?: { name: string; value: string; not?: boolean };
}

export interface ToggleRow extends RowBase {
  kind: "toggle";
  name: string;
  def: string; // "1" / "0"
}

export interface SegmentRow extends RowBase {
  kind: "segment";
  name: string;
  def: string;
  // the desktop client's own default where it differs from the browser's (the game's, the Standard package): what
  // CHANGED and RESET take there
  deskDef?: string;
  options: Option[];
}

export interface ChoiceRow extends RowBase {
  kind: "choice";
  name: string;
  def: string;
  options: Option[];
}

export interface SliderRow extends RowBase {
  kind: "slider";
  name: string;
  def: number; // in the row's own unit (degrees for the tilt, not the game's slope)
  min: number;
  max: number;
  step: number;
  unit?: string; // "m", "°", "%", "ms"
  // the value as the row says it: "35° down", "40 · quick"
  words?(v: number): string;
  say?(v: number): string; // a word beside the value (the follow speeds: 4 steady), shown quieter
  // the game's text <-> the row's number (the tilt is a slope in the game)
  fromGame?(text: string): number;
  toGame?(v: number): string;
}

export interface TextRow extends RowBase {
  kind: "text";
  name: string;
  def: string;
  max?: number;
}

// rows that are more than one setting, or none of the game's
export interface SpecialRow extends RowBase {
  kind: "update-status" | "fps-now" | "name" | "colour" | "rig-custom" | "rig-glance" | "glance-copy" | "glance-held" | "layout" | "touch-layout" | "camera-preset" | "hud-style" | "classic-hud" | "rubber-glow" | "kill-feed" | "kill-feed-classic" | "alive-count" | "tronstats-names" | "graphics-preset" | "fullscreen" | "fullscreen-display" | "refresh-rate" | "shared" | "community-login" | "kept-logins" | "link-account" | "link-privacy" | "duels" | "duel-blocks" | "audio" | "every-setting" | "config-file" | "instant-chats" | "language" | "menu-background" | "app-choice" | "usage-stats" | "record-games" | "record-cap" | "record-open" | "clip-key" | "clip-before" | "clip-res" | "clip-limit" | "replay-show-view" | "my-controls";
}

export interface KeyRow extends RowBase {
  kind: "keys";
  action: string;
  player: number; // 1 for the player's actions, 0 for global ones (API.md getBindings)
}

export type Row = ToggleRow | SegmentRow | ChoiceRow | SliderRow | TextRow | SpecialRow | KeyRow;

export interface Group {
  id: string;
  head?: PlainKey;
  // folded under a MORE lane until opened (the camera's lesser rows)
  more?: boolean;
  rows: Row[];
}

export interface Tab {
  id: TabId;
  groups: Group[];
}

// ---- value words ----------------------------------------------------------------------------

const RAD = Math.PI / 180;

// the custom camera's pitch is a slope (how far it looks down per unit forward); the row says
// degrees and writes the slope back
export function tiltFromPitch(text: string): number {
  const p = Number(text);
  if (!Number.isFinite(p)) return 35;
  return Math.round(Math.atan(-p) / RAD);
}

export function pitchFromTilt(deg: number): string {
  return String(Math.round(-Math.tan(deg * RAD) * 1000) / 1000);
}

function tiltWords(v: number): string {
  if (v === 0) return t("settings.tilt.level");
  return v > 0 ? t("settings.tilt.down", { v }) : t("settings.tilt.up", { v: -v });
}

// CAMERA_CUSTOM_TURN_SPEED: how fast the view swings round after a turn (0: never; the
// browser starts at 4, the desktop game at 40)
// the value and its word stand apart (controls.tsx Slider: the word quieter beside the number)
export function followSay(v: number): string {
  if (v <= 0) return t("settings.follow.fixed");
  if (v <= 2) return t("settings.follow.smooth");
  if (v <= 8) return t("settings.follow.steady");
  if (v <= 30) return t("settings.follow.quick");
  return t("settings.follow.snap");
}

// a number as the language writes it (3,5 in German), to two places
function trim(n: number): string {
  return num(Math.round(n * 100) / 100 + 0); // + 0: never "-0"
}

const metres = (v: number) => trim(v) + " m";

// the stock cycle speed (config/settings.cfg CYCLE_SPEED 30, m/s; rooms set their own): the custom
// camera adds _FROMSPEED times the speed to its distance and height, so at speed the browser's
// 6 m / 4 m camera sits 21 m back and 16 m up. The rig and these rows say where it is at this speed
export const REFERENCE_SPEED = 30;
const atSpeed = (v: number) => (v > 0 ? t("settings.speed.at", { v: trim(v * REFERENCE_SPEED) }) : t("settings.speed.none"));

// the custom and glance cameras' ranges, for the sliders and the rig's drag (Rig). The game takes any number for
// these (eCamera.cpp: plain tSettingItem<REAL>, no clamp), so the ranges are what makes sense to drive with: a
// camera behind the cycle and over the floor, up to 100 m; a tilt short of straight up or down (the pitch is a
// slope: at 90 degrees it has no value); at speed up to 3 m a m/s (90 m more at the stock speed)
export const CAMERA_LIMITS = {
  back: { min: 0, max: 100 },
  rise: { min: 0, max: 100 },
  fromSpeed: { min: 0, max: 3 },
  tilt: { min: -89, max: 89 }
} as const;

// ---- the tabs ------------------------------------------------------------------------------

// the desktop client's interface parts: classic or the page's
const CRASH_REPORT_OPTIONS: Option[] = [
  { value: "0", label: "settings.opt.crash-ask" },
  { value: "1", label: "settings.opt.crash-always" },
  { value: "2", label: "settings.opt.crash-never" }
];

const INTERFACE_OPTIONS: Option[] = [
  { value: "1", label: "settings.opt.modern" },
  { value: "0", label: "settings.opt.classic" }
];

// the chat on the desktop client: 2, its lines at rest drawn by the game in the page's look (src/tron/gHudChat.cpp),
// typed in the game's own chat line, or 0, classic. The page's own chat over the game (1) is the browser's only: the
// game loads a 1 as 2 (src/tron/gInterfacePart.h)
export const INTERFACE_CHAT_OPTIONS: Option[] = [
  { value: "2", label: "settings.opt.chat-modern" },
  { value: "0", label: "settings.opt.classic" }
];

// and the scores: 2, the page's table drawn by the game (src/tron/gHudScores.cpp), or 0
export const INTERFACE_SCORES_OPTIONS: Option[] = [
  { value: "2", label: "settings.opt.chat-modern" },
  { value: "0", label: "settings.opt.classic" }
];

// CHAT_ONLY_WHEN_TYPING (engine/ePlayer.cpp): 1 hides the chat at rest in a game, in every chat (the page's and the game's)
const CHAT_SHOWN_OPTIONS: Option[] = [
  { value: "0", label: "settings.opt.chat-always" },
  { value: "1", label: "settings.opt.chat-typing" }
];

// a texture group's filtering (TEXTURE_MODE_n: the GL filter enums; -1 draws the group untextured)
const TEXTURE_MODES: Option[] = [
  { value: "-1", label: "settings.opt.off" },
  { value: "9728", label: "settings.opt.nearest" },
  { value: "9729", label: "settings.opt.bilinear" },
  { value: "9984", label: "settings.opt.mipmapNearest" },
  { value: "9985", label: "settings.opt.mipmapBilinear" },
  { value: "9987", label: "settings.opt.trilinear" }
];

const yes = (id: RowKeyId, name: string, def = "1", extra: Partial<ToggleRow> = {}): ToggleRow => ({ kind: "toggle", id, label: `settings.row.${id}`, name, def, ...extra });

const hudNeeds = { name: "SHOW_HUD", value: "1", note: "settings.note.hudOff" } as const;

// a share as the game has it (0 to 1) and as a row says it (0 to 100 %)
const percentFromGame = (text: string) => Math.round(Number(text) * 100);
const percentToGame = (v: number) => String(v / 100);
// the skies' rows show only while that sky is on
const lowerSkyOn = { name: "LOWER_SKY", value: "1" } as const;
const upperSkyOn = { name: "UPPER_SKY", value: "1" } as const;
const skyColor = (id: "upper-sky-red" | "upper-sky-green" | "upper-sky-blue", name: string, def: number): SliderRow => ({
  kind: "slider",
  id,
  label: `settings.row.${id}`,
  hint: `settings.row.${id}.hint`,
  name,
  def,
  min: 0,
  max: 100,
  step: 5,
  unit: "%",
  fromGame: percentFromGame,
  toGame: percentToGame,
  showWhen: upperSkyOn,
  desktopOnly: true,
  keywords: [name.toLowerCase(), "sky", "color", "colour"]
});

// FONT_TYPE (rFont.cpp, 0.4's numbers): 0 the bitmap font, 3 0.4's TrueType font; the desktop client draws 1 to 6 alike
const FONT_TYPE_OPTIONS: Option[] = [
  { value: "0", label: "settings.opt.classic" },
  { value: "3", label: "settings.opt.font-04" }
];
const bitmapFont = { name: "FONT_TYPE", value: "0" } as const;
const trueTypeFont = { name: "FONT_TYPE", value: "0", not: true } as const;

// CAMERA_GLANCE_MODE (eCamera.cpp): -1 this game's glance, 0 to 2 the 0.4 client's ways to turn the camera to a glance
const GLANCE_MODE_OPTIONS: Option[] = [
  { value: "-1", label: "settings.opt.glance-ours" },
  { value: "0", label: "settings.opt.glance-04-0" },
  { value: "1", label: "settings.opt.glance-04-1" },
  { value: "2", label: "settings.opt.glance-04-2" }
];
// the rows of this game's glance, greyed while a 0.4 mode is on
const glanceOurs = { name: "CAMERA_GLANCE_MODE", value: "-1", note: "settings.note.glanceOurs" } as const;
// the rows of the 0.4 modes, shown only while one is on
const glance04 = { name: "CAMERA_GLANCE_MODE", value: "-1", not: true } as const;

export const TAB_ROWS: Record<TabId, Tab> = {
  player: {
    id: "player",
    groups: [
      { id: "you", rows: [{ kind: "name", id: "name", label: "settings.row.name", keywords: ["player_1", "nick"] }] },
      { id: "colour", head: "settings.group.colour", rows: [{ kind: "colour", id: "colour", label: "settings.row.colour", keywords: ["color", "colour_r", "red", "green", "blue", "swatch"] }] },
      {
        id: "browser",
        head: "settings.group.browser",
        rows: [
          { kind: "language", id: "language", label: "settings.row.language", hint: "settings.row.language.hint", keywords: ["language", "lang", "sprache", "langue", "idioma", "język", "translation"] },
          { kind: "shared", id: "shared", label: "settings.row.shared", hint: "settings.row.shared.hint", keywords: ["public computer", "library"] },
          // the usage statistics (platform/analytics.ts usageOn): the same choice as the cookie banner's answer
          { kind: "usage-stats", id: "usage-stats", label: "settings.row.usage", hint: "settings.row.usage.hint", keywords: ["analytics", "statistics", "privacy", "tracking", "cookies", "consent"] },
          // what an invite link does in this browser (settings/appChoice.ts): the undo of the invite panel's ALWAYS
          { kind: "app-choice", id: "app-choice", label: "settings.row.appChoice", hint: "settings.row.appChoice.hint", keywords: ["invite", "link", "app", "browser", "always", "open in the app", "join link"] },
          { kind: "community-login", id: "community-login", label: "settings.row.communityLogin", hint: "settings.row.communityLogin.hint", keywords: ["login", "authority", "community server", "access level", "/login"] },
          { kind: "kept-logins", id: "kept-logins", label: "settings.row.keptLogins", hint: "settings.row.keptLogins.hint", keywords: ["password", "delete passwords", "credential manager", "keychain", "forums", "remember"] },
          { kind: "link-account", id: "account", label: "settings.row.account", keywords: ["sign in", "password", "sessions", "linked ids"] },
          { kind: "link-privacy", id: "privacy", label: "settings.row.privacy", keywords: ["appear offline", "messages", "friends join"] }
        ]
      },
      {
        // 1v1 challenges: the platform keeps them; shown where it has duels
        id: "duels",
        head: "settings.group.duels",
        rows: [
          { kind: "duels", id: "challenges", label: "settings.row.challenges", hint: "settings.row.challenges.hint", keywords: ["1v1", "duel", "challenge", "invite"] },
          { kind: "duel-blocks", id: "duel-blocks", label: "settings.row.duelBlocks", keywords: ["1v1", "duel", "challenge", "block", "unblock"] }
        ]
      }
    ]
  },

  // REPLAYS AND CLIPS: the player's own games recorded on this device (page settings, platform/localGames.ts;
  // off by default), then the clip settings (platform/clipPrefs.ts), then the account's "Show my view in replays"
  replays: {
    id: "replays",
    groups: [
      {
        id: "recent",
        head: "settings.group.recent",
        rows: [
          { kind: "record-games", id: "record-games", label: "settings.row.record-games", hint: "settings.row.record-games.hint", keywords: ["replay", "record", "recording", "recent games", "watch"] },
          { kind: "record-cap", id: "record-cap", label: "settings.row.record-cap", hint: "settings.row.record-cap.hint", keywords: ["replay", "storage", "space", "size", "mb"] },
          { kind: "record-open", id: "record-open", label: "settings.row.record-open", keywords: ["replay", "recent games", "watch"] }
        ]
      },
      {
        id: "clips",
        head: "settings.group.clips",
        rows: [
          { kind: "clip-key", id: "clip-key", label: "settings.row.clip-key", hint: "settings.row.clip-key.hint", keywords: ["clip", "highlight", "key", "shortcut", "f8", "shadowplay"] },
          { kind: "clip-before", id: "clip-before", label: "settings.row.clip-before", keywords: ["clip", "seconds", "length", "before"] },
          { kind: "clip-res", id: "clip-res", label: "settings.row.clip-res", keywords: ["clip", "video", "resolution", "720p", "1080p", "1440p", "mp4", "download"] },
          { kind: "clip-limit", id: "clip-limit", label: "settings.row.clip-limit", keywords: ["clip", "video", "size", "mb", "bitrate", "download"] }
        ]
      },
      {
        id: "replay-camera",
        head: "settings.group.replay-camera",
        rows: [
          // "Show my view in replays": an account setting, signed in only
          { kind: "replay-show-view", id: "replay-show-view", label: "settings.row.replay-show-view", hint: "settings.row.replay-show-view.hint", keywords: ["replay", "clip", "view", "player's view", "glance", "camera", "privacy", "share"] }
        ]
      }
    ]
  },

  controls: {
    id: "controls",
    groups: [
      // a touch device's buttons (touchLayout.ts); shown there alone (TOUCH_ROWS), never on a desktop
      { id: "touch", rows: [{ kind: "touch-layout", id: "touch-layout", label: "settings.row.touch-layout", keywords: ["touch", "buttons", "mobile", "brake"] }] },
      { id: "layout", rows: [{ kind: "layout", id: "layout", label: "settings.row.layout", keywords: ["wasd", "arrows", "zqsd", "preset", "keys"] }] },
      {
        id: "drive",
        head: "settings.group.drive",
        rows: [
          { kind: "keys", id: "k-left", label: "settings.row.k-left", action: "CYCLE_TURN_LEFT", player: 1 },
          { kind: "keys", id: "k-right", label: "settings.row.k-right", action: "CYCLE_TURN_RIGHT", player: 1 },
          { kind: "keys", id: "k-brake", label: "settings.row.k-brake", action: "CYCLE_BRAKE", player: 1 },
          { kind: "keys", id: "k-brake-toggle", label: "settings.row.k-brake-toggle", action: "CYCLE_BRAKE_TOGGLE", player: 1 }
        ]
      },
      {
        id: "look",
        head: "settings.group.look",
        rows: [
          { kind: "keys", id: "k-view", label: "settings.row.k-view", action: "SWITCH_VIEW", player: 1, keywords: ["camera"] },
          { kind: "keys", id: "k-glance-left", label: "settings.row.k-glance-left", action: "GLANCE_LEFT", player: 1 },
          { kind: "keys", id: "k-glance-right", label: "settings.row.k-glance-right", action: "GLANCE_RIGHT", player: 1 },
          { kind: "keys", id: "k-glance-back", label: "settings.row.k-glance-back", action: "GLANCE_BACK", player: 1 },
          { kind: "keys", id: "k-glance-forward", label: "settings.row.k-glance-forward", action: "GLANCE_FORWARD", player: 1 },
          { kind: "keys", id: "k-zoom-in", label: "settings.row.k-zoom-in", action: "ZOOM_IN", player: 1 },
          { kind: "keys", id: "k-zoom-out", label: "settings.row.k-zoom-out", action: "ZOOM_OUT", player: 1 },
          { kind: "keys", id: "k-look-up", label: "settings.row.k-look-up", action: "BANK_UP", player: 1 },
          { kind: "keys", id: "k-look-down", label: "settings.row.k-look-down", action: "BANK_DOWN", player: 1 },
          { kind: "keys", id: "k-look-left", label: "settings.row.k-look-left", action: "LOOK_LEFT", player: 1 },
          { kind: "keys", id: "k-look-right", label: "settings.row.k-look-right", action: "LOOK_RIGHT", player: 1 },
          { kind: "keys", id: "k-move-back", label: "settings.row.k-move-back", action: "MOVE_BACK", player: 1 },
          { kind: "keys", id: "k-move-forward", label: "settings.row.k-move-forward", action: "MOVE_FORWARD", player: 1 },
          { kind: "keys", id: "k-move-up", label: "settings.row.k-move-up", action: "MOVE_UP", player: 1 },
          { kind: "keys", id: "k-move-down", label: "settings.row.k-move-down", action: "MOVE_DOWN", player: 1 },
          { kind: "keys", id: "k-move-left", label: "settings.row.k-move-left", action: "MOVE_LEFT", player: 1 },
          { kind: "keys", id: "k-move-right", label: "settings.row.k-move-right", action: "MOVE_RIGHT", player: 1 }
        ]
      },
      {
        id: "talk",
        head: "settings.group.talk",
        rows: [
          { kind: "keys", id: "k-chat", label: "settings.row.k-chat", action: "CHAT", player: 1 },
          { kind: "keys", id: "k-console", label: "settings.row.k-console", action: "CONSOLE_INPUT", player: 0 },
          { kind: "instant-chats", id: "k-instant", label: "settings.row.k-instant", keywords: ["instant chat", "macro", "bind text"] }
        ]
      },
      {
        id: "game",
        head: "settings.group.game",
        rows: [
          { kind: "keys", id: "k-score", label: "settings.row.k-score", action: "SCORE", player: 0, keywords: ["scoreboard", "tab"] },
          { kind: "keys", id: "k-menu", label: "settings.row.k-menu", action: "INGAME_MENU", player: 0, keywords: ["escape"] },
          { kind: "keys", id: "k-spectate", label: "settings.row.k-spectate", action: "TOGGLE_SPECTATOR", player: 1 },
          { kind: "keys", id: "k-fullscreen", label: "settings.row.k-fullscreen", action: "TOGGLE_FULLSCREEN", player: 0 },
          { kind: "keys", id: "k-pause", label: "settings.row.k-pause", action: "PAUSE_GAME", player: 0 },
          // the lag lens: keeps the last 30 s of the own cycle for the next bug report; unbound by default
          { kind: "keys", id: "k-lag-snapshot", label: "settings.row.k-lag-snapshot", action: "LAG_SNAPSHOT", player: 0, keywords: ["lag", "rubber", "bug report", "snapshot"] },
          { kind: "keys", id: "k-mess-up", label: "settings.row.k-mess-up", action: "MESS_UP", player: 0 },
          { kind: "keys", id: "k-mess-down", label: "settings.row.k-mess-down", action: "MESS_DOWN", player: 0 },
          { kind: "keys", id: "k-mess-end", label: "settings.row.k-mess-end", action: "MESS_END", player: 0 }
        ]
      },
      // the player's own keys: flip a setting, cycle steps or profiles; not on touch
      {
        id: "mine",
        head: "settings.group.mine",
        rows: [{ kind: "my-controls", id: "my-controls", label: "settings.row.my-controls", keywords: ["toggle", "cycle", "profile", "bind", "macro", "my controls", "flip"] }]
      }
    ]
  },

  camera: {
    id: "camera",
    groups: [
      {
        id: "start",
        rows: [
          { kind: "camera-preset", id: "camera-preset", label: "settings.row.camera-preset", keywords: ["preset"] },
          {
            kind: "choice",
            id: "start-cam",
            label: "settings.row.start-cam",
            name: "START_CAM_1",
            def: "1",
            options: [
              { value: "1", label: "settings.cam.custom" },
              { value: "5", label: "settings.cam.server" },
              { value: "0", label: "settings.cam.internal" },
              { value: "4", label: "settings.cam.smart" },
              { value: "3", label: "settings.cam.external" },
              { value: "2", label: "settings.cam.free" }
            ],
            keywords: ["incam", "smartcam", "start_cam"]
          },
          { kind: "slider", id: "fov", label: "settings.row.fov", name: "START_FOV_1", def: 90, min: 30, max: 160, step: 5, unit: "°", keywords: ["fov", "zoom"] }
        ]
      },
      {
        id: "custom",
        head: "settings.group.custom",
        rows: [
          { kind: "rig-custom", id: "rig-custom", label: "settings.row.rig-custom", keywords: ["drag", "rig", "camera position"] },
          { kind: "slider", id: "back", label: "settings.row.back", name: "CAMERA_CUSTOM_BACK", def: 6, ...CAMERA_LIMITS.back, step: 0.25, unit: "m", words: metres, keywords: ["back", "camera_custom_back"] },
          { kind: "slider", id: "rise", label: "settings.row.rise", name: "CAMERA_CUSTOM_RISE", def: 4, ...CAMERA_LIMITS.rise, step: 0.25, unit: "m", words: metres, keywords: ["rise", "camera_custom_rise"] },
          { kind: "slider", id: "back-speed", label: "settings.row.back-speed", name: "CAMERA_CUSTOM_BACK_FROMSPEED", def: 0.5, ...CAMERA_LIMITS.fromSpeed, step: 0.05, words: atSpeed, keywords: ["fromspeed", "back_fromspeed", "speed"] },
          { kind: "slider", id: "rise-speed", label: "settings.row.rise-speed", name: "CAMERA_CUSTOM_RISE_FROMSPEED", def: 0.4, ...CAMERA_LIMITS.fromSpeed, step: 0.05, words: atSpeed, keywords: ["fromspeed", "rise_fromspeed", "speed"] },
          {
            kind: "slider",
            id: "pitch",
            label: "settings.row.pitch",
            name: "CAMERA_CUSTOM_PITCH",
            def: 30,
            ...CAMERA_LIMITS.tilt,
            step: 1,
            words: tiltWords,
            fromGame: tiltFromPitch,
            toGame: pitchFromTilt,
            keywords: ["pitch", "angle", "camera_custom_pitch"]
          },
          { kind: "slider", id: "turn", label: "settings.row.turn", name: "CAMERA_CUSTOM_TURN_SPEED", def: 4, min: 0, max: 100, step: 0.5, say: followSay, keywords: ["turn speed", "turn_speed", "rotation"] },
          { kind: "slider", id: "turn-180", label: "settings.row.turn-180", name: "CAMERA_CUSTOM_TURN_SPEED_180", def: 4, min: 0, max: 20, step: 0.5, words: (v) => "× " + trim(v), keywords: ["turn_speed_180", "180"] },
          // the turn's target: the driving direction (0.2.8) or the cycle model's easing heading (0.2.9.2 and later, 0.4)
          yes("eased-turn", "CAMERA_FOLLOW_MODEL_TURN", "0", { hint: "settings.row.eased-turn.hint", desktopOnly: true, keywords: ["floaty", "crisp", "eased", "camera_follow_model_turn", "0.2.8", "0.4"] })
        ]
      },
      {
        id: "glance",
        head: "settings.group.glance",
        rows: [
          { kind: "rig-glance", id: "rig-glance", label: "settings.row.rig-glance", keywords: ["drag", "rig", "glance position", "look left", "look back"] },
          { kind: "slider", id: "g-back", label: "settings.row.g-back", name: "CAMERA_GLANCE_BACK", def: 6, ...CAMERA_LIMITS.back, step: 0.25, unit: "m", words: metres, keywords: ["glance back", "camera_glance_back"] },
          { kind: "slider", id: "g-rise", label: "settings.row.g-rise", name: "CAMERA_GLANCE_RISE", def: 4, ...CAMERA_LIMITS.rise, step: 0.25, unit: "m", words: metres, keywords: ["glance rise", "camera_glance_rise"] },
          { kind: "slider", id: "g-pitch", label: "settings.row.g-pitch", name: "CAMERA_GLANCE_PITCH", def: 30, ...CAMERA_LIMITS.tilt, step: 1, words: tiltWords, fromGame: tiltFromPitch, toGame: pitchFromTilt, keywords: ["glance pitch", "camera_glance_pitch"] },
          { kind: "glance-copy", id: "glance-copy", label: "settings.row.glance-copy" },
          // how the camera turns to a glance: this game's glance, or one of the 0.4 client's modes with their own two rows
          { kind: "choice", id: "glance-mode", label: "settings.row.glance-mode", hint: "settings.row.glance-mode.hint", name: "CAMERA_GLANCE_MODE", def: "-1", options: GLANCE_MODE_OPTIONS, keywords: ["0.4", "camera_glance_mode", "glance mode"] },
          yes("glance-return", "CAMERA_GLANCE_RETURN", "1", { showWhen: glance04, keywords: ["camera_glance_return", "0.4"] }),
          yes("glance-stacking", "CAMERA_GLANCE_STACKING", "0", { hint: "settings.row.glance-stacking.hint", showWhen: glance04, keywords: ["camera_glance_stacking", "0.4"] }),
          // this game's glance (eCamera.cpp): one switch for the three rows under it
          { kind: "glance-held", id: "glance-held", label: "settings.row.glance-held", hint: "settings.row.glance-held.hint", needs: glanceOurs, keywords: ["0.4", "experimental", "glance hold", "glance snap", "fast glance", "held"] },
          yes("glance-snap", "CAMERA_GLANCE_SNAP", "0", { hint: "settings.row.glance-snap.hint", needs: glanceOurs, keywords: ["camera_glance_snap"] }),
          yes("glance-hold", "CAMERA_GLANCE_HOLD", "0", { hint: "settings.row.glance-hold.hint", needs: glanceOurs, keywords: ["camera_glance_hold"] }),
          yes("glance-takeover", "CAMERA_GLANCE_TAKEOVER", "1", { hint: "settings.row.glance-takeover.hint", needs: glanceOurs, keywords: ["camera_glance_takeover"] })
        ]
      },
      {
        id: "more",
        head: "settings.group.more",
        more: true,
        rows: [
          { kind: "slider", id: "g-back-speed", label: "settings.row.g-back-speed", name: "CAMERA_GLANCE_BACK_FROMSPEED", def: 0.5, ...CAMERA_LIMITS.fromSpeed, step: 0.05, words: atSpeed, keywords: ["fromspeed", "glance"] },
          { kind: "slider", id: "g-rise-speed", label: "settings.row.g-rise-speed", name: "CAMERA_GLANCE_RISE_FROMSPEED", def: 0.4, ...CAMERA_LIMITS.fromSpeed, step: 0.05, words: atSpeed, keywords: ["fromspeed", "glance"] },
          { kind: "slider", id: "zoom", label: "settings.row.zoom", name: "CAMERA_CUSTOM_ZOOM", def: 0, min: 0, max: 5, step: 0.05, words: trim, keywords: ["camera_custom_zoom"] },
          yes("incam-centre", "CAMCENTER_1", "1", { keywords: ["camcenter"] }),
          yes("incam-wobble", "CAMWOBBLE_1", "0", { keywords: ["wobble", "camwobble"] }),
          { kind: "slider", id: "incam-turn", label: "settings.row.incam-turn", name: "CAMERA_IN_TURN_SPEED", def: 40, min: 0, max: 200, step: 1, say: followSay },
          yes("auto-incam", "AUTO_INCAM_1", "0", { keywords: ["auto_incam"] })
        ]
      },
      {
        id: "cycle",
        head: "settings.group.cycle",
        rows: [
          yes("allow-custom", "ALLOW_CAM_1_1"),
          yes("allow-server", "ALLOW_CAM_1_5"),
          yes("allow-in", "ALLOW_CAM_1_0"),
          yes("allow-smart", "ALLOW_CAM_1_4"),
          yes("allow-follow", "ALLOW_CAM_1_3"),
          yes("allow-free", "ALLOW_CAM_1_2")
        ]
      }
    ]
  },

  graphics: {
    id: "graphics",
    groups: [
      {
        id: "quality",
        rows: [
          { kind: "fps-now", id: "fps-now", label: "settings.row.fps-now", keywords: ["fps", "framerate", "performance"] },
          {
            kind: "graphics-preset",
            id: "look",
            label: "settings.row.look",
            hint: ARENA_TEST ? "settings.row.look.hintArena" : "settings.row.look.hint",
            keywords: ["classic", "old", "original", "stock", "preset", "modern", "retro"]
          },
          {
            kind: "segment",
            id: "quality",
            label: "settings.row.quality",
            name: "BROWSER_QUALITY",
            def: "0",
            options: [
              { value: "0", label: "settings.opt.auto" },
              { value: "1", label: "settings.opt.low" },
              { value: "2", label: "settings.opt.medium" },
              { value: "3", label: "settings.opt.high" },
              { value: "4", label: "settings.opt.ultra" },
              { value: "-1", label: "settings.opt.custom" }
            ],
            keywords: ["tier", "preset", "detail"]
          },
          // what plays behind the home menu (settings/menuBackground.ts): a page choice of this device
          { kind: "menu-background", id: "menu-background", label: "settings.row.menu-background", hint: "settings.row.menu-background.hint", keywords: ["menu", "background", "highlights", "reel", "scene", "home"] }
        ]
      },
      // the arena (arenaTest.ts): which arena games are played in, and the
      // stadium's lights; the page keeps both (the game saves neither)
      ...(ARENA_TEST
        ? [
            {
              id: "arena",
              head: "settings.group.arena",
              rows: [
                {
                  kind: "segment",
                  id: "arena",
                  label: "settings.row.arena",
                  name: "STADIUM",
                  def: "1",
                  options: [
                    { value: "0", label: "settings.opt.classic" },
                    { value: "1", label: "settings.opt.stadium" }
                  ],
                  hint: "settings.row.arena.hint",
                  keywords: ["stadium", "crowd", "stands", "rim", "map look"]
                },
                // the lights' level, 0 % off; 100 % is the stadium's look
                {
                  kind: "slider",
                  id: "arena-lights",
                  label: "settings.row.arena-lights",
                  name: "STADIUM_INTENSITY",
                  def: 100,
                  min: 0,
                  max: 150,
                  step: 10,
                  unit: "%",
                  fromGame: percentFromGame,
                  toGame: percentToGame,
                  showWhen: { name: "STADIUM", value: "1" },
                  hint: "settings.row.arena-lights.hint",
                  keywords: ["stadium", "floodlights", "lights", "glare", "brightness", "bright", "stadium_intensity"]
                }
              ]
            } satisfies Group
          ]
        : []),
      {
        id: "performance",
        head: "settings.group.performance",
        rows: [
          { kind: "slider", id: "render-scale", label: "settings.row.render-scale", name: "BROWSER_RENDER_SCALE", def: 100, min: 25, max: 100, step: 5, unit: "%", fromGame: (t) => Math.round(Number(t) * 100), toGame: (v) => String(v / 100), hint: "settings.row.render-scale.hint", keywords: ["render scale", "render_scale", "density", "pixels", "sharp", "blurry"] },
          {
            kind: "segment",
            id: "frame-rate",
            label: "settings.row.frame-rate",
            name: "UNCAPPED_FPS",
            def: "0",
            options: [
              { value: "0", label: "settings.opt.matchDisplay" },
              { value: "1", label: "settings.opt.uncapped" }
            ],
            browserOnly: true,
            keywords: ["vsync", "fps", "uncapped_fps"]
          },
          // the desktop client's vsync (rScreen.cpp): 0 waits for the display, 1 leaves it to the driver, 2 off, the
          // stock value of every desktop package. A change applies at once, no restart
          {
            kind: "segment",
            id: "vsync",
            label: "settings.row.vsync",
            hint: "settings.row.vsync.hint",
            name: "ARMAGETRON_VSYNC",
            def: "2",
            deskDef: "2",
            options: [
              { value: "0", label: "settings.opt.on" },
              { value: "2", label: "settings.opt.off" },
              { value: "1", label: "settings.opt.driver" }
            ],
            desktopOnly: true,
            keywords: ["vsync", "vertical sync", "armagetron_vsync", "tearing", "fps", "refresh rate"]
          },
          {
            kind: "choice",
            id: "max-fps",
            label: "settings.row.max-fps",
            name: "MAX_FPS",
            def: "360",
            showWhen: { name: "UNCAPPED_FPS", value: "1" },
            // the desktop client caps with MAX_FPS itself (rSysdep.cpp): shown unless VSYNC is on (0; 1 is the driver's
            // choice, 2 off)
            deskShowWhen: { name: "ARMAGETRON_VSYNC", value: "0", not: true },
            options: ["60", "120", "144", "180", "240", "300", "360", "480", "600", "720", "900"].map((v): Option => ({ value: v, raw: v + " fps" })).concat([{ value: "0", label: "settings.opt.unlimited" }]),
            keywords: ["max_fps", "limit"]
          },
          // the page keeps it (settings/hudStyle.ts rc.showFps) and sets it on every load: off unless turned on here
          yes("show-fps", "SHOW_FPS", "0", { hint: "settings.row.show-fps.hint", keywords: ["show fps", "show_fps", "framerate", "counter"] })
        ]
      },
      {
        id: "effects",
        head: "settings.group.effects",
        rows: [
          {
            kind: "segment",
            id: "msaa",
            label: "settings.row.msaa",
            name: "BROWSER_MSAA",
            def: "0",
            options: [
              { value: "0", label: "settings.opt.off" },
              { value: "2", raw: "2×" },
              { value: "4", raw: "4×" },
              { value: "8", raw: "8×" }
            ],
            keywords: ["msaa", "aa", "jaggies"],
            tier: true
          },
          yes("bloom", "BROWSER_BLOOM", "0", { keywords: ["glow"], tier: true }),
          { kind: "slider", id: "bloom-intensity", label: "settings.row.bloom-intensity", name: "BROWSER_BLOOM_INTENSITY", def: 35, min: 0, max: 100, step: 5, unit: "%", fromGame: (t) => Math.round(Number(t) * 100), toGame: (v) => String(v / 100), needs: { name: "BROWSER_BLOOM", value: "1", note: "settings.note.bloomOff" }, tier: true },
          // TRAIL_GLASS: Classic lets the trail walls glow, Modern does not; a look, not a quality level
          {
            kind: "segment",
            id: "glass",
            label: "settings.row.glass",
            name: "TRAIL_GLASS",
            def: "0",
            options: [
              { value: "0", label: "settings.opt.classic" },
              { value: "1", label: "settings.opt.modern" }
            ],
            keywords: ["trail_glass", "glass", "walls", "trail style", "glow"],
            tier: true
          },
          {
            kind: "segment",
            id: "floor",
            label: "settings.row.floor",
            name: "FLOOR_DETAIL",
            def: "2",
            options: [
              { value: "0", label: "settings.opt.none" },
              { value: "1", label: "settings.opt.grid" },
              { value: "2", label: "settings.opt.textured" },
              { value: "3", label: "settings.opt.dual" }
            ],
            keywords: ["floor_detail", "grid"]
          },
          {
            kind: "segment",
            id: "mirror",
            label: "settings.row.mirror",
            name: "FLOOR_MIRROR",
            def: "0",
            options: [
              { value: "0", label: "settings.opt.off" },
              { value: "1", label: "settings.opt.objects" },
              { value: "2", label: "settings.opt.walls" },
              { value: "10", label: "settings.opt.everything" }
            ],
            keywords: ["reflection", "floor_mirror"]
          },
          yes("sparks", "SPARKS", "1"),
          yes("explosions", "EXPLOSION", "1", { keywords: ["explosion"] }),
          yes("lower-sky", "LOWER_SKY", "0"),
          yes("upper-sky", "UPPER_SKY", "0"),
          // the skies' heights, the upper sky's pattern and color (eDisplay.cpp; 0.4's settings)
          { kind: "slider", id: "lower-sky-height", label: "settings.row.lower-sky-height", hint: "settings.row.lower-sky-height.hint", name: "LOWER_SKY_HEIGHT", def: 50, min: 5, max: 500, step: 5, unit: "m", showWhen: lowerSkyOn, desktopOnly: true, keywords: ["lower_sky_height", "sky"] },
          { kind: "slider", id: "upper-sky-height", label: "settings.row.upper-sky-height", hint: "settings.row.upper-sky-height.hint", name: "UPPER_SKY_HEIGHT", def: 100, min: 5, max: 500, step: 5, unit: "m", showWhen: upperSkyOn, desktopOnly: true, keywords: ["upper_sky_height", "sky"] },
          { kind: "slider", id: "upper-sky-scale", label: "settings.row.upper-sky-scale", hint: "settings.row.upper-sky-scale.hint", name: "UPPER_SKY_SCALE", def: 1, min: 0.05, max: 4, step: 0.05, words: (v) => "× " + trim(v), showWhen: upperSkyOn, desktopOnly: true, keywords: ["upper_sky_scale", "sky", "texture"] },
          skyColor("upper-sky-red", "UPPER_SKY_RED", 50),
          skyColor("upper-sky-green", "UPPER_SKY_GREEN", 50),
          skyColor("upper-sky-blue", "UPPER_SKY_BLUE", 100),
          yes("sky-wobble", "SKY_WOBBLE", "1", { keywords: ["sky_wobble"] }),
          // (the stadium look has the low rim, or the walls would hide the stands: arenaTest.ts)
          yes("high-rim", "HIGH_RIM", "1", { needs: { name: "STADIUM", value: "0", note: "settings.note.stadiumRim" }, keywords: ["rim wall"] }),
          yes("alpha", "ALPHA_BLEND", "1", { keywords: ["alpha_blend", "transparency"] })
        ]
      },
      // how this computer draws zones (gWinZone.cpp): the game's own settings, not the server's. A focused row shows a
      // zone on the home screen (SCENE_ZONE_PREVIEW, Settings.tsx ZONE_ROWS)
      {
        id: "zones",
        head: "settings.group.zones",
        rows: [
          {
            kind: "segment",
            id: "zone-style",
            label: "settings.row.zone-style",
            name: "ZONE_ALPHA_TOGGLE",
            def: "0",
            options: [
              { value: "0", label: "settings.opt.filled" },
              { value: "1", label: "settings.opt.lines" }
            ],
            needs: { name: "ALPHA_BLEND", value: "1", note: "settings.note.alphaOff" },
            keywords: ["zone_alpha_toggle", "zone", "wireframe", "outline", "transparent", "fortress", "sumo", "win zone"]
          },
          { kind: "slider", id: "zone-alpha", label: "settings.row.zone-alpha", hint: "settings.row.zone-alpha.hint", name: "ZONE_ALPHA", def: 100, min: 0, max: 150, step: 5, unit: "%", fromGame: percentFromGame, toGame: percentToGame, keywords: ["zone_alpha", "zone", "opacity", "transparency", "brightness", "fade"] },
          { kind: "slider", id: "zone-segments", label: "settings.row.zone-segments", name: "ZONE_SEGMENTS", def: 11, min: 1, max: 40, step: 1, keywords: ["zone_segments", "zone", "segments", "pieces"] },
          { kind: "slider", id: "zone-seg-length", label: "settings.row.zone-seg-length", hint: "settings.row.zone-seg-length.hint", name: "ZONE_SEG_LENGTH", def: 50, min: 5, max: 100, step: 5, unit: "%", fromGame: percentFromGame, toGame: percentToGame, keywords: ["zone_seg_length", "zone", "segments", "gaps", "ring"] },
          { kind: "slider", id: "zone-height", label: "settings.row.zone-height", name: "ZONE_HEIGHT", def: 5, min: 0.5, max: 20, step: 0.5, unit: "m", words: metres, keywords: ["zone_height", "zone", "tall", "wall"] }
        ]
      },
      // the game's own texture filtering, one row per texture group (the desktop Detail Settings
      // menu, gMenus.cpp; rTexture.h's groups). Stock: trilinear, the font bilinear. The browser
      // always uploads full colour, so the desktop's texture quality (TEXTURES_HI) has no row
      {
        id: "textures",
        head: "settings.group.textures",
        rows: [
          { kind: "choice", id: "tex-floor", label: "settings.row.tex-floor", name: "TEXTURE_MODE_0", def: "9987", options: TEXTURE_MODES, keywords: ["texture_mode_0", "texture", "mipmap", "trilinear", "blurry"] },
          { kind: "choice", id: "tex-walls", label: "settings.row.tex-walls", name: "TEXTURE_MODE_1", def: "9987", options: TEXTURE_MODES, keywords: ["texture_mode_1", "texture", "mipmap", "trilinear", "rim"] },
          { kind: "choice", id: "tex-models", label: "settings.row.tex-models", name: "TEXTURE_MODE_2", def: "9987", options: TEXTURE_MODES, keywords: ["texture_mode_2", "texture", "mipmap", "trilinear", "cycle"] },
          {
            kind: "segment",
            id: "tex-font",
            label: "settings.row.tex-font",
            name: "TEXTURE_MODE_3",
            def: "9729",
            options: [
              { value: "9728", label: "settings.opt.sharp" },
              { value: "9729", label: "settings.opt.smooth" }
            ],
            hint: "settings.row.tex-font.hint",
            keywords: ["texture_mode_3", "font", "text", "blurry", "nearest", "bilinear"]
          }
        ]
      },
      {
        id: "display",
        head: "settings.group.display",
        rows: [
          { kind: "fullscreen", id: "fullscreen", label: "settings.row.fullscreen", keywords: ["full screen", "f11"] },
          // fullscreen's display and refresh rate (rScreen.cpp; 0.4's settings, settings/displayChoice.ts)
          { kind: "fullscreen-display", id: "fullscreen-display", label: "settings.row.fullscreen-display", hint: "settings.row.fullscreen-display.hint", desktopOnly: true, keywords: ["armagetron_display_index", "monitor", "screen", "second monitor", "display"] },
          { kind: "refresh-rate", id: "refresh-rate", label: "settings.row.refresh-rate", hint: "settings.row.refresh-rate.hint", desktopOnly: true, notMac: true, keywords: ["armagetron_refresh_rate", "hz", "144", "240", "monitor", "display mode"] },
          yes("window-borderless", "WINDOW_BORDERLESS", "0", { hint: "settings.row.window-borderless.hint", desktopOnly: true, keywords: ["borderless", "title bar", "frame", "windowed"] }),
          // the Retina screen's pixels, or its points (a quarter of the pixels, as 0.2.9); read when the window is made
          yes("native-retina", "NATIVE_RETINA", "1", { hint: "settings.row.native-retina.hint", desktopOnly: true, macOnly: true, keywords: ["native_retina", "retina", "resolution", "pixels", "points", "hidpi", "fps", "frame rate"] })
        ]
      }
    ]
  },

  hud: {
    id: "hud",
    groups: [
      // MODERN (the page's meters, the default) or CLASSIC (the game's own HUD, its switches below)
      {
        id: "style",
        rows: [
          { kind: "hud-style", id: "hud-style", label: "settings.row.hud-style", hint: "settings.row.hud-style.hint", keywords: ["hud preset", "gauges", "meters", "modern", "classic", "rubber", "brake"] },
          // CLASSIC's HUD on the desktop client: the 0.2.9 HUD or a 0.4 HUD (settings/hudChoice.ts)
          { kind: "classic-hud", id: "classic-hud", label: "settings.row.classic-hud", classicHud: true, desktopOnly: true, keywords: ["hud", "cockpit", "cockpit_file", "0.4", "0.2.9"] }
        ]
      },
      {
        id: "hud",
        head: "settings.group.hud",
        rows: [
          yes("show-hud", "SHOW_HUD", "1", { keywords: ["show_hud", "heads up"] }),
          // the map: the 0.4 HUDs' own part, else a map alone at the right edge (src/tron/cockpit/cCockpit.cpp)
          yes("show-map", "SHOW_MAP", "0", { needs: hudNeeds, hudNot04: true, desktopOnly: true, keywords: ["minimap", "radar", "show_map"] }),
          yes("show-map-04", "COCKPIT_SHOW_MAP", "1", { needs: hudNeeds, classicHud: true, hud04: true, desktopOnly: true, keywords: ["minimap", "radar", "cockpit_show_map"] }),
          // MODERN's own switches, where CLASSIC's readouts stand
          { kind: "rubber-glow", id: "rubber-glow", label: "settings.row.rubber-glow", hint: "settings.row.rubber-glow.hint", modernHud: true, keywords: ["glow", "border", "edge", "vignette", "rubber", "warning", "danger"] },
          { kind: "kill-feed", id: "kill-feed", label: "settings.row.kill-feed", hint: "settings.row.kill-feed.hint", modernHud: true, keywords: ["feed", "kills", "deaths", "events", "killfeed", "chat"] },
          { kind: "alive-count", id: "alive-count", label: "settings.row.alive-count", hint: "settings.row.alive-count.hint", modernHud: true, keywords: ["alive", "enemies", "friends", "teammates", "players left"] },
          // CLASSIC's kill feed: the same feed over the game's own HUD, off by default (settings/hudStyle.ts)
          { kind: "kill-feed-classic", id: "kill-feed-classic", label: "settings.row.kill-feed", hint: "settings.row.kill-feed.hint", classicHud: true, keywords: ["feed", "kills", "deaths", "events", "killfeed", "chat"] },
          yes("show-speed", "SHOW_SPEED", "1", { needs: hudNeeds, classicHud: true, keywords: ["show_speed", "meter"] }),
          yes("show-rubber", "SHOW_RUBBER", "1", { needs: hudNeeds, classicHud: true, keywords: ["show_rubber", "meter"] }),
          yes("show-brake", "SHOW_BRAKE", "1", { needs: hudNeeds, classicHud: true, keywords: ["show_brake", "meter"] }),
          yes("show-ping", "SHOW_PING", "1", { needs: hudNeeds, classicHud: true, keywords: ["show_ping", "latency"] }),
          yes("show-score", "SHOW_SCORE", "1", { needs: hudNeeds, classicHud: true, keywords: ["show_score"] }),
          yes("show-alive", "SHOW_ALIVE", "1", { needs: hudNeeds, classicHud: true, keywords: ["enemies", "show_alive"] }),
          yes("show-fastest", "SHOW_FASTEST", "1", { needs: hudNeeds, classicHud: true, keywords: ["show_fastest"] }),
          yes("show-clock-04", "COCKPIT_SHOW_CLOCK", "1", { needs: hudNeeds, classicHud: true, hud04: true, desktopOnly: true, keywords: ["clock", "time", "fps", "frame rate"] }),
          yes("show-fps-bar-04", "COCKPIT_SHOW_FPS_BAR", "1", { needs: hudNeeds, classicHud: true, hud04: true, desktopOnly: true, keywords: ["fps", "frame rate", "bar"] }),
          // the game's text: the bitmap font or 0.4's TrueType font (rFont.cpp, rFontTTF.cpp)
          { kind: "segment", id: "font-type", label: "settings.row.font-type", hint: "settings.row.font-type.hint", name: "FONT_TYPE", def: "0", options: FONT_TYPE_OPTIONS, desktopOnly: true, keywords: ["font", "text", "font_type", "truetype", "ttf", "smooth", "0.4"] },
          { kind: "slider", id: "line-height", label: "settings.row.line-height", hint: "settings.row.line-height.hint", name: "LINE_HEIGHT", def: 1, min: 0.5, max: 2, step: 0.05, words: (v) => "× " + trim(v), showWhen: trueTypeFont, desktopOnly: true, keywords: ["line_height", "font", "text", "size"] },
          yes("font-sharp", "FONT_SHARP", "1", { hint: "settings.row.font-sharp.hint", classicHud: true, showWhen: bitmapFont, desktopOnly: true, keywords: ["font", "text", "sharp", "large font", "font_sharp"] }),
          yes("show-time", "SHOW_TIME", "0", { needs: hudNeeds, hudNot04: true, keywords: ["clock", "show_time"] }),
          yes("show-time-24", "SHOW_TIME_24", "0", { needs: hudNeeds, hudNot04: true, keywords: ["clock"] })
        ]
      },
      {
        id: "grid",
        head: "settings.group.grid",
        rows: [
          yes("axes", "AXES_INDICATOR", "0", { keywords: ["axes_indicator", "direction"] }),
          // the names over the cycles (gCycle.cpp; 0.4's settings)
          yes("names-colored", "DISPLAY_COLORED_NAMES_OVER_CYCLES", "0", { hint: "settings.row.names-colored.hint", desktopOnly: true, keywords: ["display_colored_names_over_cycles", "names", "colour", "color"] }),
          { kind: "slider", id: "names-opacity", label: "settings.row.names-opacity", hint: "settings.row.names-opacity.hint", name: "FADEOUT_NAME_OPACITY", def: 100, min: 0, max: 100, step: 5, unit: "%", fromGame: percentFromGame, toGame: percentToGame, desktopOnly: true, keywords: ["fadeout_name_opacity", "names", "alpha", "transparent"] }
        ]
      },
      // the game's console (rConsoleGraph.cpp, ePlayer.cpp; 0.4's settings)
      {
        id: "console",
        head: "settings.group.console",
        rows: [
          { kind: "slider", id: "chat-layer", label: "settings.row.chat-layer", hint: "settings.row.chat-layer.hint", name: "CHAT_LAYER", def: 50, min: 0, max: 100, step: 5, unit: "%", fromGame: percentFromGame, toGame: percentToGame, desktopOnly: true, keywords: ["chat_layer", "console", "dark", "background"] },
          yes("name-highlight", "ENABLE_NAME_HILIGHTING", "0", { hint: "settings.row.name-highlight.hint", desktopOnly: true, keywords: ["enable_name_hilighting", "highlight", "mention", "chat"] })
        ]
      },
      {
        id: "chat",
        head: "settings.group.chat",
        rows: [
          { kind: "segment", id: "chat-shown", label: "settings.row.chat-shown", hint: "settings.row.chat-shown.hint", name: "CHAT_ONLY_WHEN_TYPING", def: "0", options: CHAT_SHOWN_OPTIONS, keywords: ["chat_only_when_typing", "hide chat", "chat", "messages", "typing"] },
          // the tronstats nicknames of logged-in players in place of their names (platform/nicknames.ts): a page choice, off by default
          { kind: "tronstats-names", id: "tronstats-names", label: "settings.row.tronstats-names", hint: "settings.row.tronstats-names.hint", keywords: ["tronstats", "nickname", "names", "auth", "login", "global id"] }
        ]
      },
      { id: "instant", head: "settings.group.instant", rows: [{ kind: "instant-chats", id: "instant", label: "settings.row.instant", keywords: ["instant_chat_string", "macro", "binds"] }] }
    ]
  },

  sound: {
    id: "sound",
    groups: [
      {
        id: "sound",
        rows: [
          { kind: "audio", id: "audio", label: "settings.row.audio" },
          {
            kind: "segment",
            id: "sound-quality",
            label: "settings.row.sound-quality",
            name: "SOUND_QUALITY",
            def: "0", // a new player's (browser_user.cfg); the game's own is 2, the desktop client's
            deskDef: "2",
            options: [
              { value: "0", label: "settings.opt.off" },
              { value: "1", label: "settings.opt.low" },
              { value: "2", label: "settings.opt.medium" },
              { value: "3", label: "settings.opt.high" }
            ],
            keywords: ["sound_quality", "mute"]
          },
          // the player's own engine (eCamera.cpp; 0.4's setting)
          { kind: "slider", id: "own-engine", label: "settings.row.own-engine", hint: "settings.row.own-engine.hint", name: "SOUND_SELF_FACTOR", def: 100, min: 0, max: 100, step: 5, unit: "%", fromGame: percentFromGame, toGame: percentToGame, desktopOnly: true, keywords: ["sound_self_factor", "engine", "volume", "loud", "quiet", "my cycle"] },
          { kind: "slider", id: "sources", label: "settings.row.sources", name: "SOUND_SOURCES", def: 32, min: 2, max: 40, step: 2, keywords: ["sound_sources", "channels"] },
          {
            kind: "segment",
            id: "channels",
            label: "settings.row.channels",
            name: "SOUND_CHANNELS",
            def: "2",
            options: [
              { value: "1", label: "settings.opt.mono" },
              { value: "2", label: "settings.opt.stereo" }
            ],
            keywords: ["sound_channels", "stereo"]
          }
        ]
      }
    ]
  },

  // each part of the in-game interface, on the desktop client only
  interface: {
    id: "interface",
    groups: [
      {
        id: "parts",
        head: "settings.group.interface",
        rows: [
          { kind: "segment", id: "interface-menu", label: "settings.row.interface-menu", hint: "settings.row.interface-menu.hint", name: "INTERFACE_MENU", def: "1", options: INTERFACE_OPTIONS },
          { kind: "segment", id: "interface-chat", label: "settings.row.interface-chat", hint: "settings.row.interface-chat.hint", name: "INTERFACE_CHAT", def: "0", deskDef: "2", options: INTERFACE_CHAT_OPTIONS },
          { kind: "segment", id: "interface-scores", label: "settings.row.interface-scores", hint: "settings.row.interface-play.hint", name: "INTERFACE_SCORES", def: "0", deskDef: "2", options: INTERFACE_SCORES_OPTIONS },
          yes("interface-close-page", "DESKTOP_CLOSE_PAGE_IN_GAME", "0", { hint: "settings.row.interface-close-page.hint" }),
          // the clip viewer over a game: the game knows the setting on Windows only
          yes("interface-clip-auto", "CLIP_VIEWER_AUTO_CLOSE", "1", { hint: "settings.row.interface-clip-auto.hint", keywords: ["clips", "replay", "round", "close"] })
        ]
      },
      {
        id: "updates",
        head: "settings.group.updates",
        rows: [
          { kind: "update-status", id: "update-status", label: "settings.row.update-status", keywords: ["update", "release", "version"] },
          // 0 the stable releases, 1 the test releases too (gDesktopUpdate.cpp)
          yes("update-channel", "DESKTOP_UPDATE_CHANNEL", "0", { hint: "settings.row.update-channel.hint", keywords: ["channel", "test", "beta", "stable", "update"] }),
          {
            kind: "segment",
            id: "crash-reports",
            label: "settings.row.crash-reports",
            hint: "settings.row.crash-reports.hint",
            name: "CRASH_REPORTS",
            def: "0",
            options: CRASH_REPORT_OPTIONS,
            keywords: ["crash", "error", "report"]
          }
        ]
      }
    ]
  },
  advanced: {
    id: "advanced",
    groups: [
      {
        id: "connection",
        head: "settings.group.connection",
        rows: [
          yes("predict", "PREDICT_OBJECTS", "0", { hint: "settings.row.predict.hint", keywords: ["predict_objects"] }),
          yes("lag-o-meter", "LAG_O_METER", "1", { keywords: ["lag", "lag_o_meter", "network"] }),
          // TRAIL_END_FADE (gWall.cpp, from Tom11w's fork): a lag-o-meter for trails, the tail end at half alpha over speed * lag
          yes("trail-end-fade", "TRAIL_END_FADE", "0", { hint: "settings.row.trail-end-fade.hint", keywords: ["trail_end_fade", "trail", "tail", "fade", "lag", "lag-o-meter", "network"] }),
          { kind: "slider", id: "trail-end-fade-scale", label: "settings.row.trail-end-fade-scale", hint: "settings.row.trail-end-fade-scale.hint", name: "TRAIL_END_FADE_SCALE", def: 1, min: 0.25, max: 8, step: 0.25, words: (v) => "× " + trim(v), showWhen: { name: "TRAIL_END_FADE", value: "1" }, keywords: ["trail_end_fade_scale", "trail", "tail", "fade", "lag"] },
          { kind: "slider", id: "ping-charity", label: "settings.row.ping-charity", name: "PING_CHARITY", def: 100, min: 0, max: 300, step: 10, unit: "ms", hint: "settings.row.ping-charity.hint", keywords: ["ping_charity", "lag"] },
          { kind: "slider", id: "in-rate", label: "settings.row.in-rate", name: "MAX_IN_RATE", def: 32, min: 3, max: 64, step: 1, words: (v) => num(v) + " kB/s", keywords: ["max_in_rate", "bandwidth"] },
          { kind: "slider", id: "out-rate", label: "settings.row.out-rate", name: "MAX_OUT_RATE", def: 16, min: 2, max: 32, step: 1, words: (v) => num(v) + " kB/s", keywords: ["max_out_rate", "bandwidth"] }
        ]
      },
      { id: "every", head: "settings.group.every", rows: [{ kind: "every-setting", id: "every", label: "settings.row.every", keywords: ["all", "raw", "cfg", "console"] }] },
      { id: "file", head: "settings.group.file", rows: [{ kind: "config-file", id: "file", label: "settings.row.file", keywords: ["export", "import", "user.cfg", "reset"] }] }
    ]
  }
};

// every row with its tab and group, in order (FIND, the paste review)
export interface Placed {
  tab: TabId;
  group: Group;
  row: Row;
}

export const ALL_ROWS: Placed[] = TABS.flatMap((t) => TAB_ROWS[t.id].groups.flatMap((g) => g.rows.map((row) => ({ tab: t.id, group: g, row }))));

// the config names a row writes (most rows one; the colour three; the name one)
export function rowNames(row: Row): string[] {
  if ("name" in row && typeof row.name === "string") return [row.name];
  if (row.kind === "name") return ["PLAYER_1"];
  if (row.kind === "colour") return ["COLOR_R_1", "COLOR_G_1", "COLOR_B_1"];
  if (row.kind === "instant-chats") return Array.from({ length: INSTANT_CHATS }, (_, i) => "INSTANT_CHAT_STRING_1_" + (i + 1));
  return [];
}

export const INSTANT_CHATS = 25;

// which tab a config name belongs to (anything not curated: advanced)
const NAME_TAB = new Map<string, TabId>();
for (const p of ALL_ROWS) for (const n of rowNames(p.row)) if (!NAME_TAB.has(n)) NAME_TAB.set(n, p.tab);
for (const n of ["CAMERA_CUSTOM_BACK", "CAMERA_CUSTOM_RISE", "CAMERA_CUSTOM_PITCH"]) NAME_TAB.set(n, "camera");

export function tabOf(name: string): TabId {
  return NAME_TAB.get(name.toUpperCase()) ?? "advanced";
}

// the row that edits a config name, for the paste review's words
const NAME_ROW = new Map<string, Placed>();
for (const p of ALL_ROWS) for (const n of rowNames(p.row)) if (!NAME_ROW.has(n)) NAME_ROW.set(n, p);

export function rowOf(name: string): Placed | null {
  return NAME_ROW.get(name.toUpperCase()) ?? null;
}

// the actions CONTROLS lists, with their words, and which group they are in
export const KEY_ROWS: Array<KeyRow & { group: string }> = TAB_ROWS.controls.groups.flatMap((g) => g.rows.filter((r): r is KeyRow => r.kind === "keys").map((r) => ({ ...r, group: g.id })));

export function actionWords(action: string): string {
  const m = /^INSTANT_CHAT_(\d+)$/.exec(action);
  if (m) return t("settings.action.instant", { n: m[1] });
  const c = /^CONTROL_(\d+)$/.exec(action);
  if (c) return t("settings.action.control", { n: c[1] });
  const row = KEY_ROWS.find((k) => k.action === action);
  return row ? t(row.label) : action.toLowerCase().replace(/_/g, " ");
}

// ---- on a touch device ------------------------------------------------------------------------
// A phone or tablet (compact.ts touchPrimary: "trim it down to things that would
// actually be used") has no keyboard and a small screen. The sheet there keeps seven tabs and these
// rows: CONTROLS is the touch buttons' layout alone (no key bindings), nothing only a key drives (the glance, the switch-view cycle, the
// internal camera's keys, instant chats), of the HUD tab the HUD style, its rubber warning glow and alive count, no
// finer camera tuning than distance, height, tilt and how it follows turns, graphics down to the
// quality tier, the render scale and the trails' look, sound down to on and its quality, and no
// connection tuning, raw settings or config files. What is left out keeps its value (and stays on a
// desktop); FIND, PASTE and COPY go too.
export const TOUCH_TABS: TabId[] = ["player", "controls", "camera", "graphics", "hud", "sound", "replays"];
export const TOUCH_ROWS: ReadonlySet<string> = new Set([
  "name", "colour", "language", "account", "privacy", "record-games", "record-cap", "clip-res", "clip-limit", "record-open", "challenges", "duel-blocks",
  "touch-layout",
  "camera-preset", "start-cam", "fov", "rig-custom", "back", "rise", "pitch", "turn", "turn-180",
  "fps-now", "quality", "menu-background", "render-scale", "glass",
  "hud-style", "rubber-glow", "kill-feed", "alive-count", "tronstats-names",
  "audio", "sound-quality"
]);
