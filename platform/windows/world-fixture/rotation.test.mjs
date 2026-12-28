import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const native = path.join(path.dirname(fileURLToPath(import.meta.url)), "bin", "world-fixture.dll");
function run(objects, steps = []) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-rotation-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({ files: { "test.scene": { objects } }, scene: "test.scene", steps }));
    return JSON.parse(execFileSync("dotnet", [native, file], {
      encoding: "utf8", stdio: ["ignore", "pipe", "pipe"],
    }));
  } finally { rmSync(dir, { recursive: true, force: true }); }
}

function near(actual, expected) {
  assert.ok(Math.abs(actual - expected) < 1e-8, `${actual} != ${expected}`);
}

test("2D parent rotations rotate scaled offsets clockwise without changing their length", () => {
  for (const degrees of [45, 90, 135, 225, -90]) {
    const result = run([{ id: "parent", x: 10, y: 20, rotation: degrees, scaleX: 2, scaleY: 3,
      components: [{ type: "sprite", enabled: false }], children: [
        { id: "child", x: 1, y: 2, components: [{ type: "sprite" }] },
      ] }]);
    const child = result.nodes.find(node => node.id === "child");
    const radians = degrees * Math.PI / 180;
    near(child.x, 10 + 2 * Math.cos(radians) - 6 * Math.sin(radians));
    near(child.y, 20 + 2 * Math.sin(radians) + 6 * Math.cos(radians));
    near(Math.hypot(child.x - 10, child.y - 20), Math.hypot(2, 6));
  }
});

test("keepWorld reparents and detaches at formerly singular rotations", () => {
  for (const degrees of [45, 135, 225, 315, -45]) {
    const result = run([
      { id: "parent", x: 5, y: 6, rotation: degrees, scaleX: 2, scaleY: 3,
        components: [{ type: "sprite", enabled: false }] },
      { id: "child", x: 13, y: 17, components: [{ type: "sprite" }] },
    ], [{ op: "set", id: "child", fields: { parent: "parent", keepWorld: true } },
      { op: "capture" }, { op: "set", id: "child", fields: { parent: "", keepWorld: true } },
      { op: "capture" }]);
    const first = JSON.parse(result.calls[0].slice(8)).nodes.find(node => node.id === "child");
    const radians = degrees * Math.PI / 180;
    near(first.x, (8 * Math.cos(radians) + 11 * Math.sin(radians)) / 2);
    near(first.y, (-8 * Math.sin(radians) + 11 * Math.cos(radians)) / 3);
    const detached = result.nodes.find(node => node.id === "child");
    assert.equal(detached.parent, "");
    near(detached.x, 13);
    near(detached.y, 17);
  }
});

test("nested 2D rotations and explicit pose overrides remain consistent", () => {
  const result = run([
    { id: "root", x: 2, y: 3, rotation: 90, components: [{ type: "sprite", enabled: false }],
      children: [{ id: "middle", x: 1, rotation: 45, components: [{ type: "sprite", enabled: false }],
        children: [{ id: "child", x: 2, components: [{ type: "sprite" }] }] }] },
    { id: "other", x: 7, y: 8, rotation: 45, components: [{ type: "sprite", enabled: false }] },
  ], [{ op: "set", id: "child", fields: { parent: "other", keepWorld: true, x: 4 } }, { op: "capture" }]);
  const child = result.nodes.find(node => node.id === "child");
  const saved = JSON.parse(result.calls[0].slice(8)).nodes.find(node => node.id === "child");
  assert.equal(saved.x, 4);
  const originalY = 4 + Math.sqrt(2);
  const expectedLocalY = (-(2 - Math.sqrt(2) - 7) + (originalY - 8)) / Math.sqrt(2);
  near(saved.y, expectedLocalY);
  near(child.x, 7 + (4 - expectedLocalY) / Math.sqrt(2));
  near(child.y, 8 + (4 + expectedLocalY) / Math.sqrt(2));
});
