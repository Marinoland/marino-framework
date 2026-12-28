import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";
import { bakeNav, navQuery } from "../../web/world-sim.js";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = path.join(here, "bin", "world-fixture.dll");
const navPath = "imported/level.gltf.nav";
const tools = path.resolve(here, "..", "..", "..", "tools");
const point = (x, z, y = 0) => ({ x, y, z });
const query = (from, to, path = navPath) => ({ op: "navPath", path, from, to });

function run(nav, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-nav-"));
  const fixture = path.join(dir, "test.json");
  try {
    const files = { "test.scene": { objects: [] } };
    if (nav !== undefined) files[navPath] = nav;
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps }));
    return JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function result(call) {
  assert.ok(call.startsWith("navPath:"));
  return JSON.parse(call.slice("navPath:".length));
}

test("cooked mesh routes around a hole and matches the web search", () => {
  function quad(x0, z0, x1, z1) {
    return [
      [point(x0, z0), point(x1, z0), point(x0, z1)],
      [point(x1, z0), point(x1, z1), point(x0, z1)],
    ];
  }
  const triangles = [
    ...quad(0, 0, 4, 1.5), ...quad(0, 2.5, 4, 4),
    ...quad(0, 1.5, 1.5, 2.5), ...quad(2.5, 1.5, 4, 2.5),
  ];
  const settings = { cell: 0.3, radius: 0.4, slope: 45 };
  const nav = bakeNav(triangles, settings);
  const vertices = triangles.flat();
  const cooker = [
    "import json,sys",
    "sys.path.insert(0,sys.argv[1])",
    "from cook_assets import baked_nav",
    "data=json.load(sys.stdin)",
    "sys.stdout.buffer.write(baked_nav(data['position'],data['indices'],data['settings']))",
  ].join(";");
  const baked = JSON.parse(execFileSync("python", ["-c", cooker, tools], {
    encoding: "utf8", input: JSON.stringify({
      position: vertices.flatMap(p => [p.x, p.y, p.z]),
      indices: vertices.map((_, index) => index), settings,
    }),
  }));
  const from = point(0.5, 0.5), to = point(3.5, 3.5);
  const actual = result(run(baked, [query(from, to)]).calls[0]);
  assert.deepEqual(actual, navQuery(nav, from, to));
  assert.ok(actual.length > 2);
  for (const p of actual) {
    const dx = p.x < 1.5 ? 1.5 - p.x : p.x > 2.5 ? p.x - 2.5 : 0;
    const dz = p.z < 1.5 ? 1.5 - p.z : p.z > 2.5 ? p.z - 2.5 : 0;
    assert.ok(Math.hypot(dx, dz) + 0.3 + 1e-6 >= 0.4);
  }
});

test("obstacles persist until cleared, and disconnected and distant points return null", () => {
  const nav = { cell: 0.5, polygons: [
    { center: point(0, 0, 2), neighbors: [1] },
    { center: point(1, 0, 2), neighbors: [0, 2] },
    { center: point(2, 0, 2), neighbors: [1] },
    { center: point(6, 0, 2), neighbors: [] },
  ] };
  const from = point(0, 0), to = point(2, 0);
  const calls = run(nav, [
    query(from, to),
    { op: "navBlock", path: `./${navPath}`, x: 1, z: 0, radius: 0 },
    query(from, to),
    { op: "navClear", path: navPath },
    query(from, to), query(from, point(6, 0)), query(from, point(20, 0)),
    query(point(-1, 0), from), query(point(-1.01, 0), from),
  ]).calls.map(result);
  assert.deepEqual(calls[0], [point(0, 0, 2), point(1, 0, 2), point(2, 0, 2)]);
  assert.equal(calls[1], null);
  assert.deepEqual(calls[2], calls[0]);
  assert.deepEqual(calls.slice(3, 5), [null, null]);
  assert.deepEqual(calls[5], [point(0, 0, 2)]);
  assert.equal(calls[6], null);
});

test("missing and malformed navmesh resources have predictable results", () => {
  const step = query(point(0, 0), point(1, 0));
  assert.equal(result(run(undefined, [step]).calls[0]), null);
  assert.throws(() => run("{bad", [step]), error => /not valid JSON/.test(error.stderr));
  assert.throws(() => run({ cell: 1, polygons: [
    { center: point(0, 0), neighbors: [5] },
  ] }, [step]), error => /invalid neighbor/.test(error.stderr));
});

test("the project cooker embeds a queryable navmesh from a mesh import", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-nav-project-"));
  const project = path.join(dir, "sample");
  const assets = path.join(project, "assets");
  try {
    mkdirSync(assets, { recursive: true });
    writeFileSync(path.join(project, "sample.mfproj"), JSON.stringify({ application: { name: "Sample" } }));
    copyFileSync(path.join(tools, "fixtures", "triangle.gltf"), path.join(assets, "triangle.gltf"));
    const bytes = Buffer.alloc(36);
    [0, 0, 0, 4, 0, 0, 0, 0, 4].forEach((value, index) => bytes.writeFloatLE(value, index * 4));
    writeFileSync(path.join(assets, "triangle.bin"), bytes);
    writeFileSync(path.join(assets, "triangle.gltf.import.json"), JSON.stringify({
      importer: "mesh", source: "triangle.gltf", nav: { walkable: true, cell: 0.5 },
    }));
    const generated = path.join(dir, "EmbeddedResourceData.cs");
    execFileSync("python", [path.join(tools, "embed_resources.py"), "--platform", "csharp",
      "--project-dir", project, "--output", generated], { encoding: "utf8" });
    assert.ok(readFileSync(generated, "utf8").includes("imported/assets/triangle.gltf.nav"));
    const nav = JSON.parse(readFileSync(path.join(project, "imported", "assets", "triangle.gltf.nav"), "utf8"));
    const route = result(run(nav, [query(point(0.25, 0.25), point(2.25, 0.25))]).calls[0]);
    assert.ok(route.length > 1);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
