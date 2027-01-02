import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import { SoundApi } from "./sound-api.js";
import {
  advanceMixer,
  createMixer,
  heardVolume,
  playLegacy,
  playVoice,
  spatialGain,
  stopLegacy,
} from "./sound-mixer.js";
import {
  encodeMesh,
  fogFactor,
  historicalLightDirection,
  layoutRect,
  orthoWidth,
  planShadowPasses,
  pointAttenuation,
  primitiveMesh,
  spriteBatches,
} from "./world-sim.js";
import { decodeMesh, loadMaterial } from "./graphics-assets.js";
import { graphicsScene, groupMeshCalls } from "./world-sim.js";
import { bakeNav, navQuery } from "./graphics-tilemap.js";
import { createWorld, loadScene } from "./world-model.js";
import { GraphicsApi } from "./graphics-api.js";

function near(actual, expected, limit = 1e-3) {
  assert.ok(Math.abs(actual - expected) <= limit, `${actual} is not near ${expected}`);
}

function frames(world, count, dt) {
  for (let index = 0; index < count; index += 1) {
    world.beginFrame(dt);
    world.drain(() => {});
    world.stepFixed(() => {});
    world.queuePhase("update");
    world.drain(() => {});
    world.sampleAnimation();
    world.drain(() => {});
  }
}

test("two mixer voices advance and a second play replaces the legacy clip", () => {
  const mixer = createMixer(100);
  const first = { samples: new Float32Array([0, 1, 0, 1]), rate: 100, id: "a" };
  const second = { samples: new Float32Array([1, 0, 1, 0]), rate: 100, id: "b" };
  playVoice(mixer, first, { volume: 1 });
  playVoice(mixer, second, { volume: 1 });
  advanceMixer(mixer, 0.01);
  assert.equal(mixer.voices[0].cursor, 1);
  assert.equal(mixer.voices[1].cursor, 1);
  const api = new SoundApi(null);
  api.play("tap");
  api.play("place");
  assert.equal(api.mixer.legacy.id, "place");
  assert.equal(api.mixer.legacy.active, true);
});

test("playOnAwake starts a voice and stage.audio stops it", () => {
  const world = createWorld("view");
  world.place({
    id: "radio",
    pose: {},
    components: [{ type: "audio", clip: "tone", playOnAwake: true, volume: 1 }],
    children: [],
  });
  frames(world, 1, 0.016);
  const voice = world.mixer.voices.find((item) => item.id === "radio");
  assert.equal(voice.active, true);
  assert.ok(voice.cursor > 0);
  world.audio("radio", "stop");
  assert.equal(voice.active, false);
});

test("music and master scale a voice to 0.25", () => {
  const mixer = createMixer(100);
  const voice = playVoice(mixer, { samples: new Float32Array([1]), rate: 100, id: "song" }, {
    volume: 1,
    group: "music",
  });
  mixer.groups.music = 0.5;
  mixer.groups.master = 0.5;
  near(heardVolume(mixer, voice), 0.25, 1e-6);
});

test("spatial gain at distance 10 with reference 5 is 0.5", () => {
  near(spatialGain(10, 5, 1), 0.5, 1e-6);
});

test("a graphics world shares the sound mixer and stop leaves its component voice", () => {
  const api = new SoundApi(null);
  const alone = createWorld("alone");
  const shared = createWorld("shared", api.mixer);
  assert.notEqual(alone.mixer, shared.mixer);
  assert.equal(shared.mixer, api.mixer);
  playVoice(shared.mixer, { samples: new Float32Array([1, 1]), rate: 100, id: "loop" }, { loop: true });
  api.play("tap");
  api.stop();
  assert.equal(shared.mixer.legacy.active, false);
  assert.equal(shared.mixer.voices[0].active, true);
  assert.equal(shared.mixer.voices[0].id, "loop");
});

test("stop silences the legacy voice and leaves a component voice", () => {
  const api = new SoundApi(null);
  playVoice(api.mixer, { samples: new Float32Array([1, 1]), rate: 100, id: "loop" }, { loop: true });
  api.play("tap");
  api.stop();
  assert.equal(api.mixer.legacy.active, false);
  assert.equal(api.mixer.voices[0].active, true);
  assert.equal(api.mixer.voices[0].id, "loop");
});

