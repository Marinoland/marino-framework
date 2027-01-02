import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = process.env.MARINO_WORLD_FIXTURE || path.resolve(here, "..", "build", "world-fixture");
const navPath = "imported/level.gltf.nav";
const point = (x, z, y = 0) => ({ x, y, z });
const query = (from, to, path = navPath) => ({ op: "navPath", path, from, to });

function run(nav, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-nav-"));
  const fixture = path.join(dir, "test.json");
  try {
    const files = { "test.scene": { objects: [] } };
    if (nav !== undefined) files[navPath] = nav;
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("nav paths route, block, and clear", () => {
  const nav = { cell: 0.5, polygons: [
    { center: point(0, 0, 2), neighbors: [1] },
    { center: point(1, 0, 2), neighbors: [0, 2] },
    { center: point(2, 0, 2), neighbors: [1] },
    { center: point(6, 0, 2), neighbors: [] },
  ] };
  const calls = run(nav, [
    query(point(0, 0), point(2, 0)),
    { op: "navBlock", path: navPath, x: 1, z: 0, radius: 0 },
    query(point(0, 0), point(2, 0)),
    { op: "navClear", path: navPath },
    query(point(0, 0), point(2, 0)),
    query(point(0, 0), point(20, 0)),
    query(point(-1, 0), point(0, 0)),
    query(point(-1.01, 0), point(0, 0)),
  ]).calls.map((line) => JSON.parse(line.slice("navPath:".length)));
  assert.deepEqual(calls[0], [point(0, 0, 2), point(1, 0, 2), point(2, 0, 2)]);
  assert.equal(calls[1], null);
  assert.deepEqual(calls[2], calls[0]);
  assert.equal(calls[3], null);
  assert.deepEqual(calls[4], [point(0, 0, 2)]);
  assert.equal(calls[5], null);
});

test("missing navmesh and bad neighbors behave", () => {
  const step = query(point(0, 0), point(1, 0));
  assert.deepEqual(JSON.parse(run(undefined, [step]).calls[0].slice("navPath:".length)), null);
  assert.throws(() => run({ cell: 1, polygons: [{ center: point(0, 0), neighbors: [5] }] }, [step]));
});
