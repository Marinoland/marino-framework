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
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-follow-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { "ui/test.scene": { objects } }, scene: "ui/test.scene", steps }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    const actual = JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    assert.equal(actual.nodes.length, expected.nodes.length);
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

test("follow cameras smoothly track targets with dead zones", () => {
  const nodes = run([
    { id: "target", components: [{ type: "sprite" }] },
    { id: "cam", components: [{ type: "camera" }, { type: "follow", target: "target", smooth: 0.15, deadX: 2, deadY: 1 }] },
  ], [
    { op: "set", id: "target", fields: { x: 10, y: 1 } },
    ...Array.from({ length: 3 }, () => ({ op: "frame", dt: 0.05 })),
  ]);
  const camera = nodes.find(node => node.id === "cam");
  assert.ok(camera.x > 3 && camera.x < 6);
  assert.equal(camera.y, 0);
});

test("disabled and parented followers leave their poses unchanged", () => {
  const nodes = run([
    { id: "target", x: 10, components: [{ type: "sprite" }] },
    { id: "disabled", components: [{ type: "follow", target: "target", enabled: false }] },
    { id: "parent", x: 2, components: [{ type: "sprite" }], children: [
      { id: "child", x: 1, components: [{ type: "follow", target: "target" }] },
    ] },
  ], [{ op: "frame", dt: 0.05 }]);
  assert.equal(nodes.find(node => node.id === "disabled").x, 0);
  assert.equal(nodes.find(node => node.id === "child").x, 3);
});
