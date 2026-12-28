import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "world-fixture");
const script = {
  type: "script",
  awake: { function: "pawn.awake()" },
  onEnable: { function: "pawn.enable()" },
  onDisable: { function: "pawn.disable()" },
};

function run(steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-android-pool-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: {
        "ui/test.scene": { objects: [] },
        "ui/shot.component": {
          components: [{ type: "sprite" }, script],
          children: [{ id: "child", x: 2, components: [{ type: "sprite" }, script] }],
        },
      },
      scene: "ui/test.scene", steps,
    }));
    return [
      spawnSync(process.execPath, [web, fixture], { encoding: "utf8" }),
      spawnSync(native, [fixture], { encoding: "utf8" }),
    ];
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("pools create unique child ids, expand, reuse objects, and dispatch lifecycle calls", () => {
  const [oracle, nativeResult] = run([
    { op: "pool", path: "ui/shot.component", count: 1 },
    { op: "acquire", pool: "pool-1", x: 10, y: 20, z: 0 },
    { op: "acquire", pool: "pool-1", x: 30, y: 40, z: 0 },
    { op: "release", id: "node-1" },
    { op: "acquire", pool: "pool-1", x: 50, y: 60, z: 0 },
    { op: "release", id: "missing" },
  ]);
  assert.equal(oracle.status, 0, oracle.stderr);
  assert.equal(nativeResult.status, 0, nativeResult.stderr);
  const expected = JSON.parse(oracle.stdout);
  const actual = JSON.parse(nativeResult.stdout);
  assert.deepEqual(actual.calls, expected.calls);
  assert.deepEqual(
    actual.nodes.map(({ id, x, y, z, parent }) => ({ id, x, y, z, parent })),
    expected.nodes.map(({ id, x, y, z, parent }) => ({ id, x, y, z, parent })),
  );
  assert.deepEqual(actual.calls.filter((call) => call.startsWith("acquire:")),
    ["acquire:node-1", "acquire:node-3", "acquire:node-1"]);
  assert.equal(actual.nodes.find((node) => node.id === "node-2").x, 52);
});

test("pool expansion stops at twice the initial size", () => {
  const [oracle, nativeResult] = run([
    { op: "pool", path: "ui/shot.component", count: 1 },
    { op: "acquire", pool: "pool-1", x: 0, y: 0, z: 0 },
    { op: "acquire", pool: "pool-1", x: 0, y: 0, z: 0 },
    { op: "acquire", pool: "pool-1", x: 0, y: 0, z: 0 },
  ]);
  for (const result of [oracle, nativeResult]) {
    assert.notEqual(result.status, 0);
    assert.equal(result.stderr.trim(), "Pool 'pool-1' is exhausted.");
  }
});
