import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "bin", "world-fixture.dll");
const tileset = { atlas: "ground.png", tiles: [
  { id: 1, frame: "stone", solid: true }, { id: 2, frame: "grass", solid: false },
] };

function fixture(files, steps, callback) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-tilemap-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({ files, scene: "test.scene", steps }));
    return callback(file);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function run(files, steps, compare = true) {
  return fixture(files, steps, file => {
    const actual = JSON.parse(execFileSync("dotnet", [native, file], { encoding: "utf8" }));
    if (compare) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, file], { encoding: "utf8" }));
      assert.deepEqual(actual.calls, expected.calls);
      assert.equal(actual.nodes.length, expected.nodes.length);
      for (let i = 0; i < actual.nodes.length; i++) {
        assert.equal(actual.nodes[i].id, expected.nodes[i].id);
        for (const axis of ["x", "y", "z"])
          assert.ok(Math.abs(actual.nodes[i][axis] - expected.nodes[i][axis]) < 0.02);
      }
    }
    return actual;
  });
}

test("tile edits update cell visuals and A* paths without cutting blocked corners", () => {
  const result = run({
    "test.scene": { objects: [{ id: "map", x: 10, y: 20, components: [{
      type: "tilemap", tileset: "ground.tileset.json", cell: 2, columns: 3, rows: 3,
      data: [0, 1, 0, 0, 1, 0, 0, 0, 2],
    }] }] },
    "ground.tileset.json": tileset,
  }, [
    { op: "tile", id: "map", column: 1, row: 0 },
    { op: "tileDraw", id: "map" },
    { op: "path", id: "map", fromColumn: 0, fromRow: 0, toColumn: 2, toRow: 0 },
    ...[[0, 1], [1, 2]].map(([column, row]) => ({ op: "setTile", id: "map", column, row, tile: 1 })),
    { op: "path", id: "map", fromColumn: 0, fromRow: 0, toColumn: 2, toRow: 0 },
    { op: "setTile", id: "map", column: 1, row: 0, tile: 0 },
    { op: "tile", id: "map", column: 1, row: 0 },
    { op: "tileDraw", id: "map" },
  ]);
  assert.equal(result.calls[0], "tile:map:1");
  assert.equal(result.calls[1], "tileDraw:map#1,0:12:20:2:2");
  assert.equal(result.calls[4], "path:map:" + JSON.stringify([
    { column: 0, row: 0 }, { column: 0, row: 1 }, { column: 0, row: 2 },
    { column: 1, row: 2 }, { column: 2, row: 2 }, { column: 2, row: 1 }, { column: 2, row: 0 },
  ]));
  assert.equal(result.calls[5], "path:map:null");
  assert.equal(result.calls[6], "tile:map:0");
});

test("solid rows support dynamic bodies and tile edits remove the floor", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "map", components: [{ type: "tilemap", tileset: "ground.tileset.json",
        cell: 1, columns: 3, rows: 1, data: [1, 1, 1], collision: true }] },
      { id: "ball", x: 1.5, y: 4, components: [{ type: "body2d" }, { type: "circle2d", radius: 0.5 }] },
    ] },
    "ground.tileset.json": tileset,
  }, [{ op: "setGravity", x: 0, y: -10 }, ...Array(80).fill({ op: "frame", dt: 0.02 })]);
  assert.ok(Math.abs(result.nodes.find(node => node.id === "ball").y - 1.5) < 0.02);

  const fallen = run({
    "test.scene": { objects: [
      { id: "map", components: [{ type: "tilemap", tileset: "ground.tileset.json",
        cell: 1, columns: 1, rows: 1, data: [1], collision: true }] },
      { id: "ball", x: 0.5, y: 2, components: [{ type: "body2d" }, { type: "circle2d", radius: 0.5 }] },
    ] },
    "ground.tileset.json": tileset,
  }, [
    { op: "setGravity", x: 0, y: -10 }, { op: "setTile", id: "map", column: 0, row: 0, tile: 0 },
    ...Array(50).fill({ op: "frame", dt: 0.02 }),
  ]);
  assert.ok(fallen.nodes.find(node => node.id === "ball").y < 0);
});

