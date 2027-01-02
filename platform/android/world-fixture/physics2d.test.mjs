import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "world-fixture");
const character = { type: "character2d", radius: 0.5, height: 1 };
const wall = (id, x, y, width, height, options = {}) => ({
  id, x, y, enabled: options.enabled ?? true,
  components: [
    { type: "body2d", motion: options.motion ?? "static" },
    { type: "box2d", width, height, trigger: options.trigger ?? false },
  ],
});

function run(objects, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-android-physics-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "ui/test.scene": { objects } }, scene: "ui/test.scene", steps,
    }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    assert.deepEqual(
      actual.nodes.map(({ id, x, y, z, parent }) => ({ id, x, y, z, parent })),
      expected.nodes.map(({ id, x, y, z, parent }) => ({ id, x, y, z, parent })),
    );
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("characters collide with kinematic walls but ignore triggers and disabled bodies", () => {
  const result = run([
    { id: "player", x: 0, y: 1, components: [character] },
    wall("floor", 0, -0.5, 20, 1),
    wall("trigger", 1, 1, 0.2, 2, { trigger: true }),
    wall("disabled", 2.5, 1, 0.2, 2, { enabled: false }),
    wall("wall", 4, 1, 1, 2, { motion: "kinematic" }),
  ], [{ op: "move2d", id: "player", dx: 8, dy: -3 }]);
  assert.deepEqual(result.calls, ["move2d:player:3:0.5:true"]);
});

test("characters climb steps and stop at ceilings", () => {
  const result = run([
    { id: "player", y: 0.5, components: [character] },
    wall("floor", 0, -0.5, 20, 1),
    wall("step", 2, 0.1, 1, 0.2),
    wall("ceiling", 3, 2, 4, 1),
  ], [{ op: "move2d", id: "player", dx: 2, dy: 3 }]);
  assert.deepEqual(result.calls, ["move2d:player:2:1:false"]);
});

test("parented movement reports world coordinates without changing local position", () => {
  const result = run([
    { id: "parent", x: 10, components: [{ type: "sprite" }], children: [
      { id: "player", x: 2, components: [character] },
    ] },
  ], [{ op: "move2d", id: "player", dx: 3, dy: 0 }]);
  assert.deepEqual(result.calls, ["move2d:player:15:0:false"]);
  assert.equal(result.nodes[1].x, 12);
});

test("circle collider defaults to sprite dimensions", () => {
  const result = run([
    { id: "player", components: [character] },
    { id: "round", x: 5, components: [
      { type: "sprite", width: 2, height: 2 },
      { type: "body2d", motion: "static" }, { type: "circle2d" },
    ] },
  ], [{ op: "move2d", id: "player", dx: 8, dy: 0 }]);
  assert.deepEqual(result.calls, ["move2d:player:3.5:0:false"]);
});

test("dynamic circle falls onto a static box and matches web", () => {
  const result = run([
    { id: "floor", x: 0, y: 100, components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 200, height: 20 },
    ] },
    { id: "ball", x: 0, y: 0, components: [
      { type: "body2d", motion: "dynamic" },
      { type: "circle2d", radius: 10 },
    ] },
  ], Array.from({ length: 40 }, () => ({ op: "frame", dt: 0.02 })));
  const ball = result.nodes.find((item) => item.id === "ball");
  assert.ok(Math.abs(ball.y - 80) < 0.5, `expected ball.y near 80, got ${ball.y}`);
});
