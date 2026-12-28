import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = path.join(here, "bin", "world-fixture.dll");
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");

function run(scene, steps, platform = "native", files = {}) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-camera-mask-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({ files: { ...files, "test.scene": scene }, scene: "test.scene", steps }));
    return JSON.parse(execFileSync(platform === "native" ? "dotnet" : process.execPath,
      [platform === "native" ? native : web, file], { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("camera masks select world visuals by node layer without hiding screen sprites", () => {
  const objects = [
    { id: "mixed#id", layer: 31, components: [
      { type: "mesh" }, { type: "sprite", space: "world" }, { type: "sprite", space: "screen" },
    ] },
    { id: "hidden", layer: 0, components: [{ type: "sprite", space: "world" }] },
    { id: "hud", layer: 0, components: [{ type: "sprite" }] },
  ];
  for (const mask of [2147483648, -2147483648]) {
    const calls = run({ objects: [
      { id: "camera", z: 10, components: [{ type: "camera", mask }] }, ...objects,
    ] }, [{ op: "drawIds" }, { op: "set", id: "hidden", fields: { layer: 31 } }, { op: "drawIds" }]).calls;
    assert.deepEqual(calls, [
      "drawIds:mixed#id#0,mixed#id#1,mixed#id#2,hud",
      "drawIds:mixed#id#0,mixed#id#1,mixed#id#2,hidden,hud",
    ]);
  }
  const calls = run({ camera: { mask: 4294967296 }, objects }, [{ op: "drawIds" }]).calls;
  assert.deepEqual(calls, ["drawIds:mixed#id#2,hud"]);
});

test("camera masks round-trip with web snapshots", () => {
  const scene = { objects: [
    { id: "camera", components: [{ type: "camera", mask: -2147483648 }] },
  ] };
  for (const [source, target] of [["native", "web"], ["web", "native"]]) {
    const saved = JSON.parse(run(scene, [{ op: "capture" }], source).calls[0].slice(8));
    assert.equal(saved.nodes[0].components[0].fields.mask, -2147483648);
    const roundTrip = JSON.parse(run(scene, [{ op: "apply", value: saved }, { op: "capture" }], target)
      .calls[0].slice(8));
    assert.equal(roundTrip.nodes[0].components[0].fields.mask, -2147483648);
    saved.nodes[0].x = 9;
    saved.nodes[0].components[0].fields.mask = 1.5;
    const rejected = run(scene, [{ op: "tryApply", value: saved }]);
    assert.match(rejected.calls[0], /^applyError:mask must be an integer/);
    assert.equal(rejected.nodes[0].x, 0);
  }
});

test("camera masks filter generated world glyphs, particles, and tile cells", () => {
  const font = { size: 1, lineHeight: 1, glyphs: {
    A: { advance: 1, width: 1, height: 1, u0: 0, v0: 0, u1: 1, v1: 1 },
  } };
  const scene = { objects: [
    { id: "camera", z: 10, components: [{ type: "camera", mask: 2 }] },
    ...[0, 1].flatMap(layer => [
      { id: `text${layer}`, layer, components: [{ type: "text", font: "font.json", text: "A", space: "world" }] },
      { id: `particles${layer}`, layer, components: [{ type: "particles", space: "world" }] },
      { id: `map${layer}`, layer, components: [{ type: "tilemap", columns: 1, rows: 1, data: [1] }] },
    ]),
    { id: "screen", layer: 0, components: [{ type: "text", font: "font.json", text: "A" }] },
  ] };
  const calls = run(scene, [
    { op: "emit", id: "particles0", count: 1 }, { op: "emit", id: "particles1", count: 1 },
    { op: "drawIds" },
  ], "native", { "font.json": font }).calls;
  assert.deepEqual(calls, ["drawIds:text1#glyph0,particles1#particle0,map1#0,0,screen#glyph0"]);
});

test("camera masks reject noninteger authored values", () => {
  assert.throws(() => run({ objects: [
    { id: "camera", components: [{ type: "camera", mask: 0.5 }] },
  ] }, []));
  assert.throws(() => run({ camera: { mask: 0.5 }, objects: [] }, []));
});

test("scene camera fields update the first camera component without replacing other cameras", () => {
  const scene = { camera: { x: 3, fov: 65 }, objects: [
    { id: "rig", x: 10, components: [{ type: "sprite", enabled: false }], children: [
      { id: "eye", x: 1, z: 10, components: [{ type: "camera", fov: 35, near: 2, far: 30, mask: 2 }] },
    ] },
    { id: "second", z: 8, components: [{ type: "camera", fov: 40 }] },
  ] };
  const result = run(scene, [{ op: "capture" }]);
  const saved = JSON.parse(result.calls[0].slice(8));
  const eye = saved.nodes.find(node => node.id === "eye");
  assert.equal(eye.x, 3);
  assert.equal(result.nodes.find(node => node.id === "eye").x, 13);
  assert.equal(eye.components[0].fields.fov, 65);
  assert.equal(eye.components[0].fields.near, 2);
  assert.equal(eye.components[0].fields.mask, 2);
  assert.equal(saved.nodes.find(node => node.id === "second").components[0].fields.fov, 40);
});