test("characters collide with tile rows", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "map", components: [{ type: "tilemap", tileset: "ground.tileset.json",
        cell: 1, columns: 3, rows: 1, data: [1, 1, 1], collision: true }] },
      { id: "hero", x: 1.5, y: 3, components: [{ type: "character2d", radius: 0.4, height: 2 }] },
    ] },
    "ground.tileset.json": tileset,
  }, [{ op: "move2d", id: "hero", dx: 0, dy: -3 }]);
  assert.equal(result.calls[0], "move2d:hero:1.5:2:true");
});

test("tile contacts report distinct map rows and exit when tiles are removed", () => {
  const result = run({
    "test.scene": { objects: [
      ...["a", "b"].map((id, index) => ({
        id: `map-${id}`, x: index * 10, components: [{ type: "tilemap", tileset: "ground.tileset.json",
          cell: 1, columns: 1, rows: 1, data: [1], collision: true }],
      })),
      ...["a", "b"].map((id, index) => ({
        id: `ball-${id}`, x: index * 10 + 0.5, y: 1.4, components: [
          { type: "body2d", gravityScale: 0 }, { type: "circle2d", radius: 0.5 },
          { type: "script", onCollisionEnter: { function: "enter" }, onCollisionExit: { function: "exit" } },
        ],
      })),
    ] },
    "ground.tileset.json": tileset,
  }, [
    { op: "frame", dt: 0.02 },
    { op: "setTile", id: "map-a", column: 0, row: 0, tile: 0 },
    { op: "setTile", id: "map-b", column: 0, row: 0, tile: 0 },
    { op: "frame", dt: 0.02 },
  ], false);
  assert.deepEqual(result.calls, [
    'onCollisionEnter:ball-a:0.02:{"value":"~tile:map-a:0:0"}',
    'onCollisionEnter:ball-b:0.02:{"value":"~tile:map-b:0:0"}',
    'onCollisionExit:ball-a:0.02:{"value":"~tile:map-a:0:0"}',
    'onCollisionExit:ball-b:0.02:{"value":"~tile:map-b:0:0"}',
  ]);
});

test("external tile data is loaded independently for each prefab instance", () => {
  const result = run({
    "test.scene": { objects: [{ id: "one", component: "map.component" }, { id: "two", component: "map.component" }] },
    "map.component": { components: [{ type: "tilemap", columns: 2, rows: 1, dataFile: "map-data.json" }] },
    "map-data.json": [1, 2],
  }, [
    { op: "tile", id: "one", column: 1, row: 0 },
    { op: "setTile", id: "one", column: 1, row: 0, tile: 0 },
    { op: "tile", id: "two", column: 1, row: 0 },
  ], false);
  assert.deepEqual(result.calls, ["tile:one:2", "tile:two:2"]);
});

test("tile id zero remains empty even if listed as solid", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "map", components: [{ type: "tilemap", tileset: "ground.tileset.json",
        cell: 1, columns: 1, rows: 1, collision: true }] },
      { id: "hero", x: 0.5, y: 3, components: [{ type: "character2d", radius: 0.4, height: 2 }] },
    ] },
    "ground.tileset.json": { tiles: [{ id: 0, solid: true }] },
  }, [
    { op: "move2d", id: "hero", dx: 0, dy: -3 },
    { op: "path", id: "map", fromColumn: 0, fromRow: 0, toColumn: 0, toRow: 0 },
  ], false);
  assert.deepEqual(result.calls, ['move2d:hero:0.5:0:false', 'path:map:[{"column":0,"row":0}]']);
});

test("invalid tile coordinates and noninteger values are rejected", () => {
  const files = { "test.scene": { objects: [{ id: "map", components: [{ type: "tilemap" }] }] } };
  for (const [step, message] of [
    [{ op: "tile", id: "map", column: 1, row: 0 }, "Tile coordinate is outside the map."],
    [{ op: "tile", id: "map", column: 0.5, row: 0 }, "Tile coordinate is outside the map."],
    [{ op: "setTile", id: "map", column: 0, row: 0, tile: 1.5 }, "tile must be an integer."],
  ]) {
    fixture(files, [step], file => {
      const result = spawnSync("dotnet", [native, file], { encoding: "utf8" });
      assert.notEqual(result.status, 0);
      assert.match(result.stderr, new RegExp(message.replaceAll(".", "\\.")));
    });
  }
});
