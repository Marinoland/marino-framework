import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const native = path.join(path.dirname(fileURLToPath(import.meta.url)), "bin", "world-fixture.dll");

function run(objects, steps = []) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-ribbons-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { "test.scene": { objects } }, scene: "test.scene", steps }));
    return spawnSync("dotnet", [native, fixture], { encoding: "utf8" });
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function calls(result, prefix) {
  assert.equal(result.status, 0, result.stderr);
  return JSON.parse(result.stdout).calls.filter(value => value.startsWith(prefix))
    .map(value => JSON.parse(value.slice(prefix.length)));
}

function near(actual, expected) {
  assert.ok(Math.abs(actual - expected) < 1e-8, `${actual} != ${expected}`);
}

test("line points follow 3D transforms and adjacent segments share mitered edges", () => {
  const result = run([{
    id: "line", x: 10, y: 20, rotationZ: 90, scaleX: 2, scaleY: 3,
    components: [{ type: "line", width: 2, points: [{ x: 1, y: 2 }, { x: 2, y: 1 }, { x: 3, y: 2 }] }],
  }], [{ op: "ribbonDraw", id: "line" }, { op: "capture" }]);
  const segments = calls(result, "ribbonDraw:")[0];
  assert.equal(segments.length, 2);
  near(segments[0].x + segments[0].down[0] / 2, 4);
  near(segments[0].y + segments[0].down[1] / 2, 22);
  near(segments[0].x + segments[0].right[0] + segments[0].endDown[0] / 2, 7);
  near(segments[0].y + segments[0].right[1] + segments[0].endDown[1] / 2, 24);
  for (let axis = 0; axis < 3; axis++) {
    near(segments[0].endDown[axis], segments[1].down[axis]);
    near([segments[0].x, segments[0].y, segments[0].z][axis] + segments[0].right[axis],
      [segments[1].x, segments[1].y, segments[1].z][axis]);
  }
  const fields = calls(result, "capture:")[0].nodes[0].components[0].fields;
  assert.equal(fields.width, 2);
  assert.deepEqual(fields.points[0], { x: 1, y: 2, z: 0 });
});

test("trails sample each unpaused frame, respect lifetime and preserve samples across apply", () => {
  const snapshot = { nodes: [{ id: "trail", x: 3, y: 0, z: 0, rotation: 0, rotationX: 0, rotationY: 0,
    rotationZ: 0, components: [{ index: 0, fields: { length: 2, width: 1, time: 0.15, color: "#ffffff" } }] }] };
  const result = run([{ id: "trail", components: [{ type: "trail", length: 2, width: 1, time: 0.15 }] }], [
    { op: "frame", dt: 0.1 }, { op: "set", id: "trail", fields: { x: 3 } }, { op: "frame", dt: 0.1 },
    { op: "trailSamples", id: "trail" }, { op: "apply", value: snapshot },
    { op: "trailSamples", id: "trail" }, { op: "ribbonDraw", id: "trail" },
    { op: "pause", paused: true }, { op: "frame", dt: 0.1 }, { op: "trailSamples", id: "trail" },
    { op: "pause", paused: false }, { op: "set", id: "trail", fields: { x: 6 } },
    { op: "frame", dt: 0.1 }, { op: "trailSamples", id: "trail" },
  ]);
  const samples = calls(result, "trailSamples:");
  assert.deepEqual(samples[0].map(point => point.x), [0, 3]);
  assert.deepEqual(samples[1], samples[0]);
  assert.deepEqual(samples[2], samples[0]);
  assert.deepEqual(samples[3].map(point => point.x), [3, 6]);
  assert.equal(calls(result, "ribbonDraw:")[0].length, 1);
});

test("invalid line and trail definitions are rejected", () => {
  for (const [component, message] of [
    [{ type: "line", points: [{ x: 1 }] }, "line needs at least two points."],
    [{ type: "line", points: [{}, 2] }, "a line point must be an object."],
    [{ type: "trail", length: 0 }, "length must be greater than 0."],
  ]) {
    const result = run([{ id: "bad", components: [component] }]);
    assert.notEqual(result.status, 0);
    assert.match(result.stderr, new RegExp(message.replaceAll(".", "\\.")));
  }
});

test("duplicate points are ignored and camera masks hide ribbons", () => {
  const result = run([
    { id: "camera", x: 0, y: 0, z: 10, components: [{ type: "camera", mask: 1 }] },
    { id: "visible", components: [{ type: "line", points: [{ x: 0 }, { x: 0 }, { x: 2 }, { x: 2, y: 2 }] }] },
    { id: "hidden", layer: 1, components: [{ type: "line", points: [{ x: 0 }, { x: 2 }] }] },
  ], [{ op: "ribbonDraw", id: "visible" }, { op: "ribbonDraw", id: "hidden" }]);
  const ribbons = calls(result, "ribbonDraw:");
  assert.equal(ribbons[0].length, 2);
  assert.deepEqual(ribbons[1], []);
  for (let axis = 0; axis < 3; axis++)
    near(ribbons[0][0].endDown[axis], ribbons[0][1].down[axis]);
});

test("expired samples disappear independently of the point limit", () => {
  const result = run([{ id: "trail", components: [{ type: "trail", length: 10, time: 0.05 }] }], [
    { op: "frame", dt: 0.1 }, { op: "set", id: "trail", fields: { x: 2 } },
    { op: "frame", dt: 0.1 }, { op: "trailSamples", id: "trail" }, { op: "ribbonDraw", id: "trail" },
  ]);
  assert.deepEqual(calls(result, "trailSamples:")[0].map(point => point.x), [2]);
  assert.deepEqual(calls(result, "ribbonDraw:")[0], []);
});
