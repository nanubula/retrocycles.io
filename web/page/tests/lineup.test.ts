// The LINEUP view's model: the room's event, the moves and their commands, who may move whom,
// and the rows a new lineup moved.
import { test } from "node:test";
import assert from "node:assert/strict";
import { applyTarget, canMove, columnsOf, commandOf, movedBy, readLineup, roomFor, swapAllowed, targetValid, type Lineup } from "../src/lineup.ts";

const lineup = (over: Partial<Lineup> = {}): Lineup => ({
  on: true,
  canManage: false,
  revision: 7,
  teams: [
    { id: 20, max: 3, players: [1, 2, 3] },
    { id: 21, max: 3, players: [4, 5] }
  ],
  spectators: [6, 7],
  leaders: [1],
  ...over
});

test("the room's event: read whole, refused when it is not one", () => {
  const raw = { on: true, canManage: true, revision: 3, teams: [{ id: 20, max: 6, players: [1, 2] }], spectators: [3], leaders: [1] };
  assert.deepEqual(readLineup(raw), raw);
  assert.equal(readLineup(null), null);
  assert.equal(readLineup({ teams: [] }), null);
  assert.equal(readLineup({ on: true, teams: [{ id: 1, players: [1] }] }), null);
  assert.equal(readLineup({ on: true, teams: [{ id: 1, max: 2, players: ["a"] }] }), null);
  assert.deepEqual(readLineup({ on: false }), { on: false, canManage: false, revision: 0, teams: [], spectators: [], leaders: [] });
});

test("a player moves their own row only; a leader moves every row", () => {
  assert.equal(canMove(lineup(), 2, [2]), true);
  assert.equal(canMove(lineup(), 4, [2]), false);
  assert.equal(canMove(lineup({ canManage: true }), 4, [2]), true);
  assert.equal(canMove(lineup({ on: false, canManage: true }), 4, [2]), false);
});

test("a full team takes a player by a swap only; its own players change places in it", () => {
  const l = lineup();
  const cols = columnsOf(l);
  assert.equal(roomFor(l, cols, 6, 0), false);
  assert.equal(roomFor(l, cols, 6, 1), true);
  assert.equal(roomFor(l, cols, 3, 0), true);
  assert.equal(roomFor(l, cols, 3, 2), true);
  assert.equal(targetValid(l, cols, { type: "insert", id: 4, col: 0, idx: 0 }), false);
  assert.equal(targetValid(l, cols, { type: "swap", id: 4, with: 2 }), true);
  assert.equal(targetValid(l, cols, { type: "swap", id: 6, with: 7 }), false);
  // a leader swaps a spectator in
  assert.equal(targetValid(lineup({ canManage: true }), cols, { type: "swap", id: 6, with: 2 }), true);
  assert.equal(targetValid(l, cols, { type: "swap", id: 6, with: 9 }), false);
});

test("below the leaders' level a swap is team player for team player: never with a spectator", () => {
  const l = lineup();
  const cols = columnsOf(l);
  // a spectator onto a full team's player, or a team with room: no swap target
  assert.equal(swapAllowed(l, cols, 6, 2), false);
  assert.equal(swapAllowed(l, cols, 6, 4), false);
  // a team player onto a spectator: no
  assert.equal(swapAllowed(l, cols, 2, 6), false);
  assert.equal(targetValid(l, cols, { type: "swap", id: 6, with: 2 }), false);
  // team for team, inside a team: yes
  assert.equal(swapAllowed(l, cols, 2, 4), true);
  assert.equal(swapAllowed(l, cols, 2, 3), true);
  // a leader: yes
  assert.equal(swapAllowed(lineup({ canManage: true }), cols, 6, 2), true);
  // the spectator still puts themselves on an open place
  assert.equal(targetValid(l, cols, { type: "insert", id: 6, col: 1, idx: 0 }), true);
});

test("the moves: a swap changes two places; an insert pushes the rest down", () => {
  const cols = columnsOf(lineup());
  assert.deepEqual(applyTarget(cols, { type: "swap", id: 2, with: 6 }), [[1, 6, 3], [4, 5], [2, 7]]);
  assert.deepEqual(applyTarget(cols, { type: "insert", id: 6, col: 1, idx: 0 }), [[1, 2, 3], [6, 4, 5], [7]]);
  assert.deepEqual(applyTarget(cols, { type: "insert", id: 1, col: 0, idx: 2 }), [[2, 3, 1], [4, 5], [6, 7]]);
  assert.deepEqual(applyTarget(cols, { type: "insert", id: 3, col: 2, idx: 9 }), [[1, 2], [4, 5], [6, 7, 3]]);
});

test("the room's command names the players, the team by id, the place from 1 and the revision", () => {
  const l = lineup();
  const cols = columnsOf(l);
  assert.equal(commandOf(l, cols, { type: "swap", id: 2, with: 6 }), "/lineup swap #2 #6 @7");
  assert.equal(commandOf(l, cols, { type: "insert", id: 6, col: 1, idx: 0 }), "/lineup move #6 #21 1 @7");
  assert.equal(commandOf(l, cols, { type: "insert", id: 6, col: 1, idx: 5 }), "/lineup move #6 #21 3 @7");
  assert.equal(commandOf(l, cols, { type: "insert", id: 1, col: 2, idx: 2 }), "/lineup move #1 spec @7");
  // nothing changes: no command
  assert.equal(commandOf(l, cols, { type: "insert", id: 2, col: 0, idx: 1 }), null);
});

test("the rows a change moved: the mover, both of a swap, not the rows pushed along", () => {
  const cols = columnsOf(lineup());
  assert.deepEqual(movedBy(cols, applyTarget(cols, { type: "insert", id: 6, col: 1, idx: 0 })), [6]);
  assert.deepEqual(movedBy(cols, applyTarget(cols, { type: "insert", id: 3, col: 0, idx: 0 })), [3]);
  assert.deepEqual(movedBy(cols, applyTarget(cols, { type: "swap", id: 1, with: 3 })).sort(), [1, 3]);
  assert.deepEqual(movedBy(cols, applyTarget(cols, { type: "swap", id: 2, with: 5 })).sort(), [2, 5]);
  // a player who left or came: nobody moved
  assert.deepEqual(movedBy(cols, [[1, 3], [4, 5], [6, 7, 8]]), []);
});
