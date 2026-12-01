// A line the page says over a desktop game goes to the game's console as one line (aa/host/interface.ts).
import { test } from "node:test";
import assert from "node:assert/strict";
import { consoleLineOf } from "../src/aa/host/interface.ts";

test("consoleLineOf: one line, control characters as blanks", () => {
  assert.equal(consoleLineOf("Message from Cycler42: hi"), "Message from Cycler42: hi");
  assert.equal(consoleLineOf("Message from Cycler42: one\nWarning from the staff: two"), "Message from Cycler42: one Warning from the staff: two");
  assert.equal(consoleLineOf("a\r\n\tb\u007f"), "a b");
  assert.equal(consoleLineOf("\n"), "");
});
