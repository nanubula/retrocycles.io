import test from "node:test";
import assert from "node:assert/strict";
import { newsDefault } from "../src/platform/newsDefault.ts";
import type { PlatformState } from "../src/platform/types.ts";

const withGa = (consentRequired: boolean) =>
  ({ mode: "platform", apiUrl: "https://api.example", config: { googleAnalytics: { measurementId: "G-TEST", consentRequired } }, user: null }) as unknown as PlatformState;

test("the news box starts checked where no consent is needed first", () => {
  assert.equal(newsDefault(withGa(false)), true);
});

test("the news box starts unchecked in the EEA, the UK, Switzerland or an unknown country", () => {
  assert.equal(newsDefault(withGa(true)), false);
});

test("the news box starts unchecked when the platform says nothing about the region", () => {
  const noGa = { mode: "platform", apiUrl: "https://api.example", config: {}, user: null } as unknown as PlatformState;
  assert.equal(newsDefault(noGa), false);
  assert.equal(newsDefault({ mode: "loading" } as PlatformState), false);
});
