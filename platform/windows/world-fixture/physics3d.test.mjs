import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = process.env.MARINO_WORLD_FIXTURE || path.join(here, "bin", "world-fixture.dll");
const frame = { op: "frame", dt: 0.02 };
const floor = { id: "floor", y: -0.5, components: [
  { type: "body3d", motion: "static" }, { type: "box3d", width: 10, height: 1, depth: 10 },
] };

function run(objects, steps, compare = true) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics3d-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { "ui/test.scene": { objects } }, scene: "ui/test.scene", steps }));
    const actual = JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8" }));
    if (compare) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
      assert.equal(actual.calls.length, expected.calls.length);
      for (let i = 0; i < actual.calls.length; i++) {
        if (!actual.calls[i].startsWith("raycast3d:") || actual.calls[i].endsWith("null")) {
          assert.equal(actual.calls[i], expected.calls[i]);
          continue;
        }
        const hit = JSON.parse(actual.calls[i].slice("raycast3d:".length));
        const oracle = JSON.parse(expected.calls[i].slice("raycast3d:".length));
        assert.equal(hit.id, oracle.id);
        for (const key of ["x", "y", "z", "nx", "ny", "nz", "distance"])
          assert.ok(Math.abs(hit[key] - oracle[key]) < 1e-8, `${key}: ${hit[key]} vs ${oracle[key]}`);
      }
      assert.equal(actual.nodes.length, expected.nodes.length);
      for (let i = 0; i < actual.nodes.length; i++) {
        assert.equal(actual.nodes[i].id, expected.nodes[i].id);
        for (const axis of ["x", "y", "z"])
          assert.ok(Math.abs(actual.nodes[i][axis] - expected.nodes[i][axis]) < 1e-8);
      }
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("a dynamic 3D sphere falls and rests on a static floor", () => {
  const result = run([
    { id: "ball", y: 4, components: [{ type: "body3d" }, { type: "sphere3d", radius: 0.5 }] },
    floor,
  ], Array(80).fill(frame));
  assert.ok(Math.abs(result.nodes[0].y - 0.5) < 1e-3);
});

test("3D rays return the closest box or sphere and respect layers", () => {
  const result = run([
    { id: "ball", x: 5, layer: 2, components: [{ type: "body3d", motion: "static" }, { type: "sphere3d", radius: 1 }] },
    { id: "box", x: 10, layer: 3, components: [{ type: "body3d", motion: "static" }, { type: "box3d", width: 2, height: 2, depth: 2 }] },
  ], [
    { op: "raycast3d", origin: { x: 0, y: 0, z: 0 }, direction: { x: 2, y: 0, z: 0 } },
    { op: "raycast3d", origin: { x: 0, y: 0, z: 0 }, direction: { x: 1, y: 0, z: 0 }, mask: 8 },
    { op: "raycast3d", origin: { x: 0, y: 0, z: 0 }, direction: { x: 0, y: 0, z: 0 } },
  ]);
  assert.equal(JSON.parse(result.calls[0].slice(10)).distance, 4);
  assert.equal(JSON.parse(result.calls[1].slice(10)).id, "box");
  assert.equal(result.calls[2], "raycast3d:null");
});

test("3D characters slide against walls and land on the floor", () => {
  const result = run([
    { id: "hero", y: 1, components: [{ type: "character3d" }] },
    floor,
    { id: "wall", x: 2, y: 1, components: [
      { type: "body3d", motion: "static" }, { type: "box3d", width: 1, height: 2, depth: 4 },
    ] },
  ], [{ op: "move3d", id: "hero", dx: 5, dy: -1, dz: 0 }]);
  assert.equal(result.calls[0], "move3d:hero:true");
  assert.ok(Math.abs(result.nodes[0].x - 1.1) < 1e-8);
  assert.equal(result.nodes[0].y, 1);
});

