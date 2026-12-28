import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = path.join(here, "bin", "world-fixture.dll");
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");

function run(objects, steps = [{ op: "frame", dt: 0.016 }], files = {}, platform = "native") {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-ik2-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({ files: { ...files, "test.scene": { objects } }, scene: "test.scene", steps }));
    return JSON.parse(execFileSync(platform === "native" ? "dotnet" : process.execPath,
      [platform === "native" ? native : web, file], { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }));
  } finally { rmSync(dir, { recursive: true, force: true }); }
}

function near(actual, expected) {
  assert.ok(Math.abs(actual - expected) < 1e-8, `${actual} != ${expected}`);
}

function node(result, id) { return result.nodes.find(item => item.id === id); }
function distance(a, b) { return Math.hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
function chain(target, root = {}) {
  return [
    { id: "upper", components: [{ type: "sprite", enabled: false }], ...root, children: [
      { id: "lower", x: 1, components: [{ type: "sprite", enabled: false }],
        children: [{ id: "end", x: 1, components: [{ type: "sprite", enabled: false }] }] },
    ] },
    { id: "solver", components: [{ type: "ik2", upper: "upper", lower: "lower", end: "end", target }] },
  ];
}

test("reachable and unreachable targets match the web solver on an untransformed chain", () => {
  for (const target of [{ x: 1, y: 0 }, { x: 5, y: 0 }, { x: 0.5, y: 1, z: 0.5 }]) {
    const objects = chain(target);
    const actual = run(objects), expected = run(objects, undefined, {}, "web");
    for (const id of ["lower", "end"]) {
      for (const axis of ["x", "y", "z"]) near(node(actual, id)[axis], node(expected, id)[axis]);
    }
    near(distance(node(actual, "upper"), node(actual, "lower")), 1);
    near(distance(node(actual, "lower"), node(actual, "end")), 1);
  }
});

test("ID targets follow world positions and preserve bend under transformed 2D and 3D parents", () => {
  for (const root of [
    { x: 3, y: 4, rotation: 90, scaleX: 2, scaleY: 3, components: [{ type: "sprite", enabled: false }] },
    { x: 3, y: 4, z: 2, rotationY: 30, rotationZ: 90, scaleX: 2, scaleY: 3,
      components: [{ type: "mesh", enabled: false }] },
  ]) {
    const goal = { id: "goal", x: 4, y: 5, z: (root.z || 0) + 0.5,
      components: [{ type: "sprite", enabled: false }] };
    const objects = [...chain("goal", root), goal];
    objects[0].children[0].rotation = 35;
    objects[0].children[0].rotationX = 35;
    const result = run(objects, [{ op: "frame", dt: 0.016 }, { op: "frame", dt: 0.016 }]);
    const upper = node(result, "upper"), lower = node(result, "lower"), end = node(result, "end");
    near(end.x, goal.x); near(end.y, goal.y); near(end.z, goal.z);
    near(distance(upper, lower), 2);
    near(distance(lower, end), 2);
    assert.ok(lower.x < upper.x, "the current elbow direction should select the bend side");
  }
});

test("coordinate targets are offsets from the upper joint and zero-distance chains fold safely", () => {
  const offset = run(chain({ x: 0.5, y: 1 }, { x: 10, y: 20 }));
  near(node(offset, "end").x, 10.5); near(node(offset, "end").y, 21);
  const folded = run(chain({ x: 0, y: 0, z: 0 }),
    [{ op: "frame", dt: 0.016 }, { op: "frame", dt: 0.016 }]);
  near(node(folded, "end").x, 0); near(node(folded, "end").y, 0);
  near(distance(node(folded, "upper"), node(folded, "lower")), 1);
  near(distance(node(folded, "lower"), node(folded, "end")), 1);
});

test("the inner reach is clamped and the current elbow chooses the bend side", () => {
  const tooClose = chain({ x: 0.1 });
  tooClose[0].children[0].children[0].x = 0.25;
  const clamped = run(tooClose);
  near(node(clamped, "end").x, 0.75);
  near(distance(node(clamped, "lower"), node(clamped, "end")), 0.25);
  const downward = chain({ x: 1 });
  downward[0].children[0].x = 0;
  downward[0].children[0].y = -1;
  assert.ok(node(run(downward), "lower").y < 0);
});

test("moving an ID target is reflected in the next frame", () => {
  const objects = [...chain("goal"), { id: "goal", x: 1, components: [{ type: "sprite", enabled: false }] }];
  const result = run(objects, [{ op: "frame", dt: 0.016 },
    { op: "set", id: "goal", fields: { x: 0, y: 1 } }, { op: "frame", dt: 0.016 }]);
  near(node(result, "end").x, 0); near(node(result, "end").y, 1);
});

test("disabled, missing, zero-length and incorrectly parented chains do not move", () => {
  const disabled = chain({ x: 1, y: 0 });
  disabled[1].components[0].enabled = false;
  const inactive = chain({ x: 1, y: 0 });
  inactive[1].enabled = false;
  const missing = chain("missing");
  const zeroLength = chain({ x: 1, y: 0 });
  zeroLength[0].children[0].x = 0;
  const unparented = chain({ x: 1, y: 0 });
  unparented.push(unparented[0].children[0].children.pop());
  for (const objects of [disabled, inactive, missing, zeroLength, unparented]) {
    const before = run(objects, []);
    const after = run(objects);
    assert.deepEqual(after.nodes, before.nodes);
  }
});

test("animation is sampled before IK and the solve preserves the animated bone length", () => {
  const objects = chain({ x: 1.5, y: 0 });
  objects[0].children[0].components = [{ type: "animator", clips: { pose: "pose.clip.json" },
    states: [{ name: "pose", clip: "pose" }], default: "pose" }];
  const result = run(objects, undefined, { "pose.clip.json": { length: 1, tracks: [
    { path: "y", keys: [{ time: 0, value: 1 }] },
  ] } });
  near(distance(node(result, "upper"), node(result, "lower")), Math.sqrt(2));
  near(node(result, "end").x, 1.5); near(node(result, "end").y, 0);
});

test("snapshot round trips both target forms and rejects invalid points atomically", () => {
  for (const target of ["goal", { y: 2 }]) {
    const objects = chain(target);
    const initial = run(objects, [{ op: "capture" }]);
    const snapshot = JSON.parse(initial.calls[0].slice("capture:".length));
    const fields = snapshot.nodes.find(item => item.id === "solver").components[0].fields;
    assert.deepEqual(fields.target, typeof target === "string" ? target : { x: 0, y: 2, z: 0 });
    const restored = run(objects, [{ op: "apply", value: snapshot }, { op: "capture" }]);
    assert.deepEqual(JSON.parse(restored.calls[0].slice("capture:".length)), snapshot);
    const webSnapshot = JSON.parse(run(objects, [{ op: "capture" }], {}, "web").calls[0].slice("capture:".length));
    const fromWeb = run(objects, [{ op: "apply", value: webSnapshot }, { op: "capture" }]);
    assert.deepEqual(JSON.parse(fromWeb.calls[0].slice("capture:".length)).nodes
      .find(item => item.id === "solver").components[0].fields.target, fields.target);
    const toWeb = run(objects, [{ op: "apply", value: snapshot }, { op: "capture" }], {}, "web");
    assert.deepEqual(JSON.parse(toWeb.calls[0].slice("capture:".length)).nodes
      .find(item => item.id === "solver").components[0].fields.target, fields.target);
    fields.target = { x: "bad" };
    snapshot.nodes.find(item => item.id === "upper").x = 100;
    const rejected = run(objects, [{ op: "tryApply", value: snapshot }]);
    assert.match(rejected.calls[0], /^applyError:/);
    near(node(rejected, "upper").x, 0);
  }
});
