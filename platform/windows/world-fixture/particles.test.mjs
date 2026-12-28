import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "bin", "world-fixture.dll");

function run(component, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-particles-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "ui/test.scene": { objects: [
        { id: "sparks", x: 10, y: 20, components: [component] },
      ] } },
      scene: "ui/test.scene", steps,
    }));
    const oracle = spawnSync(process.execPath, [web, fixture], { encoding: "utf8" });
    const actual = spawnSync("dotnet", [native, fixture], { encoding: "utf8" });
    assert.equal(oracle.status, 0, oracle.stderr);
    assert.equal(actual.status, 0, actual.stderr);
    const expected = JSON.parse(oracle.stdout);
    const result = JSON.parse(actual.stdout);
    assert.deepEqual(result.calls, expected.calls);
    return result.calls;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("burst particles obey capacity, move in fixed steps, and expire", () => {
  const calls = run(
    { type: "particles", speed: 100, life: 0.05, size: 7, sizeEnd: 7, max: 3 },
    [
      { op: "emit", id: "sparks", count: 5 },
      { op: "particles", id: "sparks" },
      { op: "frame", dt: 0.04 },
      { op: "particles", id: "sparks" },
      { op: "frame", dt: 0.02 },
      { op: "particles", id: "sparks" },
    ],
  );
  assert.deepEqual(calls, [
    "particle:sparks:10:20:7", "particle:sparks:10:20:7", "particle:sparks:10:20:7",
    "particle:sparks:14:20:7", "particle:sparks:14:20:7", "particle:sparks:14:20:7",
  ]);
});

test("continuous emitters accumulate fractional emission at fixed timestep", () => {
  const calls = run(
    { type: "particles", rate: 50, speed: 100, life: 1, size: 3, sizeEnd: 3 },
    [{ op: "frame", dt: 0.04 }, { op: "particles", id: "sparks" }],
  );
  assert.deepEqual(calls, ["particle:sparks:14:20:3", "particle:sparks:12:20:3"]);
});

test("inactive emitters retain particles without advancing them", () => {
  const calls = run(
    { type: "particles", speed: 100, life: 0.05 },
    [
      { op: "emit", id: "sparks", count: 1 },
      { op: "set", id: "sparks", fields: { enabled: false } },
      { op: "frame", dt: 0.08 },
      { op: "particles", id: "sparks" },
      { op: "set", id: "sparks", fields: { enabled: true } },
      { op: "particles", id: "sparks" },
    ],
  );
  assert.deepEqual(calls, ["particle:sparks:10:20:8"]);
});
