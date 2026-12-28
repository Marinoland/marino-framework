import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));

test("animators load referenced clips from embedded resources on demand", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-clip-"));
  const fixture = path.join(dir, "test.json");
  try {
    const source = path.resolve(here, "..", "..", "web", "fixtures", "animator-state.json");
    const document = JSON.parse(readFileSync(source, "utf8"));
    document.deferClips = true;
    writeFileSync(fixture, JSON.stringify(document));
    const result = JSON.parse(execFileSync("dotnet", [path.join(here, "bin", "world-fixture.dll"), fixture],
      { encoding: "utf8" }));
    assert.ok(Math.abs(result.nodes[0].x - 0.16) < 1e-8);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