test("a blend at 0.5 writes the midpoint translation", () => {
  const world = createWorld("view");
  world.defineClip("idle.clip.json", {
    length: 1,
    tracks: [{ path: "x", keys: [{ time: 0, value: 0 }, { time: 1, value: 0 }] }],
  });
  world.defineClip("run.clip.json", {
    length: 1,
    tracks: [{ path: "x", keys: [{ time: 0, value: 0 }, { time: 0.1, value: 1 }] }],
  });
  world.place({
    id: "actor",
    pose: {},
    components: [{
      type: "animator",
      clips: { idle: "idle.clip.json", run: "run.clip.json" },
      default: "move",
      parameters: { speed: { kind: "number", value: 0.5 } },
      states: [{
        name: "move",
        blend: { parameter: "speed", clips: [{ clip: "idle", at: 0 }, { clip: "run", at: 1 }] },
      }],
    }],
    children: [],
  });
  frames(world, 1, 0.1);
  near(world.node("actor").x, 0.5, 1e-4);
});

test("a body requires a shape and a circle rests on a box", () => {
  const world = createWorld("view");
  assert.throws(() => world.place({
    id: "bare",
    pose: {},
    components: [{ type: "body2d" }],
    children: [],
  }), /body2d 'bare' requires a box2d or circle2d/);
  world.place({
    id: "ball",
    pose: { y: 4 },
    components: [
      { type: "body2d", motion: "dynamic", mass: 1 },
      { type: "circle2d", radius: 0.5 },
      { type: "material2d", friction: 0.2, bounce: 0 },
    ],
    children: [],
  });
  world.place({
    id: "floor",
    pose: { y: -0.5 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 4, height: 1 },
    ],
    children: [],
  });
  world.setGravity({ x: 0, y: -10 });
  frames(world, 60, 0.02);
  const state = world.bodyState("ball");
  near(state.y, 0.5, 1e-3);
  near(state.vy, 0, 1e-3);
});

test("an off-center box picks up rotation", () => {
  const world = createWorld("view");
  world.place({
    id: "crate",
    pose: { x: 0.35, y: 3 },
    components: [
      { type: "body2d", motion: "dynamic", mass: 1 },
      { type: "box2d", width: 1, height: 1 },
      { type: "material2d", bounce: 0 },
    ],
    children: [],
  });
  world.place({
    id: "floor",
    pose: { y: -0.5 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 1, height: 1 },
    ],
    children: [],
  });
  world.setGravity({ x: 0, y: -10 });
  frames(world, 60, 0.02);
  assert.ok(Math.abs(world.bodyState("crate").rotation) > 1);
});

test("trigger enter and exit each fire once", () => {
  const world = createWorld("view");
  const log = [];
  const note = (call) => log.push(`${call.event.type}:${call.event.targetId}:${call.event.value}`);
  world.place({
    id: "ball",
    pose: { x: 0 },
    components: [
      { type: "body2d", motion: "kinematic" },
      { type: "circle2d", radius: 0.5 },
      { type: "script", onTriggerEnter: { function: "enter" }, onTriggerExit: { function: "exit" } },
    ],
    children: [],
  });
  world.place({
    id: "zone",
    pose: { x: 3 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 1, height: 1, trigger: true },
      { type: "script", onTriggerEnter: { function: "enter" }, onTriggerExit: { function: "exit" } },
    ],
    children: [],
  });
  world.setGravity({ x: 0, y: 0 });
  world.drain(() => {});
  const run = () => {
    world.beginFrame(0.02);
    world.drain(note);
    world.stepFixed(note);
    world.queuePhase("update");
    world.drain(note);
    world.sampleAnimation();
    world.drain(note);
  };
  run();
  log.length = 0;
  world.set("ball", { x: 3 });
  run();
  world.set("ball", { x: 0 });
  run();
  assert.deepEqual(log, [
    "onTriggerEnter:ball:zone",
    "onTriggerEnter:zone:ball",
    "onTriggerExit:ball:zone",
    "onTriggerExit:zone:ball",
  ]);
});

test("a ray against a circle returns distance 4", () => {
  const world = createWorld("view");
  world.place({
    id: "dot",
    pose: { x: 5 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "circle2d", radius: 1 },
    ],
    children: [],
  });
  const hit = world.raycast2d(0, 0, 1, 0);
  near(hit.distance, 4, 1e-4);
  assert.equal(hit.id, "dot");
  const ids = world.overlap2d(5, 0, 0.2);
  assert.deepEqual(ids, ["dot"]);
});

test("a fast circle stays on the near side of a thin box", () => {
  const world = createWorld("view");
  world.place({
    id: "ball",
    pose: { x: 0 },
    components: [
      { type: "body2d", motion: "dynamic", mass: 1 },
      { type: "circle2d", radius: 0.5 },
    ],
    children: [],
  });
  world.place({
    id: "wall",
    pose: { x: 5.5 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 1, height: 4 },
    ],
    children: [],
  });
  world.setGravity({ x: 0, y: 0 });
  world.setVelocity("ball", 1000, 0);
  frames(world, 1, 0.02);
  assert.ok(world.bodyState("ball").x < 5);
});

