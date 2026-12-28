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

function run(objects, files, steps, platform = "native") {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-blend-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { ...files, "test.scene": { objects } },
      scene: "test.scene", steps }));
    return JSON.parse(execFileSync(platform === "native" ? "dotnet" : process.execPath,
      [platform === "native" ? native : web, fixture], { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }));
  } finally { rmSync(dir, { recursive: true, force: true }); }
}
function compare(actual, expected) {
  assert.deepEqual(actual.calls, expected.calls);
  assert.equal(actual.nodes.length, expected.nodes.length);
  actual.nodes.forEach((node, i) => {
    assert.equal(node.id, expected.nodes[i].id);
    for (const axis of ["x", "y", "z"])
      assert.ok(Math.abs(node[axis] - expected.nodes[i][axis]) < 1e-8, `${node.id}.${axis}`);
  });
}
const capture = result => JSON.parse(result.calls.find(call => call.startsWith("capture:")).slice(8));
const clip = (value, extra = [], length = 1, events = []) => ({ length, tracks: [
  { path: "x", keys: [{ time: 0, value }] },
  { path: "bone:arm.part.y", keys: [{ time: 0, value }] },
  ...extra,
], events });
function scene(speed = 0.5) {
  return [{ id: "actor", components: [{
    type: "animator", clips: { idle: "idle.clip.json", walk: "walk.clip.json", run: "run.clip.json" },
    states: [{ name: "move", blend: { parameter: "speed", clips: [
      { clip: "run", at: 2 }, { clip: "idle", at: 0 }, { clip: "walk", at: 1 },
    ] } }], parameters: { speed: { kind: "number", value: speed } }, default: "move",
  }, { type: "script", start: { function: "start()" }, fields: { stance: "initial" } }], children: [
    { id: "arm.part", components: [{ type: "mesh", enabled: false }], children: [
      { id: "tip", x: 1, components: [{ type: "mesh", enabled: false }] },
    ] },
  ] }];
}
const assets = {
  "idle.clip.json": clip(0, [{ path: "1.fields.stance", keys: [{ time: 0, value: "idle" }] }], 1,
    [{ time: 0.05, function: "idleEvent()" }]),
  "walk.clip.json": clip(10, [{ path: "1.fields.stance", keys: [{ time: 0, value: "walk" }] }], 0.4,
    [{ time: 0.06, function: "walkEvent()" }]),
  "run.clip.json": clip(20, [{ path: "1.fields.stance", keys: [{ time: 0, value: "run" }] },
    { path: "z", keys: [{ time: 0, value: 30 }] }], 0.2, [{ time: 0.07, function: "runEvent()" }]),
};

test("bone paths sample local poses and permit dots in node IDs", () => {
  const objects = scene();
  objects[0].components = [{ type: "sprite", enabled: false }];
  const steps = [{ op: "sample", id: "actor", time: 0.5, clip: { length: 1, tracks: [
    { path: "bone:arm.part.rotationZ", keys: [{ time: 0, value: 0 }, { time: 1, value: 180 }] },
    { path: "bone:arm.part.scaleX", keys: [{ time: 0, value: 1 }, { time: 1, value: 3 }] },
  ] } }];
  const result = run(objects, {}, steps);
  compare(result, run(objects, {}, steps, "web"));
  const tip = result.nodes.find(node => node.id === "tip");
  assert.ok(Math.abs(tip.x) < 1e-8);
  assert.ok(Math.abs(tip.y - 2) < 1e-8);
});

test("bone paths reject missing nodes, invalid fields, and invalid pose values", () => {
  const objects = scene();
  objects[0].components = [{ type: "sprite", enabled: false }];
  for (const [pathName, value, message] of [
    ["bone:missing.x", 1, /clip path 'bone:missing.x'/],
    ["bone:arm.part.color", 1, /clip path 'bone:arm.part.color'/],
    ["bone:arm.part.scaleX", 0, /scaleX must be greater than 0/],
    ["bone:arm.part.x", "bad", /x must be a finite number/],
  ]) {
    assert.throws(() => run(objects, {}, [{ op: "sample", id: "actor", time: 0,
      clip: { length: 1, tracks: [{ path: pathName, keys: [{ time: 0, value }] }] } }]),
    error => message.test(error.stderr));
  }
});

test("blend weights, threshold boundaries, events, bone tracks and discrete fields match web", () => {
  for (const [speed, x, stance, event] of [
    [-1, 0, "idle", 0.05], [0.5, 5, "idle", 0.05],
    [1, 10, "idle", 0.06], [1.5, 15, "walk", 0.06],
    [3, 20, "run", 0.07],
  ]) {
    const objects = scene(speed), steps = [{ op: "frame", dt: 0.1 }, { op: "capture" }];
    const nativeResult = run(objects, assets, steps), webResult = run(objects, assets, steps, "web");
    const nativeSnapshot = capture(nativeResult), webSnapshot = capture(webResult);
    compare({ ...nativeResult, calls: nativeResult.calls.filter(call => !call.startsWith("capture:")) },
      { ...webResult, calls: webResult.calls.filter(call => !call.startsWith("capture:")) });
    const actor = nativeSnapshot.nodes.find(node => node.id === "actor");
    assert.equal(actor.x, x);
    assert.equal(actor.components[1].fields.fields.stance, stance);
    assert.equal(nativeResult.nodes.find(node => node.id === "arm.part").y, x);
    assert.equal(actor.z, speed >= 2 ? 30 : 0);
    assert.ok(nativeResult.calls.some(call => call.startsWith("clip:actor:") && call.includes(`"value":${event}`)));
    assert.deepEqual(actor.components[0].fields.states[0].blend,
      webSnapshot.nodes.find(node => node.id === "actor").components[0].fields.states[0].blend);
  }
});

