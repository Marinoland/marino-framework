import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "bin", "world-fixture.dll");

function run(objects, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-parallax-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { "test.scene": { objects } }, scene: "test.scene", steps }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    const actual = JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    for (let i = 0; i < actual.nodes.length; i++) {
      assert.equal(actual.nodes[i].id, expected.nodes[i].id);
      for (const axis of ["x", "y", "z"])
        assert.ok(Math.abs(actual.nodes[i][axis] - expected.nodes[i][axis]) < 1e-8);
    }
    return actual.nodes;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("parallax tracks the active camera after its first frame on all axes", () => {
  const nodes = run([
    { id: "eye", components: [{ type: "camera" }] },
    { id: "hill", components: [{ type: "parallax", factorX: 0.5, factorY: 0, factorZ: 1.5 }] },
    { id: "disabled", components: [{ type: "parallax", factorX: 0, enabled: false }] },
  ], [
    { op: "frame", dt: 0.02 },
    { op: "set", id: "eye", fields: { x: 10, y: 4, z: 2 } },
    { op: "frame", dt: 0.02 },
  ]);
  const hill = nodes.find(node => node.id === "hill");
  assert.equal(hill.x, 5);
  assert.equal(hill.y, 4);
  assert.equal(hill.z, -1);
  assert.equal(nodes.find(node => node.id === "disabled").x, 0);
});

test("parallax waits during pause and applies to a child local pose", () => {
  const nodes = run([
    { id: "eye", components: [{ type: "camera" }] },
    { id: "parent", x: 3, components: [{ type: "sprite" }], children: [
      { id: "child", x: 1, components: [{ type: "parallax", factorX: 0 }] },
    ] },
  ], [
    { op: "frame", dt: 0.02 },
    { op: "pause", paused: true },
    { op: "set", id: "eye", fields: { x: 8 } },
    { op: "frame", dt: 0.02 },
    { op: "pause", paused: false },
    { op: "frame", dt: 0.02 },
  ]);
  assert.equal(nodes.find(node => node.id === "child").x, 12);
});
