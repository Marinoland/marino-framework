import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "bin", "world-fixture.dll");
const frame = { op: "frame", dt: 0.05 };

function run(files, steps, compare = true, options = {}) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-timeline-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files, scene: "test.scene", steps, ...options }));
    const actual = JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8" }));
    if (compare) {
      const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
      assert.deepEqual(actual.calls, expected.calls);
      for (let i = 0; i < actual.nodes.length; i++) {
        assert.equal(actual.nodes[i].id, expected.nodes[i].id);
        for (const axis of ["x", "y", "z"]) assert.equal(actual.nodes[i][axis], expected.nodes[i][axis]);
      }
    }
    return actual;
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

test("timeline tracks play once when crossed and replay after stop", () => {
  const files = {
    "test.scene": { objects: [
      { id: "hero", components: [{
        type: "animator", clips: { idle: "idle.clip.json", wave: "wave.clip.json" },
        states: [{ name: "idle", clip: "idle" }, { name: "wave", clip: "wave" }], default: "idle",
      }] },
      { id: "director", components: [{ type: "timeline", source: "cut.timeline.json", playOnAwake: false }] },
    ] },
    "idle.clip.json": { length: 1, tracks: [] },
    "wave.clip.json": { length: 1, tracks: [] },
    "cut.timeline.json": { length: 1, tracks: [
      { kind: "animator", id: "hero", state: "wave", time: 0.1 },
      { kind: "audio", path: "tap", time: 0.15 },
      { kind: "load", scene: "next.scene", time: 0.15 },
    ] },
  };
  const state = { op: "animator", id: "hero" };
  const control = action => ({ op: "timeline", id: "director", action });
  const result = run(files, [
    frame, state, control("play"), frame, state, frame, state,
    control("pause"), frame, state, control("play"), frame,
    control("stop"), frame, state, control("play"), frame, frame, state,
  ]);
  assert.deepEqual(result.calls, [
    "animator:hero:idle", "animator:hero:idle", "animator:hero:wave",
    "animator:hero:wave", "timelineAudio:tap", "timelineLoad:next.scene",
    "animator:hero:wave", "animator:hero:wave",
  ]);
});

test("missing timelines and unknown track handlers are reported without stopping playback", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "missing", components: [{ type: "timeline", source: "missing.timeline.json" }] },
      { id: "director", components: [{ type: "timeline", source: "cut.timeline.json" }] },
    ] },
    "cut.timeline.json": { tracks: [
      { kind: "unknown", time: 0.01 }, { kind: "animator", id: "missing", state: "nope", time: 0.01 },
      { kind: "audio", path: "tap", time: 0.01 },
    ] },
  }, [frame], false);
  assert.deepEqual(result.calls, [
    "timelineLog:Timeline track 'animator' is unavailable.",
    "timelineLog:Timeline track 'unknown' is unavailable.",
    "timelineLog:Timeline track 'animator' is unavailable.",
    "timelineAudio:tap",
  ]);
});

test("an audio track without sound capability is reported and later tracks still run", () => {
  const result = run({
    "test.scene": { objects: [
      { id: "director", components: [{ type: "timeline", source: "cut.timeline.json" }] },
    ] },
    "cut.timeline.json": { tracks: [
      { kind: "audio", path: "tap", time: 0.01 }, { kind: "load", scene: "next.scene", time: 0.01 },
    ] },
  }, [frame], false, { timelineAudio: false });
  assert.deepEqual(result.calls, [
    "timelineLog:Timeline track 'audio' is unavailable.", "timelineLoad:next.scene",
  ]);
});