test("a character stays out of a wall and steps onto a curb", () => {
  const world = createWorld("view");
  world.place({
    id: "hero",
    pose: { x: 0, y: 0.5 },
    components: [{ type: "character2d", radius: 0.5, height: 1, step: 0.4, slope: 50 }],
    children: [],
  });
  world.place({
    id: "wall",
    pose: { x: 1.25, y: 0.5 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 0.5, height: 3 },
    ],
    children: [],
  });
  const blocked = world.move2d("hero", 2, 0);
  near(blocked.x, 0.5, 1e-4);
  assert.equal(blocked.grounded, false);
  world.remove("wall");
  world.set("hero", { x: 0, y: 0.5 });
  world.place({
    id: "floor",
    pose: { y: -0.5 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 10, height: 1 },
    ],
    children: [],
  });
  world.place({
    id: "curb",
    pose: { x: 1.5, y: 0.1 },
    components: [
      { type: "body2d", motion: "static" },
      { type: "box2d", width: 1, height: 0.2 },
    ],
    children: [],
  });
  const stepped = world.move2d("hero", 2, 0);
  near(stepped.x, 2, 1e-4);
  near(stepped.y, 0.7, 1e-4);
  assert.equal(stepped.grounded, true);
});

test("a stretch child fills a 200 by 100 canvas", () => {
  const world = createWorld("view");
  world.place({
    id: "hud",
    pose: {},
    components: [{ type: "canvas", mode: "overlay", size: { width: 200, height: 100 } }],
    children: [{
      id: "panel",
      pose: {},
      components: [
        { type: "rect", anchorMin: { x: 0, y: 0 }, anchorMax: { x: 1, y: 1 }, left: 0, right: 0, top: 0, bottom: 0 },
        { type: "sprite", width: 8, height: 8 },
      ],
      children: [],
    }],
  });
  const sprite = world.drawList().find((item) => item.kind === "sprite");
  near(sprite.x, 0, 1e-4);
  near(sprite.y, 0, 1e-4);
  near(sprite.width, 200, 1e-4);
  near(sprite.height, 100, 1e-4);
  const laid = layoutRect(
    { x: 0, y: 0, width: 200, height: 100, yDown: true },
    { anchorMin: { x: 0, y: 0 }, anchorMax: { x: 1, y: 1 }, left: 0, right: 0, top: 0, bottom: 0 },
  );
  near(laid.width, 200, 1e-6);
  near(laid.height, 100, 1e-6);
});

test("a button records its action and the front widget wins", () => {
  const world = createWorld("view");
  world.place({
    id: "hud",
    pose: {},
    components: [{ type: "canvas", size: { width: 200, height: 100 } }],
    children: [
      {
        id: "back",
        pose: {},
        components: [
          { type: "rect", anchorMin: { x: 0, y: 0 }, anchorMax: { x: 0, y: 0 }, width: 80, height: 40, pivot: { x: 0, y: 0 } },
          { type: "button", click: { function: "back" } },
        ],
        children: [],
      },
      {
        id: "front",
        pose: {},
        components: [
          { type: "rect", anchorMin: { x: 0, y: 0 }, anchorMax: { x: 0, y: 0 }, width: 80, height: 40, pivot: { x: 0, y: 0 } },
          { type: "button", click: { function: "front" } },
        ],
        children: [],
      },
    ],
  });
  assert.equal(world.components("front", "button")[0].click, "front");
  world.offerPointer({ type: "down", x: 10, y: 10, pointerId: 1 });
  assert.equal(world.calls.length, 1);
  assert.equal(world.calls[0].source, "front");
  assert.equal(world.calls[0].event.type, "click");
  assert.equal(world.calls[0].event.targetId, "front");
});

test("a safe inset moves the canvas top down by 20", () => {
  const world = createWorld("view");
  world.setSafeInsets({ top: 20 });
  world.place({
    id: "hud",
    pose: {},
    components: [{ type: "canvas", safe: true, size: { width: 200, height: 100 } }],
    children: [{
      id: "panel",
      pose: {},
      components: [
        { type: "rect", anchorMin: { x: 0, y: 0 }, anchorMax: { x: 1, y: 1 } },
        { type: "sprite" },
      ],
      children: [],
    }],
  });
  const sprite = world.drawList().find((item) => item.kind === "sprite");
  near(sprite.y, 20, 1e-4);
  near(sprite.height, 80, 1e-4);
  assert.equal(world.safeArea().top, 20);
});

test("parallax factor 0.5 adds half the camera move", () => {
  const world = createWorld("view");
  world.place({
    id: "eye",
    pose: { x: 0, y: 0, z: 0 },
    components: [{ type: "camera" }],
    children: [],
  });
  world.place({
    id: "hill",
    pose: { x: 0 },
    components: [{ type: "parallax", factorX: 0.5, factorY: 1, factorZ: 1 }],
    children: [],
  });
  world.sampleAnimation();
  assert.equal(world.node("hill").x, 0);
  world.set("eye", { x: 10 });
  world.sampleAnimation();
  near(world.node("hill").x, 5, 1e-4);
});

