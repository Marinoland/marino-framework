import assert from "node:assert/strict";
import test from "node:test";
import { assertWorkspaceSize, BINARY_MAX_BYTES, TEXT_MAX_BYTES } from "./workspace-limits.js";

test("text stays at 8 MB and a binary read allows 9 MB", () => {
  assert.throws(
    () => assertWorkspaceSize(TEXT_MAX_BYTES + 1, false),
    /File is larger than 8 MB\./,
  );
  assert.throws(
    () => assertWorkspaceSize(9 * 1024 * 1024, false),
    /File is larger than 8 MB\./,
  );
  assert.doesNotThrow(() => assertWorkspaceSize(9 * 1024 * 1024, true));
  assert.doesNotThrow(() => assertWorkspaceSize(BINARY_MAX_BYTES, true));
  assert.throws(
    () => assertWorkspaceSize(BINARY_MAX_BYTES + 1, true),
    /File is larger than 64 MB\./,
  );
});
