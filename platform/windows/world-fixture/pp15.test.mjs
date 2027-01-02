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

function saveFixture(files, binaryFiles, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-pp15-"));
  const fixture = path.join(dir, "test.json");
  writeFileSync(fixture, JSON.stringify({ files, binaryFiles, scene: "test.scene", steps }));
  return { dir, fixture };
}

function run(files, binaryFiles, steps) {
  const temp = saveFixture(files, binaryFiles, steps);
  try {
    const actual = (() => { const r = spawnSync("dotnet", [native, temp.fixture], { encoding: "utf8" }); assert.equal(r.status, 0, r.stderr); return JSON.parse(r.stdout); })();
    const expected = JSON.parse(execFileSync(process.execPath, [web, temp.fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    return actual;
  } finally {
    rmSync(temp.dir, { recursive: true, force: true });
  }
}

const meshBytes = Buffer.from(encodeMesh(
  [1, 0, 0, 0, 1, 0, 0, 0, 1],
  [0, 0, 1, 0, 0, 1, 0, 0, 1],
  [0, 0, 1, 0, 0, 1],
  [0, 1, 2],
)).toString("base64");
const binaries = { "assets/hero.mesh": meshBytes };
const identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
const meta = { skin: {
  bones: [
    { name: "root", inverseBind: identity },
    { name: "child", inverseBind: [1, 0, 0, -1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1] },
  ],
  joints: [[1, 0, 0, 0], [1, 0, 0, 0], [1, 0, 0, 0]],
  weights: [[1, 0, 0, 0], [1, 0, 0, 0], [1, 0, 0, 0]],
} };
const files = {
  "assets/hero.json": meta,
  "assets/missing.json": { skin: {
    bones: [{ name: "root", inverseBind: identity }, { name: "child", inverseBind: identity }],
    joints: [[1, 0, 0, 0], [1, 0, 0, 0], [1, 0, 0, 0]],
    weights: [[1, 0, 0, 0], [1, 0, 0, 0], [1, 0, 0, 0]],
  } },
  "test.scene": { objects: [
    { id: "root", components: [] },
    { id: "child", x: 1, y: 2, components: [] },
    { id: "hero", components: [{ type: "skin", mesh: "assets/hero.mesh", bones: ["root", "child"] }] },
    { id: "missing", components: [{ type: "skin", mesh: "assets/hero.mesh", bones: ["root"] }] },
  ] },
};

test("the palette moves weighted vertices after clip sampling and skips missing bones", () => {
  const result = run(files, binaries, [
    { op: "meshDraw", id: "hero" },
    { op: "meshDraw", id: "missing" },
    { op: "meshCalls" },
    { op: "sample", id: "hero", time: 0.5, clip: { length: 1, tracks: [
      { path: "bone:child.x", keys: [{ time: 0, value: 1 }, { time: 1, value: 3 }] },
    ] } },
    { op: "meshDraw", id: "hero" },
  ]);
  const draws = result.calls.filter((call) => call.startsWith("meshDraw:")).map((call) => JSON.parse(call.slice(9)));
  assert.deepEqual(draws[0].vertices, [1, 2, 0, 0, 0, 1, 0, 3, 0, 0, 0, 1, 0, 2, 1, 0, 0, 1]);
  assert.deepEqual(draws[1].vertices, [0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1]);
  assert.deepEqual(draws[2].vertices, [2, 2, 0, 0, 0, 1, 1, 3, 0, 0, 0, 1, 1, 2, 1, 0, 0, 1]);
  const calls = JSON.parse(result.calls.find((call) => call.startsWith("meshCalls:")).slice(10));
  assert.ok(calls.every((call) => call.key === ""));
});

test("more than 64 skin bones throws", () => {
  const bones = Array.from({ length: 65 }, (_, index) => "bone" + index);
  const badFiles = { "test.scene": { objects: [
    { id: "hero", components: [{ type: "skin", mesh: "assets/hero.mesh", bones }] },
  ] } };
  const temp = saveFixture(badFiles, binaries, [{ op: "meshDraw", id: "hero" }]);
  try {
    const result = (() => { const r = spawnSync("dotnet", [native, temp.fixture], { encoding: "utf8" }); assert.notEqual(r.status, 0); return r.stderr; })();
    assert.match(result, /Skin 'assets\/hero\.mesh' exceeds 64 bones\./);
  } finally {
    rmSync(temp.dir, { recursive: true, force: true });
  }
});