test("3D characters step onto low obstacles but not tall ones or through ceilings", () => {
  const hero = { id: "hero", y: 1, components: [{ type: "character3d" }] };
  const obstacle = (height, axis = "x") => ({
    id: "curb", [axis]: 1, y: height / 2, components: [
      { type: "body3d", motion: "static" }, { type: "box3d", width: 1, height, depth: 1 },
    ],
  });
  const ceiling = { id: "ceiling", y: 2.2, components: [
    { type: "body3d", motion: "static" }, { type: "box3d", width: 3, height: 0.2, depth: 3 },
  ] };
  const move = (objects, axis = "x") => run([hero, floor, ...objects], [
    { op: "move3d", id: "hero", dx: axis === "x" ? 1 : 0, dy: -0.5, dz: axis === "z" ? 1 : 0 },
  ], false).nodes.find(node => node.id === "hero");
  for (const axis of ["x", "z"]) {
    const stepped = move([obstacle(0.3, axis)], axis);
    assert.ok(Math.abs(stepped[axis] - 1) < 1e-8);
    assert.ok(Math.abs(stepped.y - 1.3) < 1e-8);
  }
  for (const objects of [[obstacle(0.5)], [obstacle(0.3), ceiling]]) {
    const blocked = move(objects);
    assert.ok(Math.abs(blocked.x - 0.1) < 1e-8);
    assert.ok(Math.abs(blocked.y - 1) < 1e-8);
  }
});

test("dynamic boxes and capsules settle on static boxes", () => {
  const result = run([
    { id: "crate", x: -2, y: 4, components: [{ type: "body3d" }, { type: "box3d" }] },
    { id: "capsule", x: 2, y: 4, components: [{ type: "body3d" }, { type: "capsule3d" }] },
    floor,
  ], Array(80).fill(frame), false);
  assert.ok(Math.abs(result.nodes[0].y - 0.5) < 1e-3);
  assert.ok(Math.abs(result.nodes[1].y - 1) < 1e-3);
});

test("spheres and capsules separate correctly, including a sphere inside a box", () => {
  const result = run([
    { id: "sphere", y: 10, components: [{ type: "body3d", gravityScale: 0 }, { type: "sphere3d", radius: 1 }] },
    { id: "capsule-fixed", x: 1.5, y: 10, components: [
      { type: "body3d", motion: "static" }, { type: "capsule3d", radius: 1, height: 4 },
    ] },
    { id: "capsule-moving", x: 10, y: 10, components: [
      { type: "body3d", gravityScale: 0 }, { type: "capsule3d", radius: 0.5, height: 2 },
    ] },
    { id: "capsule-wall", x: 10.8, y: 10, components: [
      { type: "body3d", motion: "static" }, { type: "capsule3d", radius: 0.5, height: 2 },
    ] },
    { id: "inside", x: 20, y: 10, components: [{ type: "body3d", gravityScale: 0 }, { type: "sphere3d", radius: 0.5 }] },
    { id: "box", x: 20, y: 10, components: [
      { type: "body3d", motion: "static" }, { type: "box3d", width: 2, height: 2, depth: 2 },
    ] },
  ], [frame], false);
  const position = id => result.nodes.find(node => node.id === id).x;
  assert.ok(Math.abs(position("sphere") + 0.5) < 1e-8);
  assert.ok(Math.abs(position("capsule-moving") - 9.8) < 1e-8);
  assert.ok(Math.abs(position("inside") - 18.5) < 1e-8);
});

test("a gravity-enabled character lands without an attached body", () => {
  const result = run([
    { id: "hero", y: 4, components: [{ type: "character3d", gravity: true }] },
    floor,
  ], Array(80).fill(frame));
  assert.ok(Math.abs(result.nodes[0].y - 1) < 1e-3);
});

test("a node cannot have both 2D and 3D bodies", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics3d-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { "ui/test.scene": { objects: [
      { id: "bad", components: [{ type: "body2d" }, { type: "circle2d" }, { type: "body3d" }] },
    ] } }, scene: "ui/test.scene" }));
    for (const [command, args] of [[process.execPath, [web, fixture]], ["dotnet", [native, fixture]]]) {
      assert.throws(() => execFileSync(command, args, { encoding: "utf8", stdio: "pipe" }),
        error => error.stderr.trim() === "Node 'bad' has both body2d and body3d.");
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