test("blend parameters update at runtime and snapshots round-trip between platforms", () => {
  const objects = scene(), steps = [{ op: "frame", dt: 0.1 },
    { op: "setParameter", id: "actor", index: 0, name: "speed", value: 1.5 },
    { op: "frame", dt: 0.1 }, { op: "capture" }];
  const result = run(objects, assets, steps);
  assert.equal(result.nodes.find(node => node.id === "actor").x, 15);
  const snapshot = capture(result);
  for (const platform of ["native", "web"]) {
    const restored = capture(run(objects, assets, [{ op: "apply", value: snapshot }, { op: "capture" }], platform));
    const state = restored.nodes.find(node => node.id === "actor").components[0].fields.states[0];
    assert.deepEqual(state.blend, snapshot.nodes.find(node => node.id === "actor").components[0].fields.states[0].blend);
  }
  const webSnapshot = capture(run(objects, assets, [{ op: "capture" }], "web"));
  const restored = capture(run(objects, assets, [{ op: "apply", value: webSnapshot }, { op: "capture" }]));
  assert.deepEqual(restored.nodes[0].components[0].fields.states[0].blend,
    webSnapshot.nodes[0].components[0].fields.states[0].blend);
});

test("timing follows the selected clip across wrapping, reverse playback and parameter changes", () => {
  for (const speed of [1, -1]) {
    const objects = scene(2);
    objects[0].components[0].states[0].speed = speed;
    const steps = [{ op: "frame", dt: 0.1 }, { op: "frame", dt: 0.1 },
      { op: "setParameter", id: "actor", index: 0, name: "speed", value: 0.5 },
      { op: "frame", dt: 0.1 }, { op: "frame", dt: 0.1 }];
    compare(run(objects, assets, steps), run(objects, assets, steps, "web"));
  }
});

test("blended bone tracks are applied before the IK solve", () => {
  const objects = [
    { id: "upper", components: [{ type: "sprite", enabled: false }], children: [
      { id: "lower", x: 1, components: [{ type: "sprite", enabled: false }], children: [
        { id: "end", x: 1, components: [{ type: "sprite", enabled: false }] },
      ] },
    ] },
    { id: "solver", components: [
      { type: "animator", clips: { a: "a.clip.json", b: "b.clip.json" }, default: "move",
        states: [{ name: "move", blend: { parameter: "speed", clips: [{ clip: "a", at: 0 }, { clip: "b", at: 1 }] } }],
        parameters: { speed: { kind: "number", value: 0.5 } } },
      { type: "ik2", upper: "upper", lower: "lower", end: "end", target: { x: 1.5 } },
    ] },
  ];
  const assets = Object.fromEntries([["a", 0], ["b", 2]].map(([name, value]) => [`${name}.clip.json`,
    { length: 1, tracks: [{ path: "bone:lower.y", keys: [{ time: 0, value }] }] }]));
  const result = run(objects, assets, [{ op: "frame", dt: 0.1 }]);
  const upper = result.nodes.find(node => node.id === "upper");
  const lower = result.nodes.find(node => node.id === "lower");
  const end = result.nodes.find(node => node.id === "end");
  assert.ok(Math.abs(Math.hypot(lower.x - upper.x, lower.y - upper.y) - Math.sqrt(2)) < 1e-8);
  assert.ok(Math.abs(end.x - 1.5) < 1e-8);
  assert.ok(Math.abs(end.y) < 1e-8);
});

test("invalid blend definitions are rejected and snapshots apply atomically", () => {
  const objects = scene(), snapshot = capture(run(objects, assets, [{ op: "capture" }]));
  const actor = snapshot.nodes[0];
  actor.x = 99;
  actor.components[0].fields.states[0].blend.clips[1].at = 0;
  const result = run(objects, assets, [{ op: "tryApply", value: snapshot }]);
  assert.match(result.calls[0], /blend thresholds must be unique/);
  assert.equal(result.nodes[0].x, 0);
  for (const blend of [{ parameter: "", clips: [{ clip: "idle", at: 0 }] },
    { parameter: "speed", clips: [] },
    { parameter: "speed", clips: [{ clip: "", at: 0 }] },
    { parameter: "speed", clips: [{ clip: "idle" }] }]) {
    const invalid = scene();
    invalid[0].components[0].states[0].blend = blend;
    assert.throws(() => run(invalid, assets, []));
  }
  const both = scene();
  both[0].components[0].states[0].clip = "idle";
  assert.throws(() => run(both, assets, []), error => /cannot set clip and blend/.test(error.stderr));
});
