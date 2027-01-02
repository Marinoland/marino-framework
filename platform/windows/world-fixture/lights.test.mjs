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

function run(files, steps, options = {}) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-pp13-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps, ...options }));
    const actual = (() => { const result = spawnSync("dotnet", [native, fixture], { encoding: "utf8" }); assert.equal(result.status, 0, result.stderr); return JSON.parse(result.stdout); })();
    if (options.oracle !== false) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
      assert.deepEqual(actual.calls, expected.calls);
      if (actual.draw) {
        const colors = (result) => result.draw.filter((item) => item.kind === "sprite")
          .map((item) => [item.id, item.color]);
        assert.deepEqual(colors(actual), colors(expected));
      }
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

const spriteScene = (lampX, extra = {}) => ({
  "test.scene": {
    ...extra,
    objects: [
      { id: "mark", x: 0, y: 0, z: 0, components: [
        { type: "sprite", lit: true, space: "world", color: "#ffffff", width: 1, height: 1 },
      ] },
      { id: "lamp", x: lampX, y: 0, z: 0, components: [
        { type: "light", kind: "point", color: "#ffffff", intensity: 1, range: 10 },
      ] },
    ],
  },
});

test("point light keeps the tint at the sprite and halves it at range", () => {
  const near = run(spriteScene(0), [{ op: "frame", dt: 0.016 }]);
  if (near.draw) assert.equal(near.draw.find((item) => item.kind === "sprite").color, "#ffffff");
  const far = run(spriteScene(10), [{ op: "frame", dt: 0.016 }]);
  if (far.draw) assert.equal(far.draw.find((item) => item.kind === "sprite").color, "#808080");
});

test("a lit sprite with no light is black like the web oracle", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "mark", components: [
        { type: "sprite", lit: true, space: "world", color: "#ffffff", width: 1, height: 1 },
      ] },
    ] },
  }, [{ op: "frame", dt: 0.016 }]);
  if (result.draw) assert.equal(result.draw.find((item) => item.kind === "sprite").color, "#000000");
});

test("linear fog at the midpoint is 0.5 and omitted fog is 0", () => {
  const fogged = run({ "test.scene": { fog: { color: "#101418", mode: "linear", start: 10, end: 40 },
    objects: [{ id: "cube", components: [{ type: "mesh", color: "#ffffff" }] }] } }, [
    { op: "fogFactor", distance: 25 },
    { op: "fogFactor", distance: 5 },
    { op: "fogFactor", distance: 50 },
    { op: "renderInfo" },
  ]);
  assert.ok(fogged.calls.includes("fogFactor:25:0.5"));
  assert.ok(fogged.calls.includes("fogFactor:5:0"));
  assert.ok(fogged.calls.includes("fogFactor:50:1"));
  assert.equal(JSON.parse(fogged.calls.find((line) => line.startsWith("renderInfo:")).slice(11)).fog.mode, "linear");
  const plain = run({ "test.scene": { objects: [{ id: "cube", components: [{ type: "mesh" }] }] } }, [
    { op: "fogFactor", distance: 25 }, { op: "renderInfo" },
  ]);
  assert.ok(plain.calls.includes("fogFactor:25:0"));
  assert.equal(JSON.parse(plain.calls.find((line) => line.startsWith("renderInfo:")).slice(11)).fog, null);
});

test("sky keeps the scene color and falls back to null when omitted", () => {
  const withSky = run({ "test.scene": { sky: "#112233", objects: [{ id: "cube", components: [{ type: "mesh" }] }] } }, [
    { op: "renderInfo" },
  ]);
  const info = JSON.parse(withSky.calls.find((line) => line.startsWith("renderInfo:")).slice(11));
  assert.equal(info.sky, "#112233");
  assert.deepEqual(info.quality, { shadows: true });
  const plain = run({ "test.scene": { objects: [{ id: "cube", components: [{ type: "mesh" }] }] } }, [{ op: "renderInfo" }]);
  assert.equal(JSON.parse(plain.calls.find((line) => line.startsWith("renderInfo:")).slice(11)).sky, null);
});

test("extra lights past four log the limit once", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "mark", components: [{ type: "sprite", lit: true, space: "world", color: "#ffffff" }] },
      { id: "a", components: [{ type: "light", kind: "point" }] },
      { id: "b", components: [{ type: "light", kind: "point" }] },
      { id: "c", components: [{ type: "light", kind: "point" }] },
      { id: "d", components: [{ type: "light", kind: "point" }] },
      { id: "e", components: [{ type: "light", kind: "point" }] },
    ] },
  }, [
    { op: "logs" },
    { op: "frame", dt: 0.016 },
    { op: "logs" },
  ]);
  const logs = result.calls.filter((line) => line.startsWith("logs:")).map((line) => JSON.parse(line.slice(5)));
  assert.ok(logs.length >= 1);
  for (const entry of logs) assert.deepEqual(entry, ["Light limit is 4."]);
  assert.equal(logs.length, 2);
});

test("directional light with shadow records one 1024 depth pass and color samples it", () => {
  const scene = {
    "test.scene": { objects: [
      { id: "sun", components: [{ type: "light", kind: "directional", shadow: true }] },
    ] },
  };
  const on = run(scene, [{ op: "shadowPasses" }, { op: "setQuality", shadows: false },
    { op: "shadowPasses" }, { op: "renderInfo" }]);
  const passes = on.calls.filter((line) => line.startsWith("shadowPasses:"))
    .map((line) => JSON.parse(line.slice(13)));
  assert.deepEqual(passes[0], [
    { pass: "depth", size: 1024, bias: 0.005, clamp: 50 },
    { pass: "color", samples: true },
  ]);
  assert.deepEqual(passes[1], [{ pass: "color" }]);
  const quality = on.calls.find((line) => line.startsWith("renderInfo:"));
  assert.equal(JSON.parse(quality.slice(11)).quality.shadows, false);
  const noShadow = run({ "test.scene": { objects: [
    { id: "sun", components: [{ type: "light", kind: "directional" }] },
  ] } }, [{ op: "shadowPasses" }]);
  assert.ok(noShadow.calls.includes("shadowPasses:[{\"pass\":\"color\"}]"));
});
