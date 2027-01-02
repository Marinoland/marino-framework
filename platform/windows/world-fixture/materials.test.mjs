import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";
import { primitiveMesh } from "../../web/world-sim.js";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = process.env.MARINO_WORLD_FIXTURE || path.join(here, "bin", "world-fixture.dll");
const tools = path.resolve(here, "..", "..", "..", "tools");
const material = "assets/test.material.json";
const draw = { op: "meshDraw", id: "model" };

function run(document, steps = [draw], initial = material) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-material-"));
  const fixture = path.join(dir, "test.json");
  try {
    const files = { "test.scene": { objects: [
      { id: "model", x: 1, components: [{ type: "mesh", material: initial }] },
    ] } };
    if (document !== undefined) files[material] = document;
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps }));
    return spawnSync("dotnet", [native, fixture], { encoding: "utf8" });
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function calls(result) {
  assert.equal(result.status, 0, result.stderr);
  return JSON.parse(result.stdout).calls;
}

test("loads material defaults, color, albedo and alpha cutouts", () => {
  const basic = JSON.parse(calls(run({ shader: "lit" }))[0].slice(9));
  assert.equal(basic.materialPath, material);
  assert.deepEqual(basic.material, { shader: "lit", color: "#ffffff", albedo: "", cutoff: 0, blend: "opaque" });
  const textured = JSON.parse(calls(run({ shader: "unlit", color: "#ff8080", albedo: "assets/tile.png",
    cutoff: 0.4, blend: "alpha" }))[0].slice(9));
  assert.deepEqual(textured.material, { shader: "unlit", color: "#ff8080", albedo: "assets/tile.png", cutoff: 0.4, blend: "alpha" });
});

test("loads alpha-blended materials without a cutoff", () => {
  const document = { shader: "unlit", blend: "alpha", color: "#ff000080" };
  const result = JSON.parse(calls(run(document))[0].slice(9));
  assert.equal(result.material.blend, "alpha");
  assert.equal(result.material.cutoff, 0);
  const saved = JSON.parse(calls(run(document, [{ op: "capture" }]))[0].slice(8));
  const restored = JSON.parse(calls(run(document, [{ op: "apply", value: saved }, draw], ""))[0].slice(9));
  assert.equal(restored.material.blend, "alpha");
});

test("rejects invalid material data", () => {
  const cases = [
    [undefined, /was not found/], ["{bad", /not valid JSON/], [[], /a material must be an object/],
    [{ shader: "toon" }, /shader must be lit or unlit/],
    [{ shader: "lit", blend: "add" }, /blend must be/],
    [{ shader: "lit", cutoff: 1.1 }, /cutoff must be/],
    [{ shader: "lit", cutoff: -1 }, /cutoff must be/],
    [{ shader: "lit", color: "red" }, /color must be/],
  ];
  for (const [document, message] of cases) {
    const result = run(document);
    assert.notEqual(result.status, 0);
    assert.match(result.stderr, message);
  }
});

test("material changes and snapshots retain authored paths and reject invalid restores atomically", () => {
  const document = { shader: "unlit", color: "#0080ff" };
  const first = calls(run(document, [{ op: "capture" }]));
  const saved = JSON.parse(first[0].slice(8));
  assert.equal(saved.nodes[0].components[0].fields.material, material);
  const restored = calls(run(document, [
    { op: "apply", value: saved }, draw,
    { op: "set", id: "model", fields: { material: "" } }, draw,
  ], ""));
  assert.equal(JSON.parse(restored[0].slice(9)).materialPath, material);
  assert.equal(JSON.parse(restored[1].slice(9)).material, null);
  saved.nodes[0].x = 9;
  saved.nodes[0].components[0].fields.material = "missing.material.json";
  const rejected = run(document, [{ op: "tryApply", value: saved }], "");
  const body = JSON.parse(rejected.stdout);
  assert.match(body.calls[0], /^applyError:/);
  assert.equal(body.nodes[0].x, 1);
});

test("builder embeds a material albedo reached from a scene", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-material-project-"));
  try {
    const project = path.join(dir, "sample");
    const assets = path.join(project, "assets");
    mkdirSync(assets, { recursive: true });
    writeFileSync(path.join(project, "sample.mfproj"), JSON.stringify({ application: { name: "Sample" } }));
    writeFileSync(path.join(project, "test.scene"), JSON.stringify({ objects: [
      { id: "model", components: [{ type: "mesh", material }] },
      { id: "prefab", component: "mesh.component", material: "assets/other.json" },
    ] }));
    writeFileSync(path.join(project, "mesh.component"), JSON.stringify({ type: "mesh" }));
    writeFileSync(path.join(assets, "test.material.json"), JSON.stringify({ shader: "unlit", albedo: "assets/tile.png" }));
    writeFileSync(path.join(assets, "other.json"), JSON.stringify({ shader: "lit", albedo: "assets/other.png" }));
    writeFileSync(path.join(assets, "tile.png"), Buffer.from([137, 80, 78, 71]));
    writeFileSync(path.join(assets, "other.png"), Buffer.from([137, 80, 78, 71]));
    const output = path.join(dir, "Embedded.cs");
    execFileSync("python", [path.join(tools, "embed_resources.py"), "--platform", "csharp",
      "--project-dir", project, "--output", output], { encoding: "utf8" });
    const source = readFileSync(output, "utf8");
    assert.ok(source.includes(material));
    assert.ok(source.includes("assets/tile.png"));
    assert.ok(source.includes("assets/other.png"));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("primitive UVs match authored web geometry, including round seams and caps", () => {
  const shapes = ["box", "plane", "quad", "sphere", "capsule", "cylinder"];
  const result = calls(run(undefined, shapes.map(shape => ({ op: "primitiveMesh", shape })), ""));
  const key = values => values.map(value => Math.abs(value) < 1e-5 ? 0 : Number(value.toFixed(5))).join(",");
  for (let shapeIndex = 0; shapeIndex < shapes.length; shapeIndex++) {
    const shape = shapes[shapeIndex];
    const actual = JSON.parse(result[shapeIndex].slice("primitiveMesh:".length));
    const expected = primitiveMesh(shape);
    const nativePoints = new Set();
    for (let i = 0; i < actual.vertices.length / 6; i++)
      nativePoints.add(key([...actual.vertices.slice(i * 6, i * 6 + 6), ...actual.uvs.slice(i * 2, i * 2 + 2)]));
    const webPoints = new Set();
    for (const i of expected.indices)
      webPoints.add(key([...expected.positions.slice(i * 3, i * 3 + 3),
        ...expected.normals.slice(i * 3, i * 3 + 3), ...expected.uvs.slice(i * 2, i * 2 + 2)]));
    assert.deepEqual(nativePoints, webPoints, shape);
  }
});
