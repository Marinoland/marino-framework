import assert from "node:assert/strict";
import test from "node:test";
import { configureFramebuffer, gradeColor, playerQuality } from "./world-late.js";

test("player quality reads msaa and grade from the project", () => {
  const quality = playerQuality({
    player: {
      quality: { msaa: 4, grade: true },
      grade: { contrast: 1.2, brightness: 0.25, saturate: 0.8 },
    },
  });
  assert.deepEqual(quality, { msaa: 4, grade: true, contrast: 1.2, brightness: 0.25, saturate: 0.8 });
  assert.deepEqual(playerQuality(null), { msaa: 1, grade: false, contrast: 1, brightness: 0, saturate: 1 });
});

test("msaa 4 asks the WebGL2 device for 4 samples and falls back to 1 with a log", () => {
  const calls = [];
  const device = (max) => ({
    MAX_SAMPLES: 0x8d57,
    RENDERBUFFER: 1,
    RGBA8: 2,
    width: 16,
    height: 16,
    getParameter(parameter) {
      assert.equal(parameter, 0x8d57);
      return max;
    },
    renderbufferStorageMultisample(_target, samples) {
      calls.push(samples);
    },
  });
  const asked = configureFramebuffer(device(4), 4);
  assert.equal(asked.samples, 4);
  assert.equal(asked.log, "");
  assert.deepEqual(calls, [4]);
  const refused = configureFramebuffer(device(1), 4);
  assert.equal(refused.samples, 1);
  assert.equal(refused.log, "MSAA 4 is unavailable.");
  assert.deepEqual(calls, [4, 1]);
});

test("grade identity keeps the image and brightness 1 raises mid-gray to 1", () => {
  assert.deepEqual(gradeColor([0.5, 0.5, 0.5], { contrast: 1, brightness: 0, saturate: 1 }), [0.5, 0.5, 0.5]);
  assert.deepEqual(gradeColor([0.5, 0.5, 0.5], { contrast: 1, brightness: 1, saturate: 1 }), [1, 1, 1]);
});
