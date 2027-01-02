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

function run(files, steps, platform = "native") {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-snapshot-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps }));
    const command = platform === "native" ? "dotnet" : process.execPath;
    return JSON.parse(execFileSync(command, [platform === "native" ? native : web, fixture], { encoding: "utf8" }));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function captured(result) {
  const call = result.calls.find(entry => entry.startsWith("capture:"));
  assert.ok(call);
  return JSON.parse(call.slice("capture:".length));
}

test("snapshots restore local poses, script fields, and edited external tile data", () => {
  const files = {
    "test.scene": { objects: [
      { id: "parent", x: 2, components: [{ type: "sprite" }], children: [{
        id: "hero", x: 1, components: [
          { type: "sprite", width: 3, flipX: true, sortingLayer: 2 },
          { type: "script", update: { function: "update()" }, fields: { score: 1, items: ["a"] } },
        ],
      }] },
      { id: "map", components: [{ type: "tilemap", columns: 2, rows: 1, dataFile: "map-data.json" }] },
      { id: "removed", components: [{ type: "sprite" }] },
    ] },
    "map-data.json": [1, 2],
  };
  const saved = captured(run(files, [
    { op: "set", id: "hero", fields: { x: 7, rotation: 45 } },
    { op: "setField", id: "hero", index: 1, name: "score", value: 42 },
    { op: "setField", id: "hero", index: 1, name: "items", value: ["b", 3, true] },
    { op: "setTile", id: "map", column: 1, row: 0, tile: 9 },
    { op: "remove", id: "removed" },
    { op: "capture" },
  ]));
  assert.ok(!saved.nodes.some(node => node.id === "removed"));
  const savedHero = saved.nodes.find(node => node.id === "hero");
  assert.equal(savedHero.x, 7);
  assert.deepEqual(savedHero.components[1].fields.fields, { score: 42, items: ["b", 3, true] });
  assert.deepEqual(saved.nodes.find(node => node.id === "map").components[0].fields.data, [1, 9]);
  const restored = run(files, [
    { op: "apply", value: JSON.stringify(saved) }, { op: "tile", id: "map", column: 1, row: 0 }, { op: "capture" },
  ]);
  assert.equal(restored.calls[0], "tile:map:9");
  assert.equal(restored.nodes.find(node => node.id === "hero").x, 9);
  const freshHero = captured(restored).nodes.find(node => node.id === "hero");
  assert.equal(freshHero.rotation, 45);
  assert.deepEqual(freshHero.components[1].fields.fields, { score: 42, items: ["b", 3, true] });
});

test("invalid script fields reject the entire snapshot and unknown nodes are ignored", () => {
  const pose = x => ({ x, y: 0, z: 0, rotation: 0, rotationX: 0, rotationY: 0, rotationZ: 0 });
  const result = run({
    "test.scene": { objects: [
      { id: "a", x: 1, components: [{ type: "sprite" }] },
      { id: "b", x: 2, components: [{ type: "script", update: { function: "update()" }, fields: { score: 1 } }] },
    ] },
  }, [{ op: "tryApply", value: { nodes: [
    { id: "missing", components: [{ index: 0, fields: { fields: { broken: {} } } }] },
    { id: "a", ...pose(10), components: [] },
    { id: "b", ...pose(20), components: [{ index: 0, fields: { update: "update()", fields: { score: {} } } }] },
  ] } }]);
  assert.match(result.calls[0], /^applyError:script field 'score' must be/);
  assert.equal(result.nodes.find(node => node.id === "a").x, 1);
  assert.equal(result.nodes.find(node => node.id === "b").x, 2);
});

test("authored fields for every supported component can be captured and restored", () => {
  const files = { "test.scene": { objects: [
    { id: "visual", components: [
      { type: "sprite", tile: true, flipY: true }, { type: "mesh", shape: "sphere" },
      { type: "camera", projection: "orthographic" }, { type: "stick" }, { type: "touchButton" },
      { type: "particles", rate: 3 }, { type: "follow", target: "physical" },
      { type: "parallax", factorX: 0.3 }, { type: "timeline", playOnAwake: false },
      { type: "animator", clips: { idle: "idle.clip.json" }, states: [{ name: "idle", clip: "idle" }],
        parameters: { alive: { kind: "boolean", value: true } } },
    ] },
    { id: "physical", components: [
      { type: "body2d" }, { type: "box2d", width: 2 }, { type: "circle2d", radius: 1 },
      { type: "material2d", friction: 0.5 }, { type: "character2d" },
      { type: "distance2d", other: "physical" }, { type: "hinge2d", other: "physical", lower: -30 },
    ] },
    { id: "spatial", components: [
      { type: "body3d" }, { type: "box3d" }, { type: "sphere3d" }, { type: "capsule3d" },
      { type: "material3d" }, { type: "character3d" },
    ] },
  ] }, "idle.clip.json": { length: 1, tracks: [] } };
  const saved = captured(run(files, [{ op: "capture" }]));
  const restored = captured(run(files, [{ op: "apply", value: saved }, { op: "capture" }]));
  assert.deepEqual(restored, saved);
});

