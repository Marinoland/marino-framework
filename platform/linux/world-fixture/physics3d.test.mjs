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

function meshBytes(points = [0, 0, 0, 1, 0, 0, 0, 0, 1]) {
  const header = Buffer.alloc(24);
  header.write("MMSH", 0, "ascii");
  header.writeUInt32LE(1, 4);
  header.writeUInt32LE(3, 8);
  header.writeUInt32LE(3, 12);
  header.writeUInt32LE(0, 16);
  const values = points;
  const body = Buffer.alloc(3 * 20 + 6);
  for (let i = 0; i < values.length; i += 1) {
    body.writeFloatLE(values[i], Math.floor(i / 3) * 20 + (i % 3) * 4);
  }
  body.writeUInt16LE(0, 60);
  body.writeUInt16LE(1, 62);
  body.writeUInt16LE(2, 64);
  return Buffer.concat([header, body]);
}

function run(fixture) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics3d-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify(fixture));
    return {
      web: JSON.parse(execFileSync(process.execPath, [web, file], { encoding: "utf8" })),
      native: JSON.parse(execFileSync(native, [file], { encoding: "utf8" })),
    };
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("3D bodies, character movement, rays, and mesh colliders match Web", () => {
  const frames = Array.from({ length: 80 }, () => ({ op: "frame", dt: 0.02 }));
  const result = run({
    files: {
      "test.scene": {
        objects: [
          {
            id: "ball",
            x: 0,
            y: 4,
            z: 0,
            components: [
              { type: "body3d", motion: "dynamic", mass: 1 },
              { type: "sphere3d", radius: 0.5 },
              { type: "material3d", bounce: 0, friction: 0.2 },
            ],
          },
          {
            id: "floor",
            x: 0,
            y: -0.5,
            z: 0,
            components: [
              { type: "body3d", motion: "static" },
              { type: "box3d", width: 10, height: 1, depth: 10 },
            ],
          },
          {
            id: "wall",
            x: 2,
            y: 1,
            z: 0,
            components: [
              { type: "body3d", motion: "static" },
              { type: "box3d", width: 1, height: 2, depth: 4 },
            ],
          },
          {
            id: "hero",
            x: 0,
            y: 1,
            z: 0,
            components: [
              { type: "character3d", radius: 0.4, height: 2 },
            ],
          },
          {
            id: "tri",
            x: 0,
            y: 0,
            z: 0,
            components: [
              { type: "body3d", motion: "static" },
              { type: "mesh3d", mesh: "tri.mesh" },
            ],
          },
          {
            id: "roof",
            x: 0,
            y: 0,
            z: 0,
            components: [
              { type: "body3d", motion: "static" },
              { type: "terrain", mesh: "roof.mesh" },
            ],
          },
        ],
      },
    },
    binaryFiles: {
      "tri.mesh": meshBytes().toString("base64"),
      "roof.mesh": meshBytes([3, 3, 0, 4, 3, 0, 3, 3, 1]).toString("base64"),
    },
    scene: "test.scene",
    steps: [
      ...frames,
      { op: "bodyState3d", id: "ball" },
      { op: "setVelocity3d", id: "ball", vx: 1, vy: 2, vz: 3 },
      { op: "bodyState3d", id: "ball" },
      { op: "move3d", id: "hero", dx: 5, dy: -1, dz: 0 },
      { op: "raycast3d", origin: { x: 0, y: 4, z: 0 }, direction: { x: 0, y: -1, z: 0 } },
      { op: "raycast3d", origin: { x: 0.2, y: 2, z: 0.2 }, direction: { x: 0, y: -1, z: 0 } },
      { op: "raycast3d", origin: { x: 3.8, y: 5, z: 0.1 }, direction: { x: 0, y: -1, z: 0 } },
      { op: "move3d", id: "hero", dx: 0, dy: -2, dz: 0 },
    ],
  });
  assert.deepEqual(result.native.calls, result.web.calls);
  assert.ok(result.native.calls.some((call) => call.startsWith('raycast3d:{"id":"roof"')), "terrain raycast hit");
  const ball = result.native.nodes.find((node) => node.id === "ball");
  assert.ok(Math.abs(ball.y - 0.5) < 1e-3, `ball y ${ball.y}`);
});

test("mesh3d rejects a dynamic body", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics3d-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({
      files: {
        "test.scene": {
          objects: [{
            id: "tri",
            components: [
              { type: "body3d", motion: "dynamic" },
              { type: "mesh3d", mesh: "tri.mesh" },
            ],
          }],
        },
      },
      binaryFiles: {
      "tri.mesh": meshBytes().toString("base64"),
      "roof.mesh": meshBytes([3, 3, 0, 4, 3, 0, 3, 3, 1]).toString("base64"),
    },
      scene: "test.scene",
      steps: [],
    }));
    assert.throws(() => execFileSync(native, [file], { encoding: "utf8", stdio: "pipe" }),
      (error) => String(error.stderr).includes("mesh3d requires a static body."));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
