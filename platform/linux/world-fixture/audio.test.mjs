import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = path.resolve(here, "..", "build", "world-fixture");
function run(objects, steps, audioClips = { tone: { samples: Array(16).fill(0.25) } }) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-audio-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({ files: { "test.scene": { objects } }, scene: "test.scene", audioClips, steps }));
    return JSON.parse(execFileSync(native, [file], { encoding: "utf8" }));
  } finally { rmSync(dir, { recursive: true, force: true }); }
}
const render = () => ({ op: "renderAudio", frames: 1 });
const sound = (id, fields = {}) => ({ id, components: [
  { type: "audio", clip: "tone", loop: true, playOnAwake: true, ...fields },
] });
const samples = result => result.calls.filter(call => call.startsWith("renderAudio:"))
  .map(call => JSON.parse(call.slice("renderAudio:".length)));
const close = (actual, expected) => assert.ok(Math.abs(actual - expected) <= 1, `${actual} != ${expected}`);

test("component voices mix independently of the interrupting legacy voice", () => {
  const output = samples(run([sound("a"), sound("b", { group: "music" })], [
    render(),
    { op: "audio", id: "a", action: "stop" }, render(),
    { op: "legacyPlay", clip: "tone" }, render(),
    { op: "legacyStop" }, render(),
    { op: "mix", group: "music", volume: 0.5 }, { op: "mix", group: "master", volume: 0.5 }, render(),
  ]));
  [16383, 8191, 16383, 8191, 2047].forEach((value, i) => {
    close(output[i][0], value); close(output[i][1], value);
  });
});

test("listener distance, panning and moving a node update active voices", () => {
  const output = samples(run([{ id: "listener", components: [{ type: "listener" }] },
    { ...sound("a", { spatial: 1, reference: 5 }), x: 10 }], [
    render(), { op: "set", id: "a", fields: { x: 0 } }, render(),
    { op: "remove", id: "a" }, render(),
  ], { tone: { samples: Array(8).fill(1) } }));
  assert.deepEqual(output[0], [0, 16383]);
  assert.deepEqual(output[1], [32767, 32767]);
  assert.deepEqual(output[2], [0, 0]);
});

test("pitch resamples PCM and a new legacy play replaces the previous sound", () => {
  const output = samples(run([], [
    { op: "legacyPlay", clip: "first" }, render(),
    { op: "legacyPlay", clip: "second" }, render(),
  ], { first: { samples: [0.25, 0.5], rate: 22050 }, second: { samples: [-0.5] } }));
  close(output[0][0], 8191);
  close(output[1][0], -16383);
  const pitched = samples(run([sound("a", { pitch: 2 })], [render(), render()],
    { tone: { samples: [0, 0.25, 0.5, 0.75] } }));
  close(pitched[0][0], 0);
  close(pitched[1][0], 16383);
});

test("WAV PCM decoding feeds the mixer and invalid clips are rejected", () => {
  const wav = Buffer.alloc(46);
  wav.write("RIFF", 0); wav.writeUInt32LE(38, 4); wav.write("WAVEfmt ", 8);
  wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22);
  wav.writeUInt32LE(44100, 24); wav.writeUInt32LE(88200, 28);
  wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34); wav.write("data", 36);
  wav.writeUInt32LE(2, 40); wav.writeInt16LE(16384, 44);
  const output = samples(run([], [
    { op: "decodeWav", clip: "wav", data: wav.toString("base64") },
    { op: "legacyPlay", clip: "wav" }, render(),
  ], {}));
  close(output[0][0], 16383);
  assert.throws(() => run([], [{ op: "decodeWav", clip: "bad", data: "AAAA" }], {}),
    error => /PCM WAV/.test(error.stderr));
});

test("the 33rd voice replaces the quietest non-looping voice", () => {
  const objects = Array.from({ length: 32 }, (_, index) =>
    sound(`voice-${index}`, { loop: false, volume: index === 0 ? 0.1 : 0.2 }));
  objects.push(sound("new", { loop: false, playOnAwake: false, volume: 0.4 }));
  const output = samples(run(objects, [{ op: "audio", id: "new", action: "play" }, render()],
    { tone: { samples: Array(4).fill(0.1) } }));
  close(output[0][0], 21626);
});

test("snapshot restoration keeps audio fields without restarting playback", () => {
  const result = run([sound("a")], [render(), { op: "capture" }]);
  const saved = JSON.parse(result.calls.find(call => call.startsWith("capture:")).slice("capture:".length));
  assert.equal(saved.nodes[0].components[0].fields.clip, "tone");
  const restored = samples(run([sound("a")], [
    { op: "audio", id: "a", action: "stop" },
    { op: "apply", value: saved }, render(),
  ]));
  assert.deepEqual(restored[0], [0, 0]);
});

test("an unknown group throws Unknown mix group", () => {
  assert.throws(() => run([], [{ op: "mix", group: "voice", volume: 1 }]),
    error => /Unknown mix group 'voice'\./.test(error.stderr));
});
