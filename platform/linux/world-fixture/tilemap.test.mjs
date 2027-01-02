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
const tileset = { tiles: [{ id: 1, solid: true }, { id: 2 }] };

function run(steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-tile-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: {
        "test.scene": { objects: [
          { id: "map", components: [{ type: "tilemap", tileset: "g.tileset.json",
            cell: 1, columns: 3, rows: 2, data: [0, 1, 0, 2, 0, 1], collision: true }] },
          { id: "hero", x: 1.5, y: 3, components: [{ type: "character2d", radius: 0.4, height: 2 }] },
        ] },
        "g.tileset.json": tileset,
      },
      scene: "test.scene",
      steps,
    }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("external tile data loads for each prefab instance", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-tile-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: {
        "test.scene": { objects: [{ id: "one", component: "map.component" }, { id: "two", component: "map.component" }] },
        "map.component": { components: [{ type: "tilemap", columns: 2, rows: 1, dataFile: "map-data.json" }] },
        "map-data.json": [1, 2],
      },
      scene: "test.scene",
      steps: [
        { op: "tile", id: "one", column: 1, row: 0 },
        { op: "setTile", id: "one", column: 1, row: 0, tile: 0 },
        { op: "tile", id: "two", column: 1, row: 0 },
      ],
    }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, ["tile:one:2", "tile:two:2"]);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("a circle rests on one merged solid row", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-tile-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: {
        "test.scene": { objects: [
          { id: "map", components: [{ type: "tilemap", tileset: "g.tileset.json",
            cell: 1, columns: 3, rows: 1, data: [1, 1, 1], collision: true }] },
          { id: "ball", x: 0.5, y: 2, components: [{ type: "body2d" },
            { type: "circle2d", radius: 0.5 }] },
        ] },
        "g.tileset.json": tileset,
      },
      scene: "test.scene",
      steps: [{ op: "setGravity", x: 0, y: -10 }, ...Array(50).fill({ op: "frame", dt: 0.02 })],
    }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    const actualBall = actual.nodes.find((node) => node.id === "ball");
    const expectedBall = expected.nodes.find((node) => node.id === "ball");
    assert.equal(actualBall.y, expectedBall.y);
    assert.equal(actualBall.y, 1.5);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("tile edits, draw records, paths, and blocking match Web", () => {
  const calls = run([
    { op: "tile", id: "map", column: 1, row: 0 },
    { op: "tileDraw", id: "map" },
    { op: "path", id: "map", fromColumn: 0, fromRow: 0, toColumn: 2, toRow: 1 },
    { op: "path", id: "map", fromColumn: 0, fromRow: 0, toColumn: 2, toRow: 0 },
    { op: "move2d", id: "hero", dx: 0, dy: -3 },
    { op: "setTile", id: "map", column: 1, row: 0, tile: 0 },
    { op: "tile", id: "map", column: 1, row: 0 },
  ]).calls;
  assert.equal(calls[0], "tile:map:1");
  assert.equal(calls.includes("move2d:hero:1.5:2:true"), true);
  assert.equal(calls.at(-1), "tile:map:0");
});
