// The names a pasted settings text may never set, whatever getConfig says (cfg.ts readPaste).

const NEVER = /^(PASSWORD|USER_|ADMIN|LOCAL_USER|GLOBAL_ID|AUTO_LOGIN|PLAYER_[2-4]$|COLOR_[RGB]_[2-4]$|SERVER_|BROWSER_CONSOLE_LOG|TEXT_OUT_|DESKTOP_)/;

// name in capitals. DESKTOP_: the desktop client's own items, except the rows of Settings (closing the page in a game,
// the update channel); isRow says which names are rows
export function neverPasted(name: string, isRow: (name: string) => boolean): boolean {
  return NEVER.test(name) && !(name.startsWith("DESKTOP_") && isRow(name));
}

// names that a text from an early desktop test build can still have and that mean nothing now (DESKTOP_UPDATE: the game always
// updates). A paste skips them with no word: they are not a refusal, there is nothing to set
const NOTHING_NOW = new Set(["DESKTOP_UPDATE"]);
export function meansNothingNow(name: string): boolean {
  return NOTHING_NOW.has(name);
}