test("camera 0 omits a masked mesh and orthographic width is 20", () => {
  const world = createWorld("view");
  world.place({
    id: "wide",
    pose: {},
    components: [{ type: "camera", depth: 0, mask: 1, projection: "orthographic", size: 5 }],
    children: [],
  });
  world.place({
    id: "close",
    pose: {},
    components: [{ type: "camera", depth: 1, mask: 0xffffffff }],
    children: [],
  });
  world.place({
    id: "prop",
    layer: 1,
    pose: {},
    components: [{ type: "mesh", shape: "box" }],
    children: [],
  });
  assert.equal(world.cameraDraw(0).some((item) => item.id === "prop"), false);
  assert.equal(world.cameraDraw(1).some((item) => item.id === "prop"), true);
  near(orthoWidth(5, 2), 20, 1e-6);
});

test("a plane faces up and a box still spans half a unit", () => {
  const plane = primitiveMesh("plane");
  assert.equal(plane.normals[1], 1);
  const box = primitiveMesh("box");
  const xs = box.positions.filter((_, index) => index % 3 === 0);
  assert.equal(Math.min(...xs), -0.5);
  assert.equal(Math.max(...xs), 0.5);
  assert.throws(() => primitiveMesh("wedge"), /shape must be box, sphere, plane, quad, capsule, or cylinder/);
});

test("a cooked triangle draws three indices and a truncated mesh is refused", () => {
  const bytes = encodeMesh([0, 0, 0, 1, 0, 0, 0, 1, 0], [0, 0, 1, 0, 0, 1, 0, 0, 1], [0, 0, 1, 0, 0, 1], [0, 1, 2]);
  const world = createWorld("view");
  world.defineMesh("tri.mesh", bytes);
  world.place({
    id: "tri",
    pose: {},
    components: [{ type: "mesh", mesh: "tri.mesh" }],
    children: [],
  });
  const draw = world.drawList().find((item) => item.id === "tri");
  assert.equal(draw.indexCount, 3);
  const truncated = bytes.slice(0, 8);
  assert.throws(() => decodeMesh(truncated, "bad.mesh"), /Mesh 'bad.mesh' is not a Marino mesh/);
});

test("a material loader reads the shader and rejects an unknown one", () => {
  const material = loadMaterial({ shader: "unlit", albedo: "assets/stone.png", color: "#ffffff" });
  assert.equal(material.shader, "unlit");
  assert.equal(material.albedo, "assets/stone.png");
  assert.throws(() => loadMaterial({ shader: "toon" }), /shader must be lit or unlit/);
});

