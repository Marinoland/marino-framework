import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = process.env.MARINO_WORLD_FIXTURE || path.resolve(here, "..", "build", "world-fixture");

test("stats on an empty scene matches Web", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-stats-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "test.scene": { objects: [] } },
      scene: "test.scene",
      steps: [{ op: "stats" }],
    }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("stats groups adjacent sprites by image like Web", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-stats-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: {
        "test.scene": {
          objects: [
            { id: "a1", components: [{ type: "sprite", image: "a.png" }] },
            { id: "a2", components: [{ type: "sprite", image: "a.png" }] },
            { id: "b1", components: [{ type: "sprite", image: "b.png" }] },
            { id: "a3", components: [{ type: "sprite", image: "a.png" }] },
            { id: "m1", components: [{ type: "mesh", shape: "box" }] },
          ],
        },
      },
      scene: "test.scene",
      steps: [{ op: "stats" }],
    }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
