import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));

function run(projection, size, fov, objects, steps, sceneCamera = false) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-android-projection-"));
  const fixture = path.join(dir, "test.json");
  try {
    const camera = { projection, size, fov, targetX: 480, targetY: 270, targetZ: 0 };
    const scene = sceneCamera
      ? { camera: { ...camera, x: 480, y: 270, z: 10 }, objects }
      : { objects: [
        { id: "camera", x: 480, y: 270, z: 10, components: [{ type: "camera", ...camera }] },
        ...objects,
      ] };
    writeFileSync(fixture, JSON.stringify({ files: { "ui/test.scene": scene }, scene: "ui/test.scene", steps }));
    return JSON.parse(execFileSync(path.join(here, "world-fixture"), [fixture], { encoding: "utf8" })).calls;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("orthographic cameras project world sprites and preserve screen sprites", () => {
  const calls = run("orthographic", 270, 45, [
    { id: "player", x: 480, y: 270, components: [{ type: "sprite", space: "world", width: 28, height: 28 }] },
    { id: "corner", x: 0, y: 540, components: [{ type: "sprite", space: "world", width: 10, height: 20 }] },
    { id: "hud", x: 100, y: 200, components: [{ type: "sprite", width: 30, height: 40 }] },
  ], [
    { op: "project", id: "player", width: 960, height: 540 },
    { op: "project", id: "corner", width: 960, height: 540 },
    { op: "project", id: "hud", width: 960, height: 540 },
    { op: "project", id: "player", width: 1920, height: 1080 },
  ]);
  assert.deepEqual(calls, [
    "project:player:480:270:28:28", "project:corner:0:0:10:20",
    "project:hud:100:200:30:40", "project:player:960:540:56:56",
  ]);
});

test("scene-level camera projection and size are preserved", () => {
  const calls = run("orthographic", 270, 45, [
    { id: "player", x: 480, y: 270, components: [{ type: "sprite", space: "world", width: 28, height: 28 }] },
  ], [{ op: "project", id: "player", width: 960, height: 540 }], true);
  assert.deepEqual(calls, ["project:player:480:270:28:28"]);
});

test("perspective world sprites scale with depth and disappear behind the camera", () => {
  const calls = run("perspective", 5, 90, [
    { id: "near", x: 480, y: 270, components: [{ type: "sprite", space: "world", width: 2, height: 2 }] },
    { id: "far", x: 480, y: 270, z: -10, components: [{ type: "sprite", space: "world", width: 2, height: 2 }] },
    { id: "behind", x: 480, y: 270, z: 11, components: [{ type: "sprite", space: "world" }] },
  ], [
    { op: "project", id: "near", width: 960, height: 540 },
    { op: "project", id: "far", width: 960, height: 540 },
    { op: "project", id: "behind", width: 960, height: 540 },
  ]);
  const near = calls[0].split(":").slice(2).map(Number);
  const far = calls[1].split(":").slice(2).map(Number);
  assert.ok(Math.abs(near[0] - 480) < 1e-8 && Math.abs(near[1] - 270) < 1e-8);
  assert.ok(Math.abs(near[2] - 54) < 1e-8);
  assert.ok(Math.abs(far[2] - 27) < 1e-8);
  assert.equal(calls[2], "project:behind:hidden");
});