test("point attenuation at the range is one half and the historical light stays", () => {
  near(pointAttenuation(10, 10), 0.5, 1e-6);
  const direction = historicalLightDirection();
  assert.ok(direction.y > 0);
  const source = fs.readFileSync(new URL("./graphics-api.js", import.meta.url), "utf8");
  assert.match(source, /normalize\(vec3\(0\.4, 0\.8, 0\.5\)\)/);
  const modelSource = fs.readFileSync(new URL("./world-model.js", import.meta.url), "utf8");
  assert.match(modelSource, /litSpriteColor\(/);
  const world = createWorld("view");
  for (let index = 0; index < 5; index += 1) {
    world.place({
      id: `lamp-${index}`,
      pose: {},
      components: [{ type: "light", kind: "point" }],
      children: [],
    });
  }
  world.drawList();
  assert.deepEqual(world.logs, ["Light limit is 4."]);
});

test("one texture change makes two sprite batches", () => {
  const batches = spriteBatches([
    { image: "a.png" },
    { image: "a.png" },
    { image: "b.png" },
  ]);
  assert.equal(batches.length, 2);
});

test("a shadow light records a depth pass and quality can skip it", () => {
  const on = planShadowPasses([{ kind: "directional", shadow: true }], { shadows: true });
  assert.deepEqual(on.map((item) => item.pass), ["depth", "color"]);
  const off = planShadowPasses([{ kind: "directional", shadow: true }], { shadows: false });
  assert.deepEqual(off.map((item) => item.pass), ["color"]);
});

test("linear fog is one half at the midpoint", () => {
  near(fogFactor(25, { mode: "linear", start: 10, end: 40 }), 0.5, 1e-6);
  const world = createWorld("view");
  world.fog = { mode: "linear", start: 10, end: 40, color: "#101418" };
  near(world.fogFactor(25), 0.5, 1e-6);
});

test("alpha meshes draw far then near", () => {
  const world = createWorld("view");
  world.defineMaterial("glass", { shader: "unlit", blend: "alpha" });
  world.defineMaterial("cut", { shader: "unlit", blend: "alpha", cutoff: 0.5 });
  world.place({ id: "near", pose: { z: 1 }, components: [{ type: "mesh", material: "glass" }], children: [] });
  world.place({ id: "far", pose: { z: 10 }, components: [{ type: "mesh", material: "glass" }], children: [] });
  world.place({ id: "cut", pose: { z: 8 }, components: [{ type: "mesh", material: "cut" }], children: [] });
  const meshes = world.drawList().filter((item) => item.kind === "mesh");
  assert.deepEqual(meshes.map((item) => item.id), ["cut", "far", "near"]);
  assert.equal(meshes[1].depthWrite, false);
  assert.equal(meshes[0].depthWrite, true);
});

test("ten identical boxes are one instanced call", () => {
  const draws = [];
  for (let index = 0; index < 10; index += 1) {
    draws.push({ shape: "box", blend: "opaque", color: "#ffffff", x: index, y: 0, z: 0, width: 1, height: 1, depth: 1 });
  }
  const calls = groupMeshCalls(draws);
  assert.equal(calls.length, 1);
  assert.equal(calls[0].instances.length, 10);
  draws.push({ shape: "box", blend: "alpha", color: "#ffffff", x: 0, y: 0, z: 0, width: 1, height: 1, depth: 1 });
  assert.equal(groupMeshCalls(draws).length, 2);
});

test("a 2 by 1 tilemap draws the second cell at x = cell", () => {
  const world = createWorld("view");
  world.place({
    id: "map",
    pose: {},
    components: [{ type: "tilemap", cell: 32, columns: 2, rows: 1, data: [1, 2] }],
    children: [],
  });
  const cells = world.drawList().filter((item) => item.tile !== undefined);
  assert.equal(cells.length, 2);
  assert.equal(cells[0].x, 0);
  assert.equal(cells[1].x, 32);
  assert.equal(world.tile("map", 1, 0), 2);
  assert.throws(() => world.tile("map", 2, 0), /Tile coordinate is outside the map/);
});

test("a speed 0 particle stays on the emitter", () => {
  const world = createWorld("view");
  assert.throws(() => world.place({
    id: "bad",
    pose: {},
    components: [{ type: "particles", max: 0 }],
    children: [],
  }), /max must be from 1 through 1024/);
  world.place({
    id: "spark",
    pose: { x: 4, y: 7 },
    components: [{ type: "particles", speed: 0, rate: 0, max: 4 }],
    children: [],
  });
  world.emit("spark", 1);
  frames(world, 1, 0.02);
  const dots = world.drawList().filter((item) => item.kind === "sprite" && item.billboard === true);
  assert.equal(dots.length, 1);
  assert.equal(dots[0].x, 4);
  assert.equal(dots[0].y, 7);
});

test("a trail records a second point after two frames", () => {
  const world = createWorld("view");
  world.place({
    id: "mover",
    pose: { x: 1 },
    components: [{ type: "trail", length: 16, width: 2, time: 1 }],
    children: [],
  });
  world.beginFrame(0.05);
  world.finishFrame();
  world.set("mover", { x: 3 });
  world.beginFrame(0.05);
  world.finishFrame();
  const ribbon = world.drawList().find((item) => item.kind === "ribbon");
  assert.equal(ribbon.points.length, 2);
  assert.equal(ribbon.points[0].x, 1);
  assert.equal(ribbon.points[1].x, 3);
});

test("a timeline changes the animator at the track time", () => {
  const world = createWorld("view");
  world.defineClip("wave.clip", { length: 1, tracks: [{ path: "x", keys: [{ time: 0, value: 0 }] }] });
  world.defineTimeline("cut.timeline", {
    length: 1,
    tracks: [{ kind: "animator", id: "hero", state: "wave", time: 0.1 }],
  });
  world.place({
    id: "hero",
    pose: {},
    components: [
      {
        type: "animator",
        clips: { idle: "wave.clip", wave: "wave.clip" },
        states: [{ name: "idle", clip: "idle" }, { name: "wave", clip: "wave" }],
        default: "idle",
      },
      { type: "timeline", source: "cut.timeline" },
    ],
    children: [],
  });
  frames(world, 1, 0.05);
  assert.equal(world.animator("hero").state, "idle");
  frames(world, 1, 0.05);
  assert.equal(world.animator("hero").state, "wave");
});

test("two dynamic circles stay inside a distance joint", () => {
  const world = createWorld("view");
  world.place({
    id: "a",
    pose: { y: 0 },
    components: [
      { type: "body2d", motion: "dynamic", mass: 1 },
      { type: "circle2d", radius: 0.5 },
    ],
    children: [],
  });
  world.place({
    id: "b",
    pose: { y: 5 },
    components: [
      { type: "body2d", motion: "dynamic", mass: 1 },
      { type: "circle2d", radius: 0.5 },
      { type: "distance2d", other: "a", min: 0, max: 2 },
    ],
    children: [],
  });
  assert.throws(() => {
    const loose = createWorld("view");
    loose.place({
      id: "only",
      pose: {},
      components: [
        { type: "body2d" },
        { type: "circle2d", radius: 0.5 },
        { type: "distance2d", other: "missing", max: 1 },
      ],
      children: [],
    });
    loose.beginFrame(0.02);
    loose.stepFixed(() => {});
  }, /Joint 'only' is missing 'missing'/);
  world.setGravity({ x: 0, y: -10 });
  frames(world, 30, 0.02);
  const left = world.bodyState("a");
  const right = world.bodyState("b");
  assert.ok(Math.hypot(right.x - left.x, right.y - left.y) <= 2 + 1e-3);
});

test("a solid tile row is one box and the circle rests on it", () => {
  const world = createWorld("view");
  world.defineTileset("ground.tileset", {
    atlas: "ground.png",
    tiles: [{ id: 1, frame: "stone", solid: true }],
  });
  world.place({
    id: "map",
    pose: {},
    components: [{
      type: "tilemap",
      tileset: "ground.tileset",
      cell: 1,
      columns: 3,
      rows: 1,
      data: [1, 1, 1],
      collision: true,
    }],
    children: [],
  });
  world.place({
    id: "ball",
    pose: { x: 1.5, y: 4 },
    components: [
      { type: "body2d", motion: "dynamic", mass: 1 },
      { type: "circle2d", radius: 0.5 },
      { type: "material2d", bounce: 0 },
    ],
    children: [],
  });
  world.setGravity({ x: 0, y: -10 });
  frames(world, 80, 0.02);
  const state = world.bodyState("ball");
  near(state.y, 1.5, 1e-2);
  near(state.vy, 0, 1e-2);
  assert.equal(world.nodes.has("~tile:0:0"), false);
});

test("a grid path goes around a wall and a sealed goal is null", () => {
  const world = createWorld("view");
  world.defineTileset("wall.tileset", { tiles: [{ id: 1, frame: "wall", solid: true }] });
  world.place({
    id: "map",
    pose: {},
    components: [{
      type: "tilemap",
      tileset: "wall.tileset",
      columns: 3,
      rows: 3,
      data: [0, 1, 0, 0, 1, 0, 0, 0, 0],
    }],
    children: [],
  });
  const path = world.path("map", 0, 0, 2, 0);
  assert.ok(path !== null);
  assert.deepEqual(path[0], { column: 0, row: 0 });
  assert.deepEqual(path[path.length - 1], { column: 2, row: 0 });
  assert.ok(path.some((step) => step.column === 0 && step.row === 2));
  world.setTile("map", 0, 1, 1);
  world.setTile("map", 0, 2, 1);
  world.setTile("map", 1, 2, 1);
  world.setTile("map", 2, 1, 1);
  world.setTile("map", 2, 2, 1);
  assert.equal(world.path("map", 0, 0, 2, 0), null);
});

test("a nav path stays outside a hole", () => {
  function quad(x0, z0, x1, z1) {
    return [
      [{ x: x0, y: 0, z: z0 }, { x: x1, y: 0, z: z0 }, { x: x0, y: 0, z: z1 }],
      [{ x: x1, y: 0, z: z0 }, { x: x1, y: 0, z: z1 }, { x: x0, y: 0, z: z1 }],
    ];
  }
  const triangles = [
    ...quad(0, 0, 4, 1.5),
    ...quad(0, 2.5, 4, 4),
    ...quad(0, 1.5, 1.5, 2.5),
    ...quad(2.5, 1.5, 4, 2.5),
  ];
  const settings = { cell: 0.3, radius: 0.4, slope: 45, height: 2, step: 0.4 };
  const nav = bakeNav(triangles, settings);
  const path = navQuery(nav, { x: 0.5, y: 0, z: 0.5 }, { x: 3.5, y: 0, z: 3.5 });
  assert.ok(path !== null);
  for (const point of path) {
    const dx = point.x < 1.5 ? 1.5 - point.x : point.x > 2.5 ? point.x - 2.5 : 0;
    const dz = point.z < 1.5 ? 1.5 - point.z : point.z > 2.5 ? point.z - 2.5 : 0;
    const outside = Math.hypot(dx, dz);
    assert.ok(outside + settings.cell + 1e-6 >= settings.radius, `${point.x},${point.z} is ${outside} from the hole`);
  }
});

test("capture restores a moved sprite on a fresh load", () => {
  const world = createWorld("view");
  world.place({ id: "pawn", pose: { x: 1 }, components: [{ type: "sprite" }], children: [] });
  world.set("pawn", { x: 6 });
  const saved = world.capture();
  const fresh = createWorld("view");
  fresh.place({ id: "pawn", pose: { x: 1 }, components: [{ type: "sprite" }], children: [] });
  fresh.apply(saved);
  assert.equal(fresh.node("pawn").x, 6);
  fresh.place({ id: "other", pose: {}, components: [{ type: "sprite" }], children: [] });
  fresh.apply(JSON.stringify({ nodes: [{ id: "missing", x: 1, y: 0, z: 0, rotation: 0, rotationX: 0, rotationY: 0, rotationZ: 0, components: [] }] }));
  assert.equal(fresh.node("pawn").x, 6);
});

test("two sprites on different textures report two batches", () => {
  const world = createWorld("view");
  world.place({ id: "a", pose: {}, components: [{ type: "sprite", image: "a.png" }], children: [] });
  world.place({ id: "b", pose: { x: 10 }, components: [{ type: "sprite", image: "b.png" }], children: [] });
  world.beginFrame(0.016);
  assert.equal(world.stats().batches, 2);
});

test("a follow camera moves part of the way after 0.15 s", () => {
  const world = createWorld("view");
  world.place({ id: "target", pose: { x: 0 }, components: [{ type: "sprite" }], children: [] });
  world.place({
    id: "cam",
    pose: { x: 0 },
    components: [{ type: "camera" }, { type: "follow", target: "target", smooth: 0.15 }],
    children: [],
  });
  world.set("target", { x: 10 });
  for (let index = 0; index < 3; index += 1) {
    world.beginFrame(0.05);
    world.queuePhase("lateUpdate");
    world.finishFrame();
  }
  const delta = world.node("cam").x;
  assert.ok(delta > 4 && delta < 8, `camera delta ${delta}`);
});

test("the web stage forwards move2d", () => {
  const source = fs.readFileSync(new URL("./graphics-api.js", import.meta.url), "utf8");
  assert.match(source, /move2d\(id, dx, dy\) \{[^}]*this\.world\.move2d\(id, dx, dy\);/);
});

test("the live web stage plays a voice, sets a mix, reads safeArea, and sets 2D gravity", () => {
  const previousDocument = globalThis.document;
  const previousCss = globalThis.CSS;
  const gl = new Proxy({}, { get: () => () => ({}) });
  const canvas = {
    dataset: { graphicsId: "stage" },
    addEventListener() {},
    getContext() { return gl; },
  };
  globalThis.document = { querySelector: () => canvas };
  globalThis.CSS = { escape: (value) => value };
  try {
    const api = new GraphicsApi();
    api.schedule = () => {};
    const stage = api.view("stage");
    stage.world.place({
      id: "radio",
      pose: {},
      components: [{ type: "audio", clip: "tone", volume: 1, group: "sfx" }],
      children: [],
    });
    stage.audio("radio", "play");
    const voice = stage.world.mixer.voices.find((item) => item.id === "radio");
    assert.equal(voice.active, true);
    stage.audio("radio", "stop");
    assert.equal(voice.active, false);
    stage.mix("music", 0.25);
    assert.equal(stage.world.mixer.groups.music, 0.25);
    assert.throws(() => stage.mix("voice", 1), /Unknown mix group 'voice'/);
    assert.deepEqual(stage.safeArea(), { left: 0, top: 0, right: 0, bottom: 0 });
    stage.world.place({
      id: "box",
      pose: { x: 8, y: 2 },
      components: [{ type: "body2d", motion: "static" }, { type: "box2d", width: 1, height: 1 }],
      children: [],
    });
    stage.setGravity({ x: 1, y: -20 });
    assert.deepEqual(stage.world.gravity, { x: 1, y: -20 });
    const rows = Array.from({ length: 32 }, () => "1".repeat(32));
    stage.setPhysicsMatrix(rows);
    assert.equal(stage.world.physicsMatrix, rows);
    stage.setVelocity("box", 3, 4);
    assert.deepEqual(stage.bodyState("box"), { x: 8, y: 2, vx: 3, vy: 4, rotation: 0 });
  } finally {
    globalThis.document = previousDocument;
    globalThis.CSS = previousCss;
  }
});

test("the live web stage exposes 2D queries and respects layer masks", () => {
  const previousDocument = globalThis.document;
  const previousCss = globalThis.CSS;
  const gl = new Proxy({}, { get: () => () => ({}) });
  const canvas = {
    dataset: { graphicsId: "stage" },
    addEventListener() {},
    getContext() { return gl; },
  };
  globalThis.document = { querySelector: () => canvas };
  globalThis.CSS = { escape: (value) => value };
  try {
    const api = new GraphicsApi();
    api.schedule = () => {};
    const stage = api.view("stage");
    stage.world.place({
      id: "target", layer: 2, pose: { x: 5 }, children: [],
      components: [{ type: "body2d", motion: "static" }, { type: "circle2d", radius: 1 }],
    });
    assert.equal(stage.raycast2d(0, 0, 1, 0, 1 << 2).id, "target");
    assert.equal(stage.raycast2d(0, 0, 1, 0, 1), null);
    assert.deepEqual(stage.overlap2d(5, 0, 0.2, 1 << 2), ["target"]);
    assert.deepEqual(stage.overlap2d(5, 0, 0.2, 1), []);
  } finally {
    globalThis.document = previousDocument;
    globalThis.CSS = previousCss;
  }
});

test("a pool reuses the released node", () => {
  const world = createWorld("view");
  world.defineTemplate("bullet.component", {
    components: [{ type: "sprite" }, { type: "script", onEnable: "up", onDisable: "down" }],
  });
  const pool = world.pool("bullet.component", 1);
  const first = world.acquire(pool, 2, 3, 0);
  assert.equal(world.node(first).x, 2);
  assert.equal(world.node(first).enabled, true);
  world.release(first);
  assert.equal(world.node(first).enabled, false);
  const second = world.acquire(pool, 0, 0, 0);
  assert.equal(second, first);
});

test("the live stage loads pooled prefabs, including children and lifecycle callbacks", () => {
  const previousDocument = globalThis.document;
  const previousCss = globalThis.CSS;
  const gl = new Proxy({}, { get: () => () => ({}) });
  const canvas = {
    dataset: { graphicsId: "stage" },
    addEventListener() {},
    getContext() { return gl; },
  };
  const files = {
    "ui/shot.component": JSON.stringify({
      components: [{ type: "sprite" }, {
        type: "script", onEnable: { function: "enable" }, onDisable: { function: "disable" },
      }],
      children: [{ id: "glow", x: 2, components: [{ type: "sprite" }] }],
    }),
  };
  globalThis.document = { querySelector: () => canvas };
  globalThis.CSS = { escape: (value) => value };
  try {
    const api = new GraphicsApi({ listPaths: () => Object.keys(files), readText: (path) => {
      if (!(path in files)) throw new Error(`Embedded resource '${path}' was not found.`);
      return files[path];
    } });
    api.schedule = () => {};
    const stage = api.view("stage");
    const calls = [];
    stage.scriptHost = (call) => calls.push(call.event.type);
    const pool = stage.pool("ui/shot.component", 2);
    assert.deepEqual(calls, []);
    const first = stage.acquire(pool, 3, 4, 0);
    const second = stage.acquire(pool, 5, 6, 0);
    const child = stage.node(first).children[0];
    assert.notEqual(child, stage.node(second).children[0]);
    assert.equal(stage.node(child).worldX, 5);
    assert.ok(stage.order.includes(first));
    const nodeCount = stage.world.order.length;
    assert.throws(() => stage.acquire(pool, NaN, 0, 0), /x must be a finite number/);
    assert.equal(stage.world.order.length, nodeCount);
    stage.release(first);
    assert.equal(stage.node(child).active, false);
    assert.equal(stage.order.includes(first), false);
    assert.equal(stage.acquire(pool, 7, 8, 0), first);
    assert.deepEqual(calls, ["onEnable", "onEnable", "onDisable", "onEnable"]);
  } finally {
    globalThis.document = previousDocument;
    globalThis.CSS = previousCss;
  }
});

test("a removed prefab child is absent", () => {
  const files = {
    "props/box.component": JSON.stringify({
      components: [{ type: "sprite" }],
      children: [{ id: "gone", components: [{ type: "sprite" }] }],
    }),
  };
  const loaded = loadScene({
    objects: [{ id: "root", component: "props/box.component", removed: ["gone"] }],
  }, "game.scene", (resourcePath) => {
    const text = files[resourcePath];
    if (text === undefined) throw new Error(`Embedded resource '${resourcePath}' was not found.`);
    return text;
  });
  const world = createWorld("view");
  world.loadScene(loaded, "game.scene", () => {});
  assert.equal(world.nodes.has("root"), true);
  assert.equal(world.nodes.has("gone"), false);
});

test("a control scene wins over player.scene", () => {
  const project = { player: { scene: "start.scene", width: 1280, height: 720 } };
  assert.equal(graphicsScene(project, {}), "start.scene");
  assert.equal(graphicsScene(project, { scene: "level.scene" }), "level.scene");
});

test("api.log collapses newlines", () => {
  const world = createWorld("view");
  world.log("hello\nthere");
  assert.deepEqual(world.logs, ["hello there"]);
});
