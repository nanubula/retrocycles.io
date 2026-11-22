// The owner's round 5 rules (src/platform/tournamentRules.ts): team marks of 1 to 4 characters with
// symbols, and the tie rule's outcome on the standings and the final.
import { test } from "node:test";
import assert from "node:assert/strict";
import { closedUnplayed, finalMatchOf, isBye, finalStageOf, isPlayoff, isPlayoffStage, markFit, markOk, playoffOf, placeMarks, playoffTeams, tieNotes } from "../src/platform/tournamentRules.ts";
import type { Match, Stage, TieBreak } from "../src/platform/tournamentTypes.ts";

test("marks: 1 to 4 characters, symbols allowed, case kept", () => {
  for (const ok of ["D", "Rd", "/%", "/%Rd", "RDM", "SOUP", "<3", "ÆØ", "x_x", " Rd "]) assert.equal(markOk(ok), true, ok);
  for (const bad of ["", "   ", "ABCDE", "R d", "a\tb", "\u0007x"]) assert.equal(markOk(bad), false, JSON.stringify(bad));
});

test("marks: a character outside the BMP counts as one; the ends are trimmed", () => {
  assert.equal(markOk("Rd\n"), true);
  assert.equal(markOk("𝔸𝔹𝔻𝔼"), true);
  assert.equal(markOk("𝔸𝔹𝔻𝔼𝔽"), false);
});

test("marks: the chip's fit by length", () => {
  assert.equal(markFit("D"), "is-one");
  assert.equal(markFit("Rd"), "");
  assert.equal(markFit("RDM"), "");
  assert.equal(markFit("/%Rd"), "is-long");
});

const team = (id: string) => ({ id, name: id, tag: id.toUpperCase(), colour: "#3d7bff" });

function match(id: string, label: string, a: string | null, b: string | null): Match {
  return {
    id, stageId: "rr", round: 1, label, bestOf: label === "Final" ? 3 : 1, scoreLimit: label === "Playoff" ? 100 : 150, startsAt: null, state: "scheduled",
    a: a ? team(a) : null, b: b ? team(b) : null, placeholderA: null, placeholderB: null, seriesA: 0, seriesB: 0, winner: null, games: []
  };
}

function rr(tieBreak: TieBreak | null, matches: Match[] = []): Stage {
  return { id: "rr", kind: "round_robin", name: "Round robin", state: "done", standings: [], matches, tieBreakNeeded: !!tieBreak?.needsOrganiser, tieBreak };
}

const finalStage = (): Stage => ({ id: "final", kind: "bracket", name: "Final", state: "pending", standings: null, matches: [match("f", "Final", "red", null)], tieBreakNeeded: false });

test("tie: one advanced on head-to-head, two in the playoff", () => {
  const playoff = match("po", "Playoff", "soup", "pdm");
  const stage = rr({ teamIds: ["red", "soup", "pdm"], autoAdvancedId: "red", eliminatedIds: [], playoffMatchId: "po", needsOrganiser: false }, [playoff]);
  const notes = tieNotes(stage);
  assert.deepEqual([...notes.entries()], [["red", "advanced"], ["soup", "playoff"], ["pdm", "playoff"]]);
  assert.deepEqual(playoffTeams(stage), ["soup", "pdm"]);
});

test("tie: four tied, one advanced, the lowest cut, two in the playoff", () => {
  const stage = rr({ teamIds: ["a", "b", "c", "d"], autoAdvancedId: "a", eliminatedIds: ["d"], playoffMatchId: null, needsOrganiser: false });
  assert.deepEqual([...tieNotes(stage).entries()], [["a", "advanced"], ["b", "playoff"], ["c", "playoff"], ["d", "out"]]);
});

test("tie: the playoff's sides decide who plays it once the match has them", () => {
  const playoff = match("po", "Playoff", "b", "c");
  const stage = rr({ teamIds: ["a", "b", "c", "d"], autoAdvancedId: null, eliminatedIds: [], playoffMatchId: "po", needsOrganiser: false });
  // the playoff in a stage of its own: the caller hands every match
  const notes = tieNotes(stage, [playoff]);
  assert.equal(notes.get("b"), "playoff");
  assert.equal(notes.get("c"), "playoff");
  assert.equal(notes.get("a"), "out"); // not in the playoff, not advanced: cut
});

