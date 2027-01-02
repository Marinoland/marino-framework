import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = process.env.MARINO_WORLD_FIXTURE || path.join(here, "..", "build", "world-fixture");
const files = {
  "test.scene": { objects: [{ id: "hero", x: 1, components: [
    { type: "sprite", width: 10, height: 20, color: "#ff0000" },
    { type: "script", update: { function: "tick" }, fields: { score: 3 } },
  ] }] },
};

function run(steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-capture-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps }));
    return JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

const capture = (result) => JSON.parse(result.calls.find((call) => call.startsWith("capture:")).slice(8));

test("capture matches Web and round-trips onto a fresh load", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-capture-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps: [{ op: "capture" }] }));
    const actual = WorkerCall(native, fixture);
    const expected = WorkerCall(process.execPath, fixture, [web]);
    const saved = capture(actual);
    assert.deepEqual(saved, capture(expected));
    const restored = capture(run([{ op: "apply", value: saved }, { op: "capture" }]));
    assert.deepEqual(restored, saved);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

function WorkerCall(command, fixture, leading = []) {
  return JSON.parse(execFileSync(command, [...leading, fixture], { encoding: "utf8" }));
}

test("a bad snapshot field throws and writes nothing", () => {
  const saved = capture(run([{ op: "capture" }]));
  saved.nodes[0].x = 9;
  saved.nodes[0].components[0].fields.width = "wide";
  const result = run([{ op: "tryApply", value: saved }, { op: "capture" }]);
  assert.match(result.calls[0], /^applyError:/);
  assert.equal(result.nodes[0].x, 1);
  assert.equal(capture(result).nodes[0].x, 1);
});
