import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";
import { encodeMesh } from "../../web/world-sim.js";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = process.env.MARINO_WORLD_FIXTURE || path.join(here, "bin", "world-fixture.dll");

function writeTemp(files) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-pp14-"));
  const fixture = path.join(dir, "bad.json");
  writeFileSync(fixture, JSON.stringify({ files, binaryFiles: {}, scene: "test.scene", steps: [{ op: "meshDraw", id: "model" }] }));
  return fixture;
}

function run(files, binaryFiles, steps, options = {}) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-pp14-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, binaryFiles, scene: "test.scene", steps, ...options }));
    const actual = (() => { const result = spawnSync("dotnet", [native, fixture], { encoding: "utf8" }); assert.equal(result.status, 0, result.stderr); return JSON.parse(result.stdout); })();
    if (options.oracle !== false) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
      assert.deepEqual(actual.calls, expected.calls);
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

const meshBytes = Buffer.from(encodeMesh([-2, -1, 0, 2, -1, 0, 0, 1, 0], null, [0, 0, 1, 0, 0.5, 1], [0, 1, 2])).toString("base64");
const farBytes = Buffer.from(encodeMesh([-5, -5, 0, 5, -5, 0, 0, 5, 0], null, [0, 0, 1, 0, 0.5, 1], [0, 1, 2])).toString("base64");
const binaries = { "assets/a.mesh": meshBytes, "assets/far.mesh": farBytes };

function parseCall(result, prefix) {
  return JSON.parse(result.calls.find((line) => line.startsWith(prefix)).slice(prefix.length));
}

test("cooked mesh draws indexed data, face normals, material fields, and shader errors", () => {
  const files = {
    "test.scene": { objects: [
      { id: "model", components: [
        { type: "mesh", shape: "sphere", mesh: "assets/a.mesh", material: "assets/m.material.json" },
      ] },
    ] },
    "assets/m.material.json": { shader: "unlit", color: "#808080", albedo: "assets/t.png", cutoff: 0.4, blend: "opaque" },
  };
  const result = run(files, binaries, [{ op: "meshDraw", id: "model" }]);
  const draw = parseCall(result, "meshDraw:");
  assert.equal(draw.mesh, "assets/a.mesh");
  assert.equal(draw.shape, "sphere");
  assert.deepEqual(draw.vertices, [-2, -1, 0, 0, 0, 1, 2, -1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1]);
  assert.deepEqual(draw.uvs, [0, 0, 1, 0, 0.5, 1]);
  assert.deepEqual(draw.material, { shader: "unlit", color: "#808080", albedo: "assets/t.png", cutoff: 0.4, blend: "opaque" });

  const badFiles = {
    "test.scene": { objects: [{ id: "model", components: [{ type: "mesh", material: "assets/bad.material.json" }] }] },
    "assets/bad.material.json": { shader: "phong" },
  };
  const bad = (() => { const result = spawnSync("dotnet", [native, writeTemp(badFiles)], { encoding: "utf8" }); assert.notEqual(result.status, 0); return result.stderr; })();
  assert.match(bad, /shader must be lit or unlit\./);
});

test("LOD distance 40 selects far.mesh and ten identical boxes are one instanced call", () => {
  const objects = [
    { id: "cam", components: [{ type: "camera" }] },
    { id: "switcher", x: 45, components: [
      { type: "mesh", mesh: "assets/a.mesh" },
      { type: "lod", levels: [{ mesh: "assets/a.mesh", distance: 0 }, { mesh: "assets/far.mesh", distance: 40 }] },
    ] },
  ];
  for (let i = 0; i < 10; i += 1) {
    objects.push({ id: `box${i}`, x: i, components: [{ type: "mesh", mesh: "assets/a.mesh" }] });
  }
  objects.push({ id: "glass", components: [
    { type: "mesh", mesh: "assets/a.mesh", material: "assets/glass.material.json" },
  ] });
  const files = {
    "test.scene": { objects },
    "assets/glass.material.json": { shader: "lit", blend: "alpha" },
  };
  const nearFiles = {
    "test.scene": { objects: [
      { id: "switcher", x: 1, components: [
        { type: "mesh", mesh: "assets/a.mesh" },
        { type: "lod", levels: [{ mesh: "assets/a.mesh", distance: 0 }, { mesh: "assets/far.mesh", distance: 40 }] },
      ] },
    ] },
  };
  const result = run(files, binaries, [{ op: "meshCalls" }, { op: "meshDraw", id: "switcher#lod" }]);
  const calls = parseCall(result, "meshCalls:");
  const boxes = calls.find((call) => call.mesh === "assets/a.mesh" && call.material === "" && call.instances.length > 1);
  assert.equal(boxes.instances.length, 10);
  const glass = calls.find((call) => call.blend === "alpha");
  assert.equal(glass.instances.length, 1);
  assert.equal(parseCall(result, "meshDraw:").mesh, "assets/far.mesh");
  const near = run(nearFiles, binaries, [{ op: "meshDraw", id: "switcher#lod" }]);
  assert.equal(parseCall(near, "meshDraw:").mesh, "assets/far.mesh");
});
