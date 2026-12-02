// The teams in the chat (src/chat/sort.ts PRESENCE): who plays for which team, from when, a wish the server does not
// allow yet, and who left a team, as presence lines; the AI team's lines stay out. `npm test` (node's runner, types stripped).
import { test } from "node:test";
import assert from "node:assert/strict";

(globalThis as { localStorage?: unknown }).localStorage = { getItem: () => null, setItem: () => {}, removeItem: () => {} };

const { sortConsole } = await import("../src/chat/sort.ts");

const said = (line: string) => {
  const e = sortConsole(line, 0);
  assert.ok(e, line);
  assert.equal(e.kind, "presence", line);
  return (e.parts ?? []).map((p) => p.text).join("");
};

test("team lines show in the chat as presence lines", () => {
  assert.equal(said("Tove 0x7fff7fplays for 0x4488ffTeam blue."), "Tove plays for Team blue");
  assert.equal(said("Tove wants to play for 0x4488ffTeam blue on the next respawn."), "Tove plays for Team blue from the next round");
  assert.equal(said("Tove still wants to play for Team blue, but isn't currently allowed to."), "Tove wants to play for Team blue but cannot yet");
  assert.equal(said("Tove wants to leave Team blue on the next respawn."), "Tove leaves Team blue after this round");
  assert.equal(said("Tove does not want to play next round."), "Tove stops playing after this round");
  assert.equal(said("Tove 0x7f7fffswitches from Team red to Team blue."), "Tove changed from Team red to Team blue");
  assert.equal(said("Tove founded Team gold."), "Tove made the team Team gold");
  assert.equal(said("Tove 0xff7f7fleft Team blue."), "Tove left Team blue");
  assert.equal(said("Tove cannot currently join Team blue."), "Tove cannot join Team blue now");
  assert.equal(said("Tove cannot currently create a new team."), "Tove cannot make a new team now");
  // the room's own coming and going keeps its words
  assert.equal(said("Tove 0xff7f7fleft the game."), "Tove left");
});

test("the AI team's lines stay out", () => {
  assert.equal(sortConsole("Excel plays for AI team.", 0), null);
  assert.equal(sortConsole("Excel left AI team.", 0), null);
});