test("snapshots for common components interoperate with web", () => {
  const files = { "test.scene": { objects: [
    { id: "hero", components: [{ type: "sprite" },
      { type: "script", update: { function: "update()" }, fields: { score: 1 } },
      { type: "mesh" }, { type: "camera" }] },
  ] } };
  for (const [source, target] of [["native", "web"], ["web", "native"]]) {
    const saved = captured(run(files, [
      { op: "set", id: "hero", fields: { x: 6 } },
      { op: "setField", id: "hero", index: 1, name: "score", value: 7 },
      { op: "capture" },
    ], source));
    const restored = run(files, [{ op: "apply", value: saved }, { op: "capture" }], target);
    assert.equal(restored.nodes.find(node => node.id === "hero").x, 6);
    assert.equal(captured(restored).nodes[0].components[1].fields.fields.score, 7);
  }
});

test("camera clipping fields round-trip with web and reject invalid snapshots atomically", () => {
  const files = { "test.scene": { objects: [
    { id: "camera", x: 1, components: [{ type: "camera", near: 2, far: 30 }] },
  ] } };
  for (const [source, target] of [["native", "web"], ["web", "native"]]) {
    const saved = captured(run(files, [{ op: "capture" }], source));
    const fields = saved.nodes[0].components[0].fields;
    assert.equal(fields.near, 2);
    assert.equal(fields.far, 30);
    const restored = captured(run(files, [{ op: "apply", value: saved }, { op: "capture" }], target));
    assert.equal(restored.nodes[0].components[0].fields.near, 2);
    assert.equal(restored.nodes[0].components[0].fields.far, 30);
    saved.nodes[0].x = 10;
    fields.near = 30;
    const rejected = run(files, [{ op: "tryApply", value: saved }]);
    assert.match(rejected.calls[0], /^applyError:/);
    assert.equal(rejected.nodes[0].x, 1);
  }
});

test("malformed fields and nondefault unsupported web settings reject atomically", () => {
  const pose = { x: 10, y: 0, z: 0, rotation: 0, rotationX: 0, rotationY: 0, rotationZ: 0 };
  const files = { "test.scene": { objects: [
    { id: "hero", x: 1, components: [{ type: "sprite" }] },
  ] } };
  for (const fields of [12, { camera: "other" }]) {
    const result = run(files, [{ op: "tryApply", value: { nodes: [
      { id: "hero", ...pose, components: [{ index: 0, fields }] },
    ] } }]);
    assert.match(result.calls[0], /^applyError:/);
    assert.equal(result.nodes[0].x, 1);
  }
});

test("omitted physics and particle simulation state stays live after applying a snapshot", () => {
  const files = { "test.scene": { objects: [
    { id: "hero", components: [
      { type: "body2d" }, { type: "box2d" }, { type: "particles", life: 3 },
    ] },
  ] } };
  const saved = captured(run(files, [{ op: "capture" }]));
  const result = run(files, [
    { op: "setVelocity", id: "hero", vx: 4, vy: -2 },
    { op: "emit", id: "hero", count: 1 },
    { op: "apply", value: saved },
    { op: "bodyState", id: "hero" }, { op: "particles", id: "hero" },
  ]);
  const body = JSON.parse(result.calls.find(call => call.startsWith("bodyState:hero:")).slice("bodyState:hero:".length));
  assert.equal(body.vx, 4);
  assert.equal(body.vy, -2);
  assert.ok(result.calls.some(call => call.startsWith("particle:hero:")));
});

test("authored external tile data retains precedence over inline data", () => {
  const files = {
    "test.scene": { objects: [{ id: "map", components: [
      { type: "tilemap", columns: 1, rows: 1, dataFile: "map-data.json", data: [9] },
    ] }] },
    "map-data.json": [1],
  };
  const result = run(files, [{ op: "tile", id: "map", column: 0, row: 0 }]);
  assert.equal(result.calls[0], "tile:map:1");
});

test("web animator snapshot restores valid state and rejects an unknown state atomically", () => {
  const files = { "test.scene": { objects: [
    { id: "hero", components: [{ type: "animator", clips: { idle: "idle.clip.json" },
      states: [{ name: "idle", clip: "idle" }], default: "idle" }] },
  ] }, "idle.clip.json": { length: 1, tracks: [] } };
  const saved = captured(run(files, [{ op: "capture" }], "web"));
  const fields = saved.nodes[0].components[0].fields;
  fields.state = "idle";
  fields.time = 0.25;
  const restored = run(files, [{ op: "apply", value: saved }, { op: "animator", id: "hero" }]);
  assert.equal(restored.calls[0], "animator:hero:idle");
  saved.nodes[0].x = 5;
  fields.state = "missing";
  const rejected = run(files, [{ op: "tryApply", value: saved }]);
  assert.match(rejected.calls[0], /Unknown animator state/);
  assert.equal(rejected.nodes[0].x, 0);
});
