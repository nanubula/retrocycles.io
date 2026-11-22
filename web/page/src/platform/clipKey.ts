// The clip key: the key that marks a clip, in the replay viewer and in a game.
// Pure rules with no React and no storage, so the tests run them alone (tests/clipKey.test.ts).
// - A key is a combination: the modifiers (Ctrl, Alt, Shift, in that order) and one key by its
//   KeyboardEvent.code ("F8", "Alt+F10", "Ctrl+Shift+KeyV"). The code, not the letter, so a
//   layout or Shift does not change what matches.
// - The browser keeps some keys (web/wasm/API.md "Setup", reserved keys): those are refused, as
//   are Escape (it backs out everywhere) and a modifier alone.
// - A key that a game control uses (the main key or one of its modifiers: Ctrl as a brake) is refused
//   too; the Settings row says which control has it (also for the key in use: F8 bound by the player). F8's stock
//   instant chat is unbound (browser_user.cfg, keys.ts dropStockF8). The page takes the clip key before the game
//   (liveClips.ts), so a clashing key marks a clip and the game does not see it.

export const CLIP_KEY_DEFAULT = "F8";

const MODS = ["Ctrl", "Alt", "Shift"] as const;
const MOD_CODES: Record<(typeof MODS)[number], string[]> = {
  Ctrl: ["ControlLeft", "ControlRight"],
  Alt: ["AltLeft", "AltRight"],
  Shift: ["ShiftLeft", "ShiftRight"]
};
const MODIFIER = /^(Shift|Control|Alt|Meta|OS)(Left|Right)?$/;

export interface ComboEvent {
  code: string;
  ctrlKey: boolean;
  altKey: boolean;
  shiftKey: boolean;
  metaKey: boolean;
}

export interface Combo {
  mods: (typeof MODS)[number][];
  code: string;
}

// the key pressed as a combination; null for a modifier alone, Meta, or no code
export function comboOf(e: ComboEvent): string | null {
  if (!e.code || MODIFIER.test(e.code) || e.metaKey) return null;
  const mods = [e.ctrlKey && "Ctrl", e.altKey && "Alt", e.shiftKey && "Shift"].filter(Boolean) as string[];
  return [...mods, e.code].join("+");
}

// a stored key read back; null for one that is not a key
export function parseCombo(text: string | null | undefined): Combo | null {
  if (!text) return null;
  const parts = text.split("+");
  if (parts.some((p) => !p)) return null;
  const code = parts.pop();
  if (!code || MODIFIER.test(code) || !/^[A-Za-z0-9]+$/.test(code)) return null;
  const mods: Combo["mods"] = [];
  for (const m of parts) {
    const mod = MODS.find((x) => x.toLowerCase() === m.toLowerCase());
    if (!mod || mods.includes(mod)) return null;
    mods.push(mod);
  }
  mods.sort((p, q) => MODS.indexOf(p) - MODS.indexOf(q));
  return { mods, code };
}

export function comboText(c: Combo): string {
  return [...c.mods, c.code].join("+");
}

// the event is this key (the modifiers exactly: Ctrl+F8 is not F8)
export function isCombo(e: ComboEvent, key: string | null | undefined): boolean {
  const c = parseCombo(key);
  return !!c && comboOf(e) === comboText(c);
}

const NAMED: Record<string, string> = {
  Backquote: "`",
  Minus: "-",
  Equal: "=",
  BracketLeft: "[",
  BracketRight: "]",
  Backslash: "\\",
  Semicolon: ";",
  Quote: "'",
  Comma: ",",
  Period: ".",
  Slash: "/",
  Space: "Space",
  Enter: "Enter",
  Tab: "Tab",
  Backspace: "Backspace",
  Delete: "Delete",
  Insert: "Insert",
  Home: "Home",
  End: "End",
  PageUp: "Page Up",
  PageDown: "Page Down",
  ArrowLeft: "←",
  ArrowRight: "→",
  ArrowUp: "↑",
  ArrowDown: "↓",
  PrintScreen: "Print",
  ScrollLock: "Scroll Lock",
  Pause: "Pause",
  CapsLock: "Caps Lock",
  ContextMenu: "Menu",
  NumpadAdd: "Num +",
  NumpadSubtract: "Num -",
  NumpadMultiply: "Num *",
  NumpadDivide: "Num /",
  NumpadDecimal: "Num .",
  NumpadEnter: "Num Enter"
};

// one key's name as a keyboard prints it: "F8", "C", "1", "Num 4", "["
export function codeLabel(code: string): string {
  if (/^Key[A-Z]$/.test(code)) return code.slice(3);
  if (/^Digit\d$/.test(code)) return code.slice(5);
  if (/^Numpad\d$/.test(code)) return "Num " + code.slice(6);
  return NAMED[code] ?? code;
}

// the key as the page shows it: "Alt+F10", "Ctrl+Shift+C"
export function comboLabel(key: string | null | undefined): string {
  const c = parseCombo(key);
  return c ? [...c.mods, codeLabel(c.code)].join("+") : "";
}

// keys the browser keeps (web/wasm/API.md "Setup") and Escape: never a clip key
export function reservedCombo(c: Combo): boolean {
  const ctrl = c.mods.includes("Ctrl");
  const shift = c.mods.includes("Shift");
  const k = c.code;
  if (k === "Escape" || k === "F5" || k === "F11" || k === "F12") return true;
  if (ctrl && !shift && /^(KeyL|KeyT|KeyW|KeyN|KeyR|Tab|F4|PageUp|PageDown|Digit\d|Minus|Equal)$/.test(k)) return true;
  if (ctrl && shift && /^(KeyI|KeyJ|KeyC|Delete|KeyT|KeyW|KeyN|Tab)$/.test(k)) return true;
  if (c.mods.includes("Alt") && k === "F4") return true;
  return false;
}

export interface BoundKey {
  code: string | null;
  action: string;
}

// the game control that has a key of this combination (its main key, or one of its modifiers), else null
export function clashOf(c: Combo, bindings: readonly BoundKey[]): BoundKey | null {
  const codes = [c.code, ...c.mods.flatMap((m) => MOD_CODES[m])];
  return bindings.find((b) => b.code !== null && codes.includes(b.code)) ?? null;
}

export type ComboCheck = { ok: true; key: string } | { ok: false; why: "modifier" | "reserved" } | { ok: false; why: "bound"; action: string };

// a key pressed in the Settings row: taken, or why not
export function checkCombo(e: ComboEvent, bindings: readonly BoundKey[]): ComboCheck {
  if (e.metaKey) return { ok: false, why: "reserved" };
  const text = comboOf(e);
  const c = parseCombo(text);
  if (!text || !c) return { ok: false, why: "modifier" };
  if (reservedCombo(c)) return { ok: false, why: "reserved" };
  const clash = clashOf(c, bindings);
  if (clash) return { ok: false, why: "bound", action: clash.action };
  return { ok: true, key: comboText(c) };
}
