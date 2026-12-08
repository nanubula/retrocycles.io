// Free-agent Fortress roles (src/platform/tournamentTypes.ts): the roles from an older API's single role, and the
// single role an older API reads.
import { test } from "node:test";
import assert from "node:assert/strict";
import { legacyRole, rolesOf, savedRoles } from "../src/platform/tournamentTypes.ts";

test("the roles come from the API, else from the old single role", () => {
  assert.deepEqual(rolesOf({ id: "a", name: "A", roles: ["wing", "sweep"], role: "either", checkedIn: false }), ["wing", "sweep"]);
  assert.deepEqual(rolesOf({ id: "a", name: "A", roles: [], role: "attack", checkedIn: false }), []);
  assert.deepEqual(rolesOf({ id: "a", name: "A", role: "attack", checkedIn: false }), ["center", "wing"]);
  assert.deepEqual(rolesOf({ id: "a", name: "A", role: "defence", checkedIn: false }), ["sweep", "defense"]);
  assert.deepEqual(rolesOf({ id: "a", name: "A", role: "either", checkedIn: false }), []);
});

test("the old single role for a set of roles", () => {
  assert.equal(legacyRole([]), "either");
  assert.equal(legacyRole(["center"]), "attack");
  assert.equal(legacyRole(["center", "wing"]), "attack");
  assert.equal(legacyRole(["sweep", "defense"]), "defence");
  assert.equal(legacyRole(["wing", "sweep"]), "either");
});

test("the sheet opens with my saved roles, known ones in order", () => {
  assert.deepEqual(savedRoles({ freeAgentRoles: ["sweep", "center"] }), ["center", "sweep"]);
  assert.deepEqual(savedRoles({ freeAgentRoles: [] }), []);
  assert.deepEqual(savedRoles({ freeAgentRoles: null }), []);
  assert.deepEqual(savedRoles({}), []);
  assert.deepEqual(savedRoles(null), []);
  assert.deepEqual(savedRoles({ freeAgentRoles: ["goalie", "wing"] as never }), ["wing"]);
});
