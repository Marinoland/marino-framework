import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";
import { encodeMesh } from "../../web/world-sim.js";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = process.env.MARINO_WORLD_FIXTURE || path.join(here, "bin", "world-fixture.dll");
const tools = path.resolve(here, "..", "..", "..", "tools");
const asset = "imported/assets/triangle.gltf.mesh";

function run(bytes, mesh = asset, steps = [{ op: "meshDraw", id: "model" }]) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-mesh-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({
      files: { "test.scene": { objects: [{ id: "model", components: [{ type: "mesh", shape: "sphere", mesh }] }] } },
      binaryFiles: bytes === null ? {} : { [asset]: Buffer.from(bytes).toString("base64") },
      scene: "test.scene", steps,
    }));
    return spawnSync("dotnet", [native, file], { encoding: "utf8" });
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function draw(result) {
  assert.equal(result.status, 0, result.stderr);
  return JSON.parse(JSON.parse(result.stdout).calls.find(call => call.startsWith("meshDraw:")).slice(9));
}

function mesh(normals = true) {
  return Buffer.from(encodeMesh(
    [-2, -1, 0, 2, -1, 0, 0, 1, 0],
    normals ? [0, 0, 1, 0, 0, 1, 0, 0, 1] : null,
    [0, 0, 1, 0, 0.5, 1], [0, 1, 2],
  ));
}

test("loads indexed meshes from both header formats and supplies face normals", () => {
  const padded = mesh();
  const nativeCooked = Buffer.concat([padded.subarray(0, 20), padded.subarray(24)]);
  for (const data of [padded, nativeCooked, mesh(false)]) {
    const result = draw(run(data, "assets/triangle.gltf"));
    assert.equal(result.mesh, "assets/triangle.gltf");
    assert.equal(result.shape, "sphere");
    assert.deepEqual(result.vertices, [-2, -1, 0, 0, 0, 1, 2, -1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1]);
  }
  const reordered = Buffer.from(encodeMesh(
    [-2, -1, 0, 2, -1, 0, 0, 1, 0], null, [0, 0, 1, 0, 0.5, 1], [2, 0, 1],
  ));
  const indexed = draw(run(reordered));
  assert.deepEqual(indexed.vertices, [0, 1, 0, 0, 0, 1, -2, -1, 0, 0, 0, 1, 2, -1, 0, 0, 0, 1]);
  assert.deepEqual(indexed.uvs, [0.5, 1, 0, 0, 1, 0]);
});

test("rejects malformed or missing mesh resources", () => {
  const truncated = mesh().subarray(0, 25);
  const outOfBounds = mesh();
  outOfBounds.writeUInt16LE(3, outOfBounds.length - 2);
  const invalidFloat = mesh();
  invalidFloat.writeFloatLE(NaN, 24);
  const invalidNormal = mesh();
  invalidNormal.writeFloatLE(Infinity, 36);
  const invalidUv = mesh();
  invalidUv.writeFloatLE(NaN, 48);
  const invalidVersion = mesh();
  invalidVersion.writeUInt32LE(2, 4);
  const invalidFlags = mesh();
  invalidFlags.writeUInt32LE(2, 16);
  for (const bytes of [truncated, outOfBounds, invalidFloat, invalidNormal, invalidUv, invalidVersion, invalidFlags, Buffer.alloc(20)]) {
    const result = run(bytes);
    assert.notEqual(result.status, 0);
    assert.match(result.stderr, /not a Marino mesh/);
  }
  const missing = run(null);
  assert.notEqual(missing.status, 0);
  assert.match(missing.stderr, /was not found/);
});

test("mesh paths survive snapshots and can be changed through stage.set", () => {
  const result = run(mesh(), asset, [
    { op: "capture" }, { op: "set", id: "model", fields: { mesh: "" } },
    { op: "meshDraw", id: "model" },
    { op: "set", id: "model", fields: { mesh: "assets/triangle.gltf" } },
    { op: "meshDraw", id: "model" },
  ]);
  assert.equal(result.status, 0, result.stderr);
  const calls = JSON.parse(result.stdout).calls;
  const snapshot = JSON.parse(calls[0].slice(8));
  assert.equal(snapshot.nodes[0].components[0].fields.mesh, asset);
  assert.equal(JSON.parse(calls[1].slice(9)).vertices, null);
  assert.equal(JSON.parse(calls[2].slice(9)).vertices.length, 18);
  const restored = run(mesh(), "", [
    { op: "apply", value: snapshot }, { op: "meshDraw", id: "model" },
  ]);
  assert.equal(draw(restored).mesh, asset);
  assert.equal(draw(restored).vertices.length, 18);
});

test("reads actual cooked glTF bytes embedded by the project builder", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-mesh-project-"));
  const project = path.join(dir, "sample");
  const assets = path.join(project, "assets");
  try {
    mkdirSync(assets, { recursive: true });
    writeFileSync(path.join(project, "sample.mfproj"), JSON.stringify({ application: { name: "Sample" } }));
    copyFileSync(path.join(tools, "fixtures", "triangle.gltf"), path.join(assets, "triangle.gltf"));
    const bytes = Buffer.alloc(36);
    [0, 0, 0, 4, 0, 0, 0, 4, 0].forEach((value, index) => bytes.writeFloatLE(value, index * 4));
    writeFileSync(path.join(assets, "triangle.bin"), bytes);
    writeFileSync(path.join(assets, "triangle.gltf.import.json"), JSON.stringify({ importer: "mesh", source: "triangle.gltf" }));
    const generated = path.join(dir, "EmbeddedResourceData.cs");
    execFileSync("python", [path.join(tools, "embed_resources.py"), "--platform", "csharp",
      "--project-dir", project, "--output", generated], { encoding: "utf8" });
    assert.ok(readFileSync(generated, "utf8").includes(asset));
    const cooked = readFileSync(path.join(project, "imported", "assets", "triangle.gltf.mesh"));
    assert.deepEqual(draw(run(cooked)).vertices, [0, 0, 0, 0, 0, 1, 4, 0, 0, 0, 0, 1, 0, 4, 0, 0, 0, 1]);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
