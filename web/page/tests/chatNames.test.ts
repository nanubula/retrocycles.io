// a chat line's sender (chat/sort.ts sortChat): a name with many colour codes, and /me lines
import test from "node:test";
import assert from "node:assert/strict";
import { sortChat, type ChatEvent, type Run } from "../src/chat/sort.ts";
import type { AaPlayer } from "../src/aa/types.ts";

const plain = (runs: Run[] | undefined) => (runs ?? []).map((r) => r.text).join("");
const chat = (line: string, name: string) => sortChat({ line, text: line, playerId: 7, name, local: false } satisfies ChatEvent, [] as AaPlayer[], 0);

// "42NakedAnts" as a sty+ct server sends it, a code before each part (43 bytes, 11 characters)
const NAME = "0xff00004" + "0x00ff002" + "0xffff00Naked" + "0x00ffffAnts";

test("a name with many colour codes is the whole sender, the message has no second colon", () => {
  const e = chat(NAME + "0xffff7f: XD", "42NakedAnts");
  assert.equal(e.kind, "say");
  assert.equal(plain(e.from?.runs), "42NakedAnts");
  assert.equal(e.from?.runs?.length, 4);
  assert.equal(e.text, "XD");
  // the name the game cut at 16 bytes ("42") gave "42: NakedAnts: XD"
  assert.equal(chat(NAME + "0xffff7f: XD", "42").text, "NakedAnts: XD");
});

test("a /me line is the whole line, with no name before it", () => {
  const e = chat("0xffffff* " + NAME + "0xffff7f are corner eaters0xffffff *", "42NakedAnts");
  assert.equal(e.kind, "say");
  assert.equal(e.me, true);
  assert.equal(plain(e.from?.runs), "42NakedAnts");
  assert.equal(e.text, "* 42NakedAnts are corner eaters *");
  assert.equal(plain(e.runs), "* 42NakedAnts are corner eaters *");
  // an ordinary line has no `me`
  assert.equal(chat("0xff0000Gdb0xffff7f: hi", "Gdb").me, undefined);
  assert.equal(chat("* Gdbhi", "Gdb").me, undefined);
});
