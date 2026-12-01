// "show chat: only when typing" (chat/onlyWhenTyping.ts): the overlay's lines at rest, the Settings row and the sync
import test from "node:test";
import assert from "node:assert/strict";
import { CHAT_ONLY_WHEN_TYPING, chatOnlyWhenTyping, chatRestHidden, isPlayerChat, watchChatOnlyWhenTyping, WATCH_MS } from "../src/chat/onlyWhenTyping.ts";
import { ALL_ROWS } from "../src/settings/schema.ts";
import { buildBlob } from "../src/settings/sync.ts";
import type { Aa } from "../src/aa/types.ts";
import { sortConsole } from "../src/chat/sort.ts";

const aaWith = (value: string | null) => ({ getConfig: (name: string) => (name === CHAT_ONLY_WHEN_TYPING && value !== null ? { value } : null) }) as unknown as Aa;

test("the lines at rest hide only with the setting on, in a game, with the panel closed and no page asked for", () => {
  assert.equal(chatRestHidden(true, true, false, false), true);
  // the chat line or the Console open: the panel shows every line, also the ones that came while hidden
  assert.equal(chatRestHidden(true, true, true, false), false);
  // the scroll keys page back: that page shows
  assert.equal(chatRestHidden(true, true, false, true), false);
  // out of a game (the home screen): as before
  assert.equal(chatRestHidden(true, false, false, false), false);
  // the setting off (the default): always as before
  assert.equal(chatRestHidden(false, true, false, false), false);
});

test("the setting hides the players' chat only: the server's lines, votes, joins and events stay, as in the classic console", () => {
  for (const kind of ["say", "team", "whisper"] as const) assert.equal(isPlayerChat({ kind }), true, kind);
  for (const kind of ["server", "event", "presence", "note"] as const) assert.equal(isPlayerChat({ kind }), false, kind);
});

test("the setting is read from the game, in the browser and on the desktop client", () => {
  assert.equal(chatOnlyWhenTyping(aaWith("1")), true);
  assert.equal(chatOnlyWhenTyping(aaWith("0")), false);
  // an older game without the setting, or no game yet
  assert.equal(chatOnlyWhenTyping(aaWith(null)), false);
  assert.equal(chatOnlyWhenTyping(null), false);
});

test("the watch follows a change from the game's console at once, and any other change at the next read", () => {
  let value = "0";
  let listener: ((e: { line: string; text: string }) => void) | null = null;
  let tick: (() => void) | null = null;
  let stopped = 0;
  const aa = {
    getConfig: (name: string) => (name === CHAT_ONLY_WHEN_TYPING ? { value } : null),
    on: (type: string, fn: (e: { line: string; text: string }) => void) => {
      assert.equal(type, "console");
      listener = fn;
      return () => {
        listener = null;
        stopped++;
      };
    }
  } as unknown as Aa;
  const seen: boolean[] = [];
  const stop = watchChatOnlyWhenTyping(aa, (on) => seen.push(on), (read, ms) => {
    assert.equal(ms, WATCH_MS);
    tick = read;
    return () => stopped++;
  });
  assert.deepEqual(seen, [false]);
  value = "1";
  listener!({ line: "", text: "CHAT_ONLY_WHEN_TYPING changed from 0 to 1." });
  assert.deepEqual(seen, [false, true]);
  // another line, or no change: nothing new
  listener!({ line: "", text: "Player 1 core dumped." });
  tick!();
  assert.deepEqual(seen, [false, true]);
  // the page's own Settings: no console line, the next read
  value = "0";
  tick!();
  assert.deepEqual(seen, [false, true, false]);
  stop();
  assert.equal(stopped, 2);
  assert.equal(listener, null);
});

test("HUD & CHAT has the row in its chat group, for the browser too, at always by default", () => {
  const found = ALL_ROWS.filter((p) => "name" in p.row && p.row.name === CHAT_ONLY_WHEN_TYPING);
  assert.equal(found.length, 1);
  const { tab, group, row } = found[0];
  assert.equal(tab, "hud");
  assert.equal(group.id, "chat");
  assert.equal(row.kind, "segment");
  assert.ok(row.hint);
  assert.notEqual(row.desktopOnly, true);
  if (row.kind !== "segment") return;
  assert.equal(row.def, "0");
  assert.equal(row.deskDef, undefined);
  assert.deepEqual(row.options.map((o) => o.value), ["0", "1"]);
});

test("the setting follows the account with the other HUD & CHAT rows", () => {
  const blob = buildBlob("CHAT_ONLY_WHEN_TYPING 1\nSHOW_HUD 1\n", {});
  assert.match(blob, /^CHAT_ONLY_WHEN_TYPING 1$/m);
});

test("a direct message an official room prints to a desktop player is a whisper, so the setting hides it too", () => {
  const from = sortConsole("0xff8cff[from Wren @ Fortress US] are you there?\n", 1);
  assert.equal(from?.kind, "whisper");
  assert.equal(from?.from?.name, "Wren");
  assert.equal(from?.toYou, true);
  assert.equal(from?.text, "are you there?");
  assert.equal(from?.dm?.where, "Fortress US");
  assert.equal(isPlayerChat(from!), true);
  // the player's own message on its way
  const to = sortConsole("0xff8cff[to Wren] yes", 2);
  assert.equal(to?.kind, "whisper");
  assert.equal(to?.from?.local, true);
  assert.equal(to?.to, "Wren");
  assert.equal(to?.dm?.where, null);
  // the same words without the whisper's colour: a server's line, as before
  assert.equal(sortConsole("[from Wren] are you there?", 3)?.kind, "server");
  // the unread note stays a server line: it says that messages wait
  assert.equal(sortConsole("You have 2 unread messages; /r answers the last (Wren).", 4)?.kind, "server");
});
