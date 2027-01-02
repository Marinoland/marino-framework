import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "world-fixture");
const tileset = { tiles: [{ id: 1, solid: true }, { id: 2 }] };

function run(files, steps, compare = true) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-tile-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    if (compare) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
      assert.deepEqual(actual.calls, expected.calls);
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("tile edits and tile draw records match Web", () => {
  const calls = run({
    "test.scene": { objects: [{ id: "map", components: [{ type: "tilemap", tileset: "g.tileset.json",
      cell: 2, columns: 3, rows: 2, data: [0, 1, 0, 2, 0, 1], collision: true }] }] },
    "g.tileset.json": tileset,
  }, [
    { op: "tile", id: "map", column: 1, row: 0 },
    { op: "tileDraw", id: "map" },
    { op: "setTile", id: "map", column: 1, row: 0, tile: 0 },
    { op: "tile", id: "map", column: 1, row: 0 },
  ]).calls;
  assert.equal(calls[0], "tile:map:1");
  assert.equal(calls.at(-1), "tile:map:0");
});

test("paths and tile rows block characters", () => {
  const calls = run({
    "test.scene": { objects: [
      { id: "map", components: [{ type: "tilemap", tileset: "g.tileset.json",
        cell: 1, columns: 3, rows: 1, data: [1, 1, 1], collision: true }] },
      { id: "hero", x: 1.5, y: 3, components: [{ type: "character2d", radius: 0.4, height: 2 }] },
    ] },
    "g.tileset.json": tileset,
  }, [
    { op: "move2d", id: "hero", dx: 0, dy: -3 },
    { op: "path", id: "map", fromColumn: 0, fromRow: 0, toColumn: 2, toRow: 0 },
  ]).calls;
  assert.equal(calls[0], "move2d:hero:1.5:2:true");
  assert.equal(calls[1], "path:map:null");
});

test("external tile data loads for each prefab instance", () => {
  const calls = run({
    "test.scene": { objects: [{ id: "one", component: "map.component" }, { id: "two", component: "map.component" }] },
    "map.component": { components: [{ type: "tilemap", columns: 2, rows: 1, dataFile: "map-data.json" }] },
    "map-data.json": [1, 2],
  }, [
    { op: "tile", id: "one", column: 1, row: 0 },
    { op: "setTile", id: "one", column: 1, row: 0, tile: 0 },
    { op: "tile", id: "two", column: 1, row: 0 },
  ], false).calls;
  assert.deepEqual(calls, ["tile:one:2", "tile:two:2"]);
});
