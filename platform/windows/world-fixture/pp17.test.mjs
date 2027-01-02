import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "bin", "world-fixture.dll");

function run(steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-pp17-"));
  const fixture = path.join(dir, "test.json");
  writeFileSync(fixture, JSON.stringify({ files: { "test.scene": { objects: [] } }, scene: "test.scene", steps }));
  try {
    const actual = (() => { const r = spawnSync("dotnet", [native, fixture], { encoding: "utf8" }); assert.equal(r.status, 0, r.stderr); return JSON.parse(r.stdout); })();
    const expected = (() => { const r = spawnSync(process.execPath, [web, fixture], { encoding: "utf8" }); assert.equal(r.status, 0, r.stderr); return JSON.parse(r.stdout); })();
    assert.deepEqual(actual.calls, expected.calls);
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("a host spawn arrives on the peer and a field follows on the state message", () => {
  const result = run([
    { op: "replPeer", id: "peer" },
    { op: "replicate", path: "coin.component" },
    { op: "replSpawn", id: "coin", path: "coin.component", x: 1, y: 2, z: 3, owner: "host" },
    { op: "replNode", peer: "peer", id: "coin" },
    { op: "replMutate", id: "coin", fields: { score: 4 } },
    { op: "replPublish" },
    { op: "replNode", peer: "peer", id: "coin" },
    { op: "replKinds", peer: "peer" },
  ]);
  assert.deepEqual(result.calls, [
    'replNode:peer:coin:{"x":1,"y":2,"z":3,"fields":{}}',
    'replNode:peer:coin:{"x":1,"y":2,"z":3,"fields":{"score":4}}',
    'replKinds:peer:["spawn","state"]',
  ]);
});

test("an owner call runs and a non-owner call does not", () => {
  const result = run([
    { op: "replPeer", id: "owner" },
    { op: "replSpawn", id: "pawn", path: "pawn.component", owner: "owner" },
    { op: "replRemote", caller: "owner", id: "pawn", name: "onHit", value: 1 },
    { op: "replCalls", peer: "owner" },
    { op: "replRemote", caller: "other", id: "pawn", name: "onHit", value: 2 },
    { op: "replCalls", peer: "owner" },
    { op: "replRemote", caller: "host", id: "pawn", name: "onHit", value: null },
    { op: "replCalls", peer: "owner" },
    { op: "replKinds", peer: "owner" },
  ]);
  assert.deepEqual(result.calls, [
    "replRemote:owner:pawn:true",
    "replCalls:owner:1",
    "replRemote:other:pawn:false",
    "replCalls:owner:1",
    "replRemote:host:pawn:true",
    "replCalls:owner:2",
    'replKinds:owner:["spawn","call","call"]',
  ]);
});

test("a far peer misses the moving node and a near peer receives it", () => {
  const result = run([
    { op: "replPeer", id: "near", x: 1 },
    { op: "replPeer", id: "far", x: 100 },
    { op: "replSpawn", id: "mover", path: "pawn.component", x: 0, y: 0, z: 0, owner: "host" },
    { op: "replInterest", id: "mover", radius: 10 },
    { op: "replMutate", id: "mover", x: 2 },
    { op: "replPublish" },
    { op: "replKinds", peer: "near" },
    { op: "replKinds", peer: "far" },
    { op: "replNode", peer: "near", id: "mover" },
    { op: "replNode", peer: "far", id: "mover" },
  ]);
  assert.deepEqual(result.calls, [
    'replKinds:near:["spawn","state"]',
    'replKinds:far:["spawn"]',
    'replNode:near:mover:{"x":2,"y":0,"z":0,"fields":{}}',
    'replNode:far:mover:{"x":0,"y":0,"z":0,"fields":{}}',
  ]);
});

test("remove reaches every peer and clears the replicated node", () => {
  const result = run([
    { op: "replPeer", id: "near", x: 1 },
    { op: "replPeer", id: "far", x: 100 },
    { op: "replSpawn", id: "mover", path: "pawn.component", owner: "host" },
    { op: "replInterest", id: "mover", radius: 10 },
    { op: "replRemove", id: "mover" },
    { op: "replKinds", peer: "near" },
    { op: "replKinds", peer: "far" },
    { op: "replNode", peer: "near", id: "mover" },
    { op: "replNode", peer: "far", id: "mover" },
  ]);
  assert.deepEqual(result.calls, [
    'replKinds:near:["spawn","remove"]',
    'replKinds:far:["spawn","remove"]',
    'replNode:near:mover:null',
    'replNode:far:mover:null',
  ]);
});