test("tie: equal scores at the cut, the organiser decides", () => {
  const stage = rr({ teamIds: ["pdm", "soup", "wtf"], autoAdvancedId: null, eliminatedIds: [], playoffMatchId: null, needsOrganiser: true });
  assert.deepEqual([...tieNotes(stage).values()], ["tied", "tied", "tied"]);
  assert.deepEqual(playoffTeams(stage), []);
});

test("tie: none sent, no notes", () => {
  assert.equal(tieNotes(rr(null)).size, 0);
});

test("playoff: in the round robin's stage, the final is still the final", () => {
  const e = { stages: [rr(null, [match("po", "Playoff", "soup", "pdm")]), finalStage()] };
  assert.equal(finalMatchOf(e)?.id, "f");
  assert.equal(playoffOf(e)?.id, "po");
});

test("playoff: in a stage of its own before the final", () => {
  const own: Stage = { id: "po-stage", kind: "bracket", name: "Playoff", state: "pending", standings: null, matches: [match("po", "Playoff", "soup", "pdm")], tieBreakNeeded: false };
  const e = { stages: [rr(null), own, finalStage()] };
  assert.equal(isPlayoffStage(own), true);
  assert.equal(finalStageOf(e)?.id, "final");
  assert.equal(finalMatchOf(e)?.id, "f");
  assert.equal(playoffOf(e)?.id, "po");
});

test("playoff: an older platform's tie-break match counts as one", () => {
  assert.equal(isPlayoff({ label: "Tie-break" }), true);
  assert.equal(isPlayoff({ label: "Final" }), false);
  const fin: Stage = { ...finalStage(), matches: [match("tb", "Tie-break", "a", "b"), match("f", "Final", null, null)] };
  assert.equal(finalMatchOf({ stages: [fin] })?.id, "f");
});

test("a bye is a walkover with one team; it and a forfeit closed with no game show no format", () => {
  const bye = { ...match("b1", "Swiss", "A", null), state: "walkover" as const, placeholderB: "Bye", winner: "a" as const };
  const noShow = { ...match("w1", "Quarterfinals", "A", "B"), state: "walkover" as const, winner: "a" as const };
  const played = { ...match("d1", "Quarterfinals", "A", "B"), state: "done" as const, seriesA: 2, winner: "a" as const };
  const forfeitWithGames = { ...match("f1", "Quarterfinals", "A", "B"), state: "forfeit" as const, seriesA: 1, winner: "a" as const };
  assert.deepEqual([bye, noShow, played].map(isBye), [true, false, false]);
  assert.deepEqual([bye, noShow, played, forfeitWithGames].map(closedUnplayed), [true, true, false, false]);
});

test("place marks: Final only once no more than one other team can reach the wins (two places)", () => {
  const row = (teamId: string, won: number, lost: number, rank: number, qualifies: boolean) =>
    ({ teamId, played: won + lost, won, lost, pointsFor: 0, pointsAgainst: 0, diff: 0, rank, qualifies });
  const open = (id: string, a: string, b: string): Match => ({ ...match(id, "Round 3", a, b), state: "scheduled" });
  // after round 2 of 3 with 4 teams: 2-0, 2-0, 0-2, 0-2, one match each to go
  const s: Stage = { ...rr(null, [open("m1", "red", "pdm"), open("m2", "wtf", "soup")]), state: "live",
    standings: [row("red", 2, 0, 1, true), row("pdm", 2, 0, 2, true), row("wtf", 0, 2, 3, false), row("soup", 0, 2, 4, false)] };
  let marks = placeMarks(s);
  assert.equal(marks.get("red"), "in"); // wtf and soup can reach 1 win at most
  assert.equal(marks.get("pdm"), "in");
  // 1-1 at the top with a 1-1 below: not sure yet
  s.standings = [row("red", 1, 1, 1, true), row("pdm", 1, 1, 2, true), row("wtf", 1, 1, 3, false), row("soup", 1, 1, 4, false)];
  marks = placeMarks(s);
  assert.equal(marks.get("red"), "now");
  assert.equal(marks.get("wtf"), undefined);
  // the stage done: the qualifying teams are in
  marks = placeMarks({ ...s, state: "done", matches: [] });
  assert.equal(marks.get("red"), "in");
  // nothing played: no marks
  s.standings = s.standings!.map((r) => ({ ...r, played: 0, won: 0, lost: 0 }));
  assert.equal(placeMarks(s).size, 0);
});
