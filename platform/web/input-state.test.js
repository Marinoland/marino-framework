import assert from "node:assert/strict";
import test from "node:test";
import { applyDeadZone, createInput } from "./input-state.js";

const play = {
  maps: [
    {
      name: "play",
      actions: [
        { name: "jump", kind: "button", bindings: [{ code: "Space" }] },
        {
          name: "move",
          kind: "axis2",
          bindings: [{ negativeX: "a", positiveX: "d", negativeY: "s", positiveY: "w" }],
        },
      ],
    },
  ],
};

test("a key is pressed for one frame and down on the next", () => {
  const input = createInput();
  input.noteKey("a", true, true);
  input.beginFrame();
  assert.equal(input.pressed("a"), true);
  assert.equal(input.down("a"), true);
  assert.equal(input.released("a"), false);
  input.prepareFrame();
  input.beginFrame();
  assert.equal(input.pressed("a"), false);
  assert.equal(input.down("a"), true);
  input.noteKey("a", false, true);
  input.prepareFrame();
  input.beginFrame();
  assert.equal(input.down("a"), false);
  assert.equal(input.released("a"), true);
});

test("a second pointer index is the second touch", () => {
  const input = createInput();
  input.notePointer(0, 4, 8, true);
  input.notePointer(1, 20, 30, true);
  input.beginFrame();
  assert.deepEqual(input.pointer(0), { x: 4, y: 8, down: true });
  assert.deepEqual(input.pointer(1), { x: 20, y: 30, down: true });
  assert.deepEqual(input.pointer(2), { x: 0, y: 0, down: false });
});

test("Space presses jump and a plus d cancels move.x", () => {
  const input = createInput();
  input.load(play);
  input.noteKey("Space", true, true);
  input.noteKey("a", true, true);
  input.noteKey("d", true, true);
  input.beginFrame();
  assert.equal(input.pressed("jump"), true);
  assert.deepEqual(input.action("jump"), { value: 1 });
  assert.deepEqual(input.action("move"), { x: 0, y: 0 });
  input.prepareFrame();
  input.beginFrame();
  assert.equal(input.pressed("jump"), false);
  assert.equal(input.down("Space"), true);
  assert.throws(() => input.action("missing"), /Unknown action 'missing'/);
});

test("a swallowed key stays out of the snapshot unless the binding is global", () => {
  const input = createInput();
  input.load({
    maps: [{
      name: "play",
      actions: [{
        name: "jump",
        kind: "button",
        bindings: [{ code: "Space", global: true }],
      }],
    }],
  });
  input.noteKey("Space", true, false);
  input.beginFrame();
  assert.equal(input.down("Space"), false);
  assert.deepEqual(input.action("jump"), { value: 1 });
});

test("a stick dead zone maps 0.1 to 0 and 1 to 1", () => {
  assert.equal(applyDeadZone(0.1), 0);
  assert.equal(applyDeadZone(1), 1);
  assert.equal(applyDeadZone(-1), -1);
  const input = createInput();
  assert.deepEqual(input.gamepad(), { connected: false, name: "" });
  input.load({
    maps: [{
      name: "play",
      actions: [
        { name: "jump", kind: "button", bindings: [{ code: "PadA" }] },
        {
          name: "move",
          kind: "axis2",
          bindings: [{
            positiveX: "PadLeftX",
            negativeX: "PadLeftX",
            positiveY: "PadLeftY",
            negativeY: "PadLeftY",
          }],
        },
      ],
    }],
  });
  input.notePad({
    connected: true,
    name: "Test Pad",
    buttons: { PadA: true },
    axes: { PadLeftX: 0.1, PadLeftY: -1 },
  });
  input.beginFrame();
  assert.deepEqual(input.gamepad(), { connected: true, name: "Test Pad" });
  assert.deepEqual(input.action("jump"), { value: 1 });
  assert.deepEqual(input.action("move"), { x: 0, y: -1 });
});

test("virtual button actions report press and release edges", () => {
  const input = createInput();
  input.load(play);
  let active = false;
  input.setProvider((name) => name === "jump"
    ? { kind: "button", active, value: active ? 1 : 0 } : null);
  input.beginFrame();
  active = true;
  input.prepareFrame();
  input.beginFrame();
  assert.equal(input.pressed("jump"), true);
  assert.equal(input.action("jump").value, 1);
  input.prepareFrame();
  input.beginFrame();
  assert.equal(input.pressed("jump"), false);
  active = false;
  input.prepareFrame();
  input.beginFrame();
  assert.equal(input.released("jump"), true);
});

test("an accelerometer binding divides by gravity and ignores an unavailable sensor", () => {
  const input = createInput();
  input.load({
    maps: [{
      name: "play",
      actions: [
        { name: "tilt", kind: "axis2", bindings: [{ sensor: "accelerometer", axis: "x" }] },
        { name: "lean", kind: "axis2", bindings: [{ sensor: "accelerometer", axis: "z" }] },
      ],
    }],
  });
  input.attachSensor(() => ({ x: 9.81, y: 0, z: 0, available: true }));
  input.beginFrame();
  assert.deepEqual(input.action("tilt"), { x: 1, y: 0 });
  input.attachSensor(() => ({ x: 0, y: 0, z: -9.81, available: true }));
  assert.deepEqual(input.action("lean"), { x: -1, y: 0 });
  input.attachSensor(() => ({ x: 9.81, y: 0, z: 0, available: false }));
  assert.deepEqual(input.action("tilt"), { x: 0, y: 0 });
});
