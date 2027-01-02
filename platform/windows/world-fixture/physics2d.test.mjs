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
const character = { type: "character2d", radius: 0.5, height: 1 };
const wall = (id, x, y, width, height, options = {}) => ({
  id, x, y, enabled: options.enabled ?? true,
  components: [
    { type: "body2d", motion: options.motion ?? "static" },
    { type: "box2d", width, height, trigger: options.trigger ?? false },
  ],
});

function run(objects, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "ui/test.scene": { objects } },
      scene: "ui/test.scene", steps,
    }));
    const oracle = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    const actual = JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8" }));
    assert.equal(actual.calls.length, oracle.calls.length);
    for (let i = 0; i < actual.calls.length; i++) {
      if (!actual.calls[i].startsWith("bodyState:")) {
        assert.equal(actual.calls[i], oracle.calls[i]);
        continue;
      }
      const actualState = JSON.parse(actual.calls[i].slice(actual.calls[i].indexOf(":{") + 1));
      const expectedState = JSON.parse(oracle.calls[i].slice(oracle.calls[i].indexOf(":{") + 1));
      for (const key of Object.keys(expectedState))
        assert.ok(Math.abs(actualState[key] - expectedState[key]) < 1e-8, `${key}: ${actualState[key]} vs ${expectedState[key]}`);
    }
    assert.equal(actual.nodes.length, oracle.nodes.length);
    for (let i = 0; i < actual.nodes.length; i++) {
      const a = actual.nodes[i], b = oracle.nodes[i];
      assert.equal(a.id, b.id);
      assert.equal(a.parent, b.parent);
      for (const key of ["x", "y", "z"])
        assert.ok(Math.abs(a[key] - b[key]) < 1e-8, `${a.id}.${key}: ${a[key]} vs ${b[key]}`);
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("character movement collides with static and kinematic walls but not triggers", () => {
  const result = run([
    { id: "player", x: 0, y: 1, components: [character] },
    wall("floor", 0, -0.5, 20, 1),
    wall("trigger", 1, 1, 0.2, 2, { trigger: true }),
    wall("disabled", 2.5, 1, 0.2, 2, { enabled: false }),
    wall("wall", 4, 1, 1, 2, { motion: "kinematic" }),
  ], [
    { op: "move2d", id: "player", dx: 8, dy: -3 },
  ]);
  assert.equal(result.nodes[0].x, 3);
  assert.equal(result.nodes[0].y, 0.5);
  assert.deepEqual(result.calls, ["move2d:player:3:0.5:true"]);
});

test("character movement climbs low steps and stops at ceilings", () => {
  const result = run([
    { id: "player", x: 0, y: 0.5, components: [character] },
    wall("floor", 0, -0.5, 20, 1),
    wall("step", 2, 0.1, 1, 0.2),
    wall("ceiling", 3, 2, 4, 1),
  ], [
    { op: "move2d", id: "player", dx: 2, dy: 3 },
  ]);
  assert.equal(result.nodes[0].x, 2);
  assert.equal(result.nodes[0].y, 1);
  assert.deepEqual(result.calls, ["move2d:player:2:1:false"]);
});

test("parented movement reports world coordinates without changing local position", () => {
  const result = run([
    { id: "parent", x: 10, components: [{ type: "sprite" }], children: [
      { id: "player", x: 2, components: [character] },
    ] },
  ], [{ op: "move2d", id: "player", dx: 3, dy: 0 }]);
  assert.equal(result.nodes[1].x, 12);
  assert.deepEqual(result.calls, ["move2d:player:15:0:false"]);
});

test("circle collider defaults to the dimensions of its sprite", () => {
  const result = run([
    { id: "player", components: [character] },
    { id: "round", x: 5, components: [
      { type: "sprite", width: 2, height: 2 },
      { type: "body2d", motion: "static" },
      { type: "circle2d" },
    ] },
  ], [{ op: "move2d", id: "player", dx: 8, dy: 0 }]);
  assert.equal(result.nodes[0].x, 3.5);
  assert.deepEqual(result.calls, ["move2d:player:3.5:0:false"]);
});

test("a body without a collider is rejected", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "ui/test.scene": { objects: [
        { id: "body", components: [{ type: "body2d", motion: "static" }] },
      ] } },
      scene: "ui/test.scene",
    }));
    for (const [command, args] of [[process.execPath, [web, fixture]], ["dotnet", [native, fixture]]]) {
      assert.throws(() => execFileSync(command, args, { encoding: "utf8", stdio: "pipe" }),
        (error) => error.stderr.trim() === "body2d 'body' requires a box2d or circle2d.");
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("2D materials reject friction and bounce outside zero through one", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics-"));
  const fixture = path.join(dir, "test.json");
  try {
    for (const [field, value] of [["friction", -0.1], ["bounce", 1.1]]) {
      writeFileSync(fixture, JSON.stringify({
        files: { "ui/test.scene": { objects: [
          { id: "body", components: [{ type: "material2d", [field]: value }] },
        ] } },
        scene: "ui/test.scene",
      }));
      for (const [command, args] of [[process.execPath, [web, fixture]], ["dotnet", [native, fixture]]]) {
        assert.throws(() => execFileSync(command, args, { encoding: "utf8", stdio: "pipe" }),
          (error) => error.stderr.trim() === `${field} must be from 0 through 1.`);
      }
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("dynamic circles fall and settle against a static floor", () => {
  const result = run([
    { id: "ball", y: 4, components: [
      { type: "body2d" }, { type: "circle2d", radius: 0.5 }, { type: "material2d", friction: 0.2, bounce: 0 },
    ] },
    wall("floor", 0, -0.5, 4, 1),
  ], [
    { op: "setGravity", x: 0, y: -10 },
    ...Array.from({ length: 60 }, () => ({ op: "frame", dt: 0.02 })),
    { op: "bodyState", id: "ball" },
  ]);
  const ball = JSON.parse(result.calls.at(-1).slice("bodyState:ball:".length));
  assert.ok(Math.abs(ball.y - 0.5) < 1e-3);
  assert.ok(Math.abs(ball.vy) < 1e-3);
});

test("dynamic boxes acquire angular velocity from an off-center contact", () => {
  const result = run([
    { id: "crate", x: 0.35, y: 3, components: [
      { type: "body2d" }, { type: "box2d", width: 1, height: 1 }, { type: "material2d", bounce: 0 },
    ] },
    wall("floor", 0, -0.5, 1, 1),
  ], [
    { op: "setGravity", x: 0, y: -10 },
    ...Array.from({ length: 60 }, () => ({ op: "frame", dt: 0.02 })),
    { op: "bodyState", id: "crate" },
  ]);
  assert.ok(Math.abs(JSON.parse(result.calls.at(-1).slice("bodyState:crate:".length)).rotation) > 1);
});

test("freezeRotation prevents off-center contacts from rotating a body", () => {
  const result = run([
    { id: "crate", x: 0.35, y: 3, components: [
      { type: "body2d", freezeRotation: true }, { type: "box2d", width: 1, height: 1 },
    ] },
    wall("floor", 0, -0.5, 1, 1),
  ], [
    { op: "setGravity", x: 0, y: -10 },
    ...Array.from({ length: 60 }, () => ({ op: "frame", dt: 0.02 })),
    { op: "bodyState", id: "crate" },
  ]);
  assert.equal(JSON.parse(result.calls.at(-1).slice("bodyState:crate:".length)).rotation, 0);
});

test("materials apply bounce to colliding dynamic bodies", () => {
  const result = run([
    { id: "a", x: -0.51, components: [
      { type: "body2d" }, { type: "circle2d", radius: 0.5 }, { type: "material2d", bounce: 0.5 },
    ] },
    { id: "b", x: 0.51, components: [
      { type: "body2d" }, { type: "circle2d", radius: 0.5 }, { type: "material2d", bounce: 0.5 },
    ] },
  ], [
    { op: "setGravity", x: 0, y: 0 },
    { op: "setVelocity", id: "a", vx: 1, vy: 0 }, { op: "setVelocity", id: "b", vx: -1, vy: 0 },
    { op: "frame", dt: 0.02 }, { op: "bodyState", id: "a" }, { op: "bodyState", id: "b" },
  ]);
  const a = JSON.parse(result.calls.at(-2).slice("bodyState:a:".length));
  const b = JSON.parse(result.calls.at(-1).slice("bodyState:b:".length));
  assert.equal(a.vx, -0.5);
  assert.equal(b.vx, 0.5);
});

test("fast circles sweep against walls instead of tunneling through", () => {
  const result = run([
    { id: "ball", components: [{ type: "body2d" }, { type: "circle2d", radius: 0.5 }] },
    wall("wall", 5.5, 0, 1, 4),
  ], [
    { op: "setGravity", x: 0, y: 0 }, { op: "setVelocity", id: "ball", vx: 1000, vy: 0 },
    { op: "frame", dt: 0.02 }, { op: "bodyState", id: "ball" },
  ]);
  assert.ok(JSON.parse(result.calls.at(-1).slice("bodyState:ball:".length)).x < 5);
});

test("kinematic trigger contacts dispatch one enter and exit to each script", () => {
  const script = { type: "script", onTriggerEnter: { function: "enter" }, onTriggerExit: { function: "exit" } };
  const result = run([
    { id: "ball", components: [{ type: "body2d", motion: "kinematic" }, { type: "circle2d", radius: 0.5 }, script] },
    { id: "zone", x: 3, components: [{ type: "body2d", motion: "static" }, { type: "box2d", width: 1, height: 1, trigger: true }, script] },
  ], [
    { op: "frame", dt: 0.02 }, { op: "set", id: "ball", fields: { x: 3 } },
    { op: "frame", dt: 0.04 }, { op: "set", id: "ball", fields: { x: 0 } },
    { op: "frame", dt: 0.02 },
  ]);
  assert.deepEqual(result.calls, [
    'onTriggerEnter:ball:0.02:{"value":"zone"}',
    'onTriggerEnter:zone:0.02:{"value":"ball"}',
    'onTriggerExit:ball:0.02:{"value":"zone"}',
    'onTriggerExit:zone:0.02:{"value":"ball"}',
  ]);
});

test("the physics layer matrix suppresses contacts", () => {
  const script = { type: "script", onTriggerEnter: { function: "enter" } };
  const result = run([
    { id: "a", layer: 0, components: [{ type: "body2d", motion: "static" }, { type: "circle2d", radius: 1, trigger: true }, script] },
    { id: "b", layer: 1, components: [{ type: "body2d", motion: "static" }, { type: "circle2d", radius: 1 }, script] },
  ], [{ op: "setPhysicsMatrix", matrix: Array(32).fill("0".repeat(32)) }, { op: "frame", dt: 0.02 }]);
  assert.deepEqual(result.calls, []);
});

test("distance joints constrain two dynamic bodies", () => {
  const result = run([
    { id: "a", components: [{ type: "body2d" }, { type: "circle2d", radius: 0.5 }] },
    { id: "b", y: 5, components: [
      { type: "body2d" }, { type: "circle2d", radius: 0.5 }, { type: "distance2d", other: "a", min: 0, max: 2 },
    ] },
  ], [
    { op: "setGravity", x: 0, y: -10 },
    ...Array.from({ length: 30 }, () => ({ op: "frame", dt: 0.02 })),
    { op: "bodyState", id: "a" }, { op: "bodyState", id: "b" },
  ]);
  const a = JSON.parse(result.calls.at(-2).slice("bodyState:a:".length));
  const b = JSON.parse(result.calls.at(-1).slice("bodyState:b:".length));
  assert.ok(Math.hypot(b.x - a.x, b.y - a.y) <= 2.001);
});

test("hinge joints constrain their anchor and relative rotation", () => {
  const result = run([
    { id: "a", x: 3, components: [
      { type: "body2d" }, { type: "circle2d", radius: 0.5, trigger: true },
      { type: "hinge2d", other: "b", anchorX: -2, lower: -10, upper: 10 },
    ] },
    { id: "b", rotation: 60, components: [
      { type: "body2d", motion: "static" }, { type: "circle2d", radius: 0.5, trigger: true },
    ] },
  ], [{ op: "setGravity", x: 0, y: 0 }, { op: "frame", dt: 0.02 }, { op: "bodyState", id: "a" }]);
  const a = JSON.parse(result.calls.at(-1).slice("bodyState:a:".length));
  assert.ok(a.rotation > 0);
});

test("a missing joint target is rejected during simulation", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-physics-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "ui/test.scene": { objects: [
        { id: "only", components: [{ type: "body2d" }, { type: "circle2d" }, { type: "distance2d", other: "missing" }] },
      ] } },
      scene: "ui/test.scene", steps: [{ op: "frame", dt: 0.02 }],
    }));
    for (const [command, args] of [[process.execPath, [web, fixture]], ["dotnet", [native, fixture]]]) {
      assert.throws(() => execFileSync(command, args, { encoding: "utf8", stdio: "pipe" }),
        (error) => error.stderr.trim() === "Joint 'only' is missing 'missing'.");
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
