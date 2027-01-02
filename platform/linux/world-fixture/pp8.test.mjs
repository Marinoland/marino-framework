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

function run(files, steps, options = {}) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-pp8-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps, ...options }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    if (options.oracle !== false) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
      assert.deepEqual(actual.calls, expected.calls);
      for (let i = 0; i < actual.nodes.length; i++) {
        assert.equal(actual.nodes[i].id, expected.nodes[i].id);
        for (const axis of ["x", "y", "z"]) {
          assert.ok(Math.abs(actual.nodes[i][axis] - expected.nodes[i][axis]) < 1e-8);
        }
      }
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function callsOf(result, prefix) {
  return result.calls.filter((value) => value.startsWith(prefix))
    .map((value) => JSON.parse(value.slice(prefix.length)));
}

test("trail of three samples and a two-point line match web ribbon records", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "trail", components: [{ type: "trail", length: 3, width: 1, time: 1 }] },
      { id: "line", x: 10, y: 20, rotationZ: 90, scaleX: 2, scaleY: 3,
        components: [{ type: "line", width: 2, points: [{ x: 1, y: 2 }, { x: 2, y: 1 }] }] },
    ] },
  }, [
    { op: "frame", dt: 0.1 },
    { op: "set", id: "trail", fields: { x: 2 } },
    { op: "frame", dt: 0.1 },
    { op: "set", id: "trail", fields: { x: 4 } },
    { op: "frame", dt: 0.1 },
    { op: "trailSamples", id: "trail" },
    { op: "ribbonDraw", id: "trail" },
    { op: "ribbonDraw", id: "line" },
  ], { oracle: false });
  const samples = callsOf(result, "trailSamples:")[0];
  assert.equal(samples.length, 3);
  assert.deepEqual(samples.map((point) => point.x), [0, 2, 4]);
  const trail = callsOf(result, "ribbonDraw:")[0];
  assert.equal(trail.length, 2);
  const line = callsOf(result, "ribbonDraw:")[1];
  assert.equal(line.length, 1);
  assert.ok(Math.abs(line[0].x + line[0].down[0] / 2 - 4) < 1e-8);
  assert.ok(Math.abs(line[0].y + line[0].down[1] / 2 - 22) < 1e-8);
});

test("timeline audio and scene load tracks fire once", () => {
  const files = {
    "test.scene": { objects: [
      { id: "director", components: [{ type: "timeline", source: "cut.timeline.json", playOnAwake: false }] },
    ] },
    "cut.timeline.json": { length: 1, tracks: [
      { kind: "audio", path: "tap", time: 0.1 },
      { kind: "load", scene: "next.scene", time: 0.1 },
    ] },
  };
  const control = (action) => ({ op: "timeline", id: "director", action });
  const result = run(files, [
    { op: "frame", dt: 0.05 }, control("play"), { op: "frame", dt: 0.05 }, { op: "frame", dt: 0.05 },
    { op: "frame", dt: 0.05 }, control("stop"), control("play"), { op: "frame", dt: 0.05 },
    { op: "frame", dt: 0.05 },
  ]);
  assert.equal(result.calls.filter((line) => line === "timelineAudio:tap").length, 2);
  assert.equal(result.calls.filter((line) => line === "timelineLoad:next.scene").length, 2);
});

test("parallax factor 0.5 moves half with the camera", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "cam", components: [{ type: "camera" }] },
      { id: "layer", components: [{ type: "parallax", factorX: 0.5, factorY: 0.5, factorZ: 0.5 }] },
    ] },
  }, [
    { op: "frame", dt: 0.05 },
    { op: "set", id: "cam", fields: { x: 10 } },
    { op: "frame", dt: 0.05 },
  ]);
  const layer = result.nodes.find((node) => node.id === "layer");
  assert.ok(Math.abs(layer.x - 5) < 1e-8);
});

test("follow jump 10 over 0.15 seconds lands between 4 and 8", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "target", components: [{ type: "sprite" }] },
      { id: "cam", components: [{ type: "camera" }, { type: "follow", target: "target", smooth: 0.15 }] },
    ] },
  }, [
    { op: "set", id: "target", fields: { x: 10 } },
    ...Array.from({ length: 3 }, () => ({ op: "frame", dt: 0.05 })),
  ]);
  const camera = result.nodes.find((node) => node.id === "cam");
  assert.ok(camera.x > 4 && camera.x < 8, `camera.x=${camera.x}`);
});

test("particle size and color lerp toward their end values", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "sparks", components: [{ type: "particles", speed: 0, life: 1, size: 8, sizeEnd: 2, color: "#ff0000", colorEnd: "#0000ff" }] },
    ] },
  }, [
    { op: "emit", id: "sparks", count: 1 },
    ...Array.from({ length: 25 }, () => ({ op: "frame", dt: 0.02 })),
  ], { oracle: false });
  const particle = result.draw.find((item) => item.id.startsWith("sparks#particle"));
  assert.ok(Math.abs(particle.width - 5) < 1e-8, `width=${particle.width}`);
  const red = parseInt(particle.color.slice(1, 3), 16);
  const green = parseInt(particle.color.slice(3, 5), 16);
  const blue = parseInt(particle.color.slice(5, 7), 16);
  assert.ok(red >= 126 && red <= 128, `red=${red}`);
  assert.equal(green, 0);
  assert.ok(blue >= 127 && blue <= 129, `blue=${blue}`);
});
