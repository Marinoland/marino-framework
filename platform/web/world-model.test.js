import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import { fileURLToPath } from "node:url";
import { runFixture } from "./world-fixture.js";
import {
  createWorld,
  loadScene,
  normalizeLayerNames,
  registerComponent,
  sampleClip,
} from "./world-model.js";

function reader(entries) {
  const files = new Map(Object.entries(entries).map(([path, document]) => [path, JSON.stringify(document)]));
  return (path) => {
    const text = files.get(path);
    if (text === undefined) throw new Error(`Embedded resource '${path}' was not found.`);
    return text;
  };
}

function near(actual, expected) {
  assert.ok(Math.abs(actual - expected) < 0.00001, `${actual} is not near ${expected}`);
}

function step(world, dt, log) {
  const note = (call) => log.push(`${call.event.type}:${call.event.targetId}:${call.event.dt}`);
  world.beginFrame(dt);
  world.drain(note);
  world.stepFixed(note);
  world.queuePhase("update");
  world.drain(note);
  world.sampleAnimation();
  world.drain(note);
  world.queuePhase("lateUpdate");
  world.drain(note);
  world.stepTimers(note);
}

test("a legacy scene places a sprite and a child keeps the parent frame", () => {
  const loaded = loadScene({
    objects: [
      {
        id: "player",
        component: "player.component",
        x: 10,
        children: [{ id: "hat", component: "hat.component", x: 10 }],
      },
    ],
  }, "ui/play.scene", reader({
    "ui/player.component": { kind: "sprite", width: 10, height: 4, color: "#ABCDEF" },
    "ui/hat.component": { kind: "sprite", width: 2, height: 2 },
  }));
  const world = createWorld("board");
  world.place(loaded.placements[0]);
  world.set("player", { rotation: 90 });
  const hat = world.node("hat");
  near(hat.worldX, 10);
  near(hat.worldY, 10);
  const picture = world.visual("hat");
  assert.equal(picture.kind, "sprite");
  assert.equal(picture.color, "#ffffff");
  assert.equal(world.visual("player").color, "#abcdef");
  assert.equal(hat.parent, "player");
});

test("a rotated nine-slice follows the sprite's clockwise rotation", () => {
  const loaded = loadScene({
    objects: [{
      id: "panel", x: 10, y: 20, rotation: 90,
      components: [{
        type: "sprite", image: "panel.png", width: 30, height: 30, anchorX: 0, anchorY: 0,
        slice: { left: 4, right: 4, top: 4, bottom: 4 },
      }],
    }],
  }, "ui/play.scene", reader({}));
  const world = createWorld("board");
  world.defineSprites({ "panel.png": { u0: 0, v0: 0, u1: 1, v1: 1, texWidth: 32, texHeight: 32 } });
  world.place(loaded.placements[0]);
  const parts = world.drawList();
  assert.equal(parts.length, 9);
  near(parts[0].x, 8);
  near(parts[0].y, 22);
  near(parts[8].x, -18);
  near(parts[8].y, 48);
});

test("a prefab runs lifecycle in parent order and pause freezes time", () => {
  const script = (name) => ({
    type: "script",
    awake: { function: name + ".awake()" },
    start: { function: name + ".start()" },
    update: { function: name + ".update()" },
    lateUpdate: { function: name + ".lateUpdate()" },
    onDestroy: { function: name + ".onDestroy()" },
  });
  const loaded = loadScene({
    objects: [{ id: "player", component: "player.component" }],
  }, "ui/play.scene", reader({
    "ui/player.component": {
      components: [script("player"), { type: "sprite", width: 8, height: 8 }],
      children: [{ id: "shadow", component: "shadow.component" }],
    },
    "ui/shadow.component": {
      components: [script("shadow"), { type: "sprite", width: 4, height: 2 }],
    },
  }));
  const world = createWorld("board");
  const log = [];
  const invoke = (call) => log.push(`${call.event.type}:${call.event.targetId}:${call.event.dt}`);
  world.place(loaded.placements[0]);
  world.drain(invoke);
  assert.deepEqual(log, ["awake:player:0", "awake:shadow:0"]);
  step(world, 0.05, log);
  assert.deepEqual(log.slice(2), [
    "start:player:0", "start:shadow:0",
    "update:player:0.05", "update:shadow:0.05",
    "lateUpdate:player:0.05", "lateUpdate:shadow:0.05",
  ]);
  assert.equal(world.timeValue(), 0.05);
  world.setPause(true);
  const paused = [];
  world.beginFrame(2);
  world.drain((call) => paused.push(call.event.type));
  assert.deepEqual(paused, []);
  assert.equal(world.timeValue(), 0.05);
  world.setPause(false);
  world.setTimeScale(0);
  step(world, 0.25, log);
  assert.equal(world.timeValue(), 0.05);
  assert.equal(log.at(-1), "lateUpdate:shadow:0");
  world.remove("player");
  world.drain(invoke);
  assert.deepEqual(log.slice(-2), ["onDestroy:shadow:0", "onDestroy:player:0"]);
  assert.throws(() => world.node("player"), /No graphics object with id 'player'/);
  assert.throws(() => world.node("shadow"), /No graphics object with id 'shadow'/);
});

test("time scale and the frame cap change dt", () => {
  const world = createWorld("board");
  world.place({
    id: "tick",
    pose: {},
    components: [{ type: "script", update: { function: "tick()" } }],
    children: [],
  });
  world.drain(() => {});
  world.setTimeScale(2);
  const seen = [];
  world.beginFrame(1);
  world.drain(() => {});
  world.queuePhase("update");
  world.drain((call) => seen.push(call.event.dt));
  assert.equal(seen[0], 0.2);
  assert.equal(world.timeValue(), 0.2);
});

test("a mesh parent moves a child in the parent frame", () => {
  const world = createWorld("view");
  world.place({
    id: "arm",
    pose: { x: 0, y: 0, z: 0, rotationY: 90 },
    components: [{ type: "mesh", shape: "box", width: 1, height: 1, depth: 1, color: "#ffffff" }],
    children: [{
      id: "hand",
      pose: { x: 2, y: 0, z: 0 },
      components: [{ type: "mesh", shape: "box", width: 1, height: 1, depth: 1, color: "#ffffff" }],
      children: [],
    }],
  });
  const hand = world.node("hand");
  near(hand.worldX, 0);
  near(hand.worldY, 0);
  near(hand.worldZ, -2);
  world.set("arm", { scaleX: 2 });
  assert.equal(world.visual("arm").width, 2);
});

test("parenting rejects a cycle and scale must be positive", () => {
  const world = createWorld("view");
  world.place({ id: "a", pose: {}, components: [{ type: "sprite" }], children: [] });
  world.place({ id: "b", parent: "a", pose: {}, components: [{ type: "sprite" }], children: [] });
  assert.throws(() => world.set("a", { parent: "b" }), /cannot parent one of its descendants/);
  assert.throws(() => world.set("a", { parent: "a" }), /cannot parent itself/);
  assert.throws(() => world.set("a", { scaleX: 0 }), /scaleX must be greater than 0/);
});

test("component documents reject a mixed kind and an unknown type", () => {
  assert.throws(() => loadScene({
    objects: [{ id: "a", components: [{ type: "notAType" }] }],
  }, "ui/play.scene", reader({})), /Unknown component type 'notAType'/);
  assert.throws(() => loadScene({
    objects: [{ id: "a", component: "bad.component" }],
  }, "ui/play.scene", reader({
    "ui/bad.component": { kind: "sprite", components: [] },
  })), /cannot set kind and components/);
  assert.throws(() => loadScene({
    objects: [{ id: "a", component: "missing.component" }],
  }, "ui/play.scene", reader({})), /Embedded resource 'ui\/missing.component' was not found/);
});

test("a component file that includes itself fails", () => {
  assert.throws(() => loadScene({
    objects: [{ id: "root", component: "loop.component" }],
  }, "ui/play.scene", reader({
    "ui/loop.component": {
      components: [{ type: "sprite" }],
      children: [{ id: "again", component: "loop.component" }],
    },
  })), /Component 'ui\/loop.component' includes itself/);
});

test("an empty script and a bad scene are refused", () => {
  assert.throws(() => loadScene({
    objects: [{ id: "a", components: [{ type: "script" }] }],
  }, "ui/play.scene", reader({})), /script requires a lifecycle function/);
  assert.throws(() => loadScene({ objects: {} }, "ui/play.scene", reader({})), /Scene objects must be an array/);
  assert.throws(() => loadScene({
    objects: [{ id: "a" }],
  }, "ui/play.scene", reader({})), /Scene object 'a' requires a component/);
});

test("the first camera component supplies the view until a camera override", () => {
  const world = createWorld("view");
  world.place({
    id: "eye",
    pose: { x: 4, y: 5, z: 6 },
    components: [{ type: "camera", fov: 30, targetX: 1, targetY: 2, targetZ: 3 }],
    children: [],
  });
  assert.deepEqual(world.cameras(), [{
    x: 4, y: 5, z: 6, targetX: 1, targetY: 2, targetZ: 3, fov: 30,
    projection: "perspective", size: 5,
  }]);
  world.setCamera({ x: 1, fov: 50 });
  assert.equal(world.cameras()[0].x, 1);
  assert.equal(world.cameras()[0].fov, 50);
  assert.equal(world.cameras()[0].y, 5);
});

test("a disabled node hides its children and starts once it is active", () => {
  const world = createWorld("view");
  const log = [];
  const note = (call) => log.push(`${call.event.type}:${call.event.targetId}:${call.event.dt}`);
  world.place({
    id: "parent",
    enabled: false,
    pose: {},
    components: [
      { type: "script", awake: "parent.awake()", start: "parent.start()", update: "parent.update()", enabled: false },
      { type: "script", awake: "parent.live()", start: "parent.live.start()", update: "parent.live.update()" },
      { type: "sprite", color: "#112233", enabled: false },
      { type: "sprite", color: "#445566" },
    ],
    children: [{
      id: "child",
      pose: {},
      components: [
        { type: "script", awake: "child.awake()", start: "child.start()" },
        { type: "sprite", color: "#778899" },
      ],
      children: [],
    }],
  });
  world.drain(note);
  assert.deepEqual(log, ["awake:parent:0", "awake:child:0"]);
  assert.equal(world.node("parent").enabled, false);
  assert.equal(world.node("parent").active, false);
  assert.equal(world.node("child").enabled, true);
  assert.equal(world.node("child").active, false);
  assert.deepEqual(world.drawList().map((item) => item.id), []);
  step(world, 0.05, log);
  assert.deepEqual(log, ["awake:parent:0", "awake:child:0"]);
  world.set("parent", { enabled: true });
  assert.equal(world.node("child").active, true);
  assert.deepEqual(world.drawList().map((item) => item.id), ["parent#1", "child"]);
  log.length = 0;
  step(world, 0.05, log);
  assert.deepEqual(log, ["start:parent:0", "start:child:0", "update:parent:0.05"]);
  log.length = 0;
  step(world, 0.05, log);
  assert.deepEqual(log, ["update:parent:0.05"]);
  world.setComponentEnabled("parent", 3, false);
  assert.deepEqual(world.drawList().map((item) => item.id), ["child"]);
  assert.throws(() => world.set("parent", { enabled: "no" }), /enabled must be a boolean/);
  assert.throws(() => world.setComponentEnabled("parent", 1.5, true), /setComponentEnabled requires a component index/);
  assert.throws(() => world.setComponentEnabled("parent", 9, false), /Component index 9 is out of range/);
  assert.throws(() => world.setComponentEnabled("parent", 0, "no"), /setComponentEnabled requires a boolean/);
  world.place({
    id: "eye",
    enabled: false,
    pose: { x: 1 },
    components: [{ type: "camera", fov: 30 }],
    children: [],
  });
  world.place({
    id: "other",
    pose: { x: 2 },
    components: [{ type: "camera", fov: 40, enabled: false }, { type: "camera", fov: 55 }],
    children: [],
  });
  assert.equal(world.cameras()[0].fov, 55);
});

test("a node keeps a tag and a layer", () => {
  const loaded = loadScene({
    objects: [{
      id: "hero",
      tag: "player",
      layer: 3,
      components: [{ type: "sprite" }],
      children: [{ id: "hat", components: [{ type: "sprite" }] }],
    }],
  }, "ui/play.scene", reader({}));
  const world = createWorld("view");
  world.place(loaded.placements[0]);
  assert.equal(world.node("hero").tag, "player");
  assert.equal(world.node("hero").layer, 3);
  assert.equal(world.node("hat").tag, "");
  assert.equal(world.node("hat").layer, 0);
  world.set("hat", { tag: "prop", layer: 8 });
  assert.equal(world.node("hat").tag, "prop");
  assert.equal(world.node("hat").layer, 8);
  world.set("hat", { layer: 1.0 });
  assert.equal(world.node("hat").layer, 1);
  assert.throws(() => world.set("hat", { tag: 1 }), /tag must be a string\./);
  assert.throws(() => world.set("hat", { layer: 32 }), /layer must be an integer from 0 through 31\./);
  assert.throws(() => world.set("hat", { layer: 1.5 }), /layer must be an integer from 0 through 31\./);
  assert.throws(() => world.set("hat", { layer: "1" }), /layer must be an integer from 0 through 31\./);
  assert.throws(() => loadScene({
    objects: [{ id: "bad", layer: 32, components: [{ type: "sprite" }] }],
  }, "ui/play.scene", reader({})), /layer must be an integer from 0 through 31\./);
  assert.throws(() => loadScene({
    objects: [{ id: "bad", tag: 1, components: [{ type: "sprite" }] }],
  }, "ui/play.scene", reader({})), /tag must be a string\./);
});

test("layer names fill the 32 project slots", () => {
  const defaults = Array.from({ length: 32 }, (_, index) => `Layer${index}`);
  assert.deepEqual(normalizeLayerNames(), defaults);
  assert.deepEqual(normalizeLayerNames(undefined), defaults);
  const named = normalizeLayerNames(["Player", ""]);
  assert.equal(named.length, 32);
  assert.equal(named[0], "Player");
  assert.equal(named[1], "");
  assert.equal(named[2], "Layer2");
  assert.equal(named[31], "Layer31");
  assert.ok(normalizeLayerNames(Array.from({ length: 32 }, () => "Custom")).every((name) => name === "Custom"));
  assert.throws(() => normalizeLayerNames(null), /layers must be an array\./);
  assert.throws(() => normalizeLayerNames("Player"), /layers must be an array\./);
  assert.throws(() => normalizeLayerNames(Array.from({ length: 33 }, () => "A")), /layers accepts at most 32 names\./);
  assert.throws(() => normalizeLayerNames(["Player", 1]), /layers\[1\] must be a string\./);
});

test("a new component type can be registered and stored", () => {
  registerComponent("marker", (source) => {
    if (typeof source.name !== "string" || source.name === "") {
      throw new Error("marker.name must be a non-empty string.");
    }
    return { type: "marker", name: source.name };
  });
  const world = createWorld("view");
  world.place({
    id: "flag",
    pose: {},
    components: [{ type: "marker", name: "goal" }],
    children: [],
  });
  assert.equal(world.node("flag").components[0].name, "goal");
  assert.deepEqual(world.components("flag", "marker"), [{ type: "marker", name: "goal", index: 0 }]);
  assert.throws(() => world.visual("flag"), /has no sprite or mesh/);
});

test("a live node can add, read, and remove components", () => {
  const world = createWorld("view");
  const log = [];
  const note = (call) => log.push(`${call.event.type}:${call.event.targetId}:${call.event.dt}`);
  world.place({
    id: "mark",
    pose: {},
    components: [
      { type: "sprite", color: "#112233" },
      { type: "camera", fov: 40 },
      { type: "sprite", color: "#445566" },
    ],
    children: [],
  });
  world.drain(note);
  assert.deepEqual(world.drawList().map((item) => item.id), ["mark#0", "mark#1"]);
  assert.equal(world.visual("mark").color, "#112233");
  const sprites = world.components("mark", "sprite");
  assert.deepEqual(sprites.map((item) => item.index), [0, 2]);
  assert.equal(sprites[0].color, "#112233");
  assert.equal(sprites[0].started, undefined);
  sprites[0].color = "#000000";
  assert.equal(world.node("mark").components[0].color, "#112233");
  assert.equal(world.node("mark").components[0].started, undefined);
  assert.equal(world.node("mark").components[0].index, undefined);
  const added = world.addComponent("mark", { type: "sprite", color: "#778899" });
  assert.equal(added, 3);
  assert.deepEqual(world.drawList().map((item) => item.id), ["mark#0", "mark#1", "mark#2"]);
  assert.equal(world.visual("mark").color, "#112233");
  world.removeComponent("mark", 2);
  world.removeComponent("mark", 2);
  assert.deepEqual(world.drawList().map((item) => item.id), ["mark"]);
  assert.equal(world.node("mark").id, "mark");
  log.length = 0;
  const script = world.addComponent("mark", {
    type: "script",
    awake: { function: "mark.awake()" },
    start: { function: "mark.start()" },
    update: { function: "mark.update()" },
    onDestroy: { function: "mark.onDestroy()" },
  });
  assert.equal(script, 2);
  world.drain(note);
  assert.deepEqual(log, ["awake:mark:0"]);
  log.length = 0;
  step(world, 0.05, log);
  assert.deepEqual(log, ["start:mark:0", "update:mark:0.05"]);
  log.length = 0;
  step(world, 0.05, log);
  assert.deepEqual(log, ["update:mark:0.05"]);
  world.removeComponent("mark", script);
  world.drain(note);
  assert.deepEqual(log, ["update:mark:0.05", "onDestroy:mark:0"]);
  assert.equal(world.node("mark").components.some((item) => item.type === "script"), false);
  assert.equal(world.node("mark").id, "mark");
  log.length = 0;
  world.addComponent("mark", {
    type: "script",
    enabled: false,
    awake: { function: "mark.skip.awake()" },
    start: { function: "mark.skip.start()" },
    update: { function: "mark.skip.update()" },
  });
  world.drain(note);
  step(world, 0.05, log);
  assert.deepEqual(log, []);
  world.place({
    id: "idle",
    enabled: false,
    pose: {},
    components: [{ type: "sprite", color: "#010101" }],
    children: [],
  });
  world.drain(note);
  log.length = 0;
  world.addComponent("idle", {
    type: "script",
    awake: { function: "idle.awake()" },
    start: { function: "idle.start()" },
    update: { function: "idle.update()" },
  });
  world.drain(note);
  step(world, 0.05, log);
  assert.deepEqual(log, ["awake:idle:0"]);
  world.set("idle", { enabled: true });
  log.length = 0;
  step(world, 0.05, log);
  assert.deepEqual(log, ["start:idle:0", "update:idle:0.05"]);
  assert.throws(() => world.addComponent("", { type: "sprite" }), /addComponent requires a graphics object id\./);
  assert.throws(() => world.addComponent("mark", null), /A component must be an object\./);
  assert.throws(() => world.addComponent("mark", { type: "widget" }), /Unknown component type 'widget'\./);
  assert.throws(() => world.removeComponent("", 0), /removeComponent requires a graphics object id\./);
  assert.throws(() => world.removeComponent("mark", 1.5), /removeComponent requires a component index\./);
  assert.throws(() => world.removeComponent("mark", 9), /Component index 9 is out of range\./);
  assert.throws(() => world.components("", "sprite"), /components requires a graphics object id\./);
  assert.throws(() => world.components("mark", 1), /components requires a string\./);
  assert.throws(() => world.components("mark", ""), /Unknown component type ''\./);
  assert.throws(() => world.components("mark", "nope"), /Unknown component type 'nope'\./);
});

test("a script keeps fields and setField replaces one value", () => {
  const world = createWorld("view");
  const log = [];
  world.place({
    id: "hero",
    pose: {},
    components: [{ type: "sprite", color: "#112233" }],
    children: [],
  });
  const index = world.addComponent("hero", {
    type: "script",
    update: { function: "hero.update()" },
    fields: { speed: 3, tags: ["a"] },
  });
  assert.equal(index, 1);
  assert.equal(world.field("hero", index, "speed"), 3);
  assert.deepEqual(world.field("hero", index, "tags"), ["a"]);
  const listed = world.components("hero", "script")[0];
  listed.fields.speed = 9;
  listed.fields.tags.push("b");
  assert.equal(world.field("hero", index, "speed"), 3);
  assert.deepEqual(world.field("hero", index, "tags"), ["a"]);
  world.drain(() => {});
  world.beginFrame(0.05);
  world.drain(() => {});
  world.queuePhase("update");
  world.drain((call) => {
    log.push(`${call.event.type}:${call.event.targetId}:${call.event.dt}:${JSON.stringify(call.event.fields)}`);
    call.event.fields.speed = 9;
    call.event.fields.tags.push("b");
  });
  assert.deepEqual(log, ['update:hero:0.05:{"speed":3,"tags":["a"]}']);
  assert.equal(world.field("hero", index, "speed"), 3);
  assert.deepEqual(world.field("hero", index, "tags"), ["a"]);
  world.setField("hero", index, "speed", 4);
  assert.equal(world.field("hero", index, "speed"), 4);
  log.length = 0;
  step(world, 0.05, log);
  assert.deepEqual(log, ["update:hero:0.05"]);
  assert.throws(() => world.setField("hero", index, "missing", 1), /script has no field 'missing'\./);
  assert.throws(() => world.field("hero", index, ""), /script field name must be a non-empty string\./);
  assert.throws(() => world.setField("hero", index, "speed", { x: 1 }), /script field 'speed' must be a number, string, boolean, or an array of those\./);
  assert.throws(() => world.addComponent("hero", {
    type: "script",
    update: { function: "hero.update()" },
    fields: [],
  }), /fields must be an object\./);
  assert.throws(() => world.field("hero", 0, "speed"), /component is not a script\./);
  assert.throws(() => world.field("", 1, "speed"), /field requires a graphics object id\./);
  assert.throws(() => world.setField("hero", 1.5, "speed", 1), /setField requires a component index\./);
});

test("objects created during update wait until the next frame to start", () => {
  const world = createWorld("view");
  const log = [];
  world.place({
    id: "spawner",
    pose: {},
    components: [{ type: "script", update: { function: "spawn()" } }],
    children: [],
  });
  world.drain(() => {});
  world.beginFrame(0.016);
  world.drain(() => {});
  world.queuePhase("update");
  world.drain((call) => {
    log.push(call.event.type + ":" + call.event.targetId);
    if (call.event.targetId !== "spawner" || call.event.type !== "update") return;
    world.place({
      id: "born",
      pose: {},
      components: [{
        type: "script",
        awake: { function: "born.awake()" },
        start: { function: "born.start()" },
        update: { function: "born.update()" },
      }],
      children: [],
    });
  });
  world.queuePhase("lateUpdate");
  world.drain((call) => log.push(call.event.type + ":" + call.event.targetId));
  assert.deepEqual(log, ["update:spawner", "awake:born"]);
  log.length = 0;
  step(world, 0.016, log);
  assert.deepEqual(log, ["start:born:0", "update:spawner:0.016", "update:born:0.016"]);
});

test("find includes inactive nodes and broadcast skips them", () => {
  const world = createWorld("view");
  world.place({
    id: "awake",
    pose: {},
    tag: "unit",
    layer: 2,
    components: [{ type: "script", onHit: { function: "awake.hit()" } }, { type: "sprite" }],
    children: [],
  });
  world.place({
    id: "asleep",
    pose: {},
    enabled: false,
    tag: "unit",
    layer: 2,
    components: [{ type: "script", onHit: { function: "asleep.hit()" } }, { type: "sprite" }],
    children: [],
  });
  assert.equal(world.find("missing"), "");
  assert.equal(world.find("asleep"), "asleep");
  assert.deepEqual(world.findTag("unit"), ["awake", "asleep"]);
  assert.deepEqual(world.findLayer(2), ["awake", "asleep"]);
  const log = [];
  world.broadcast("onHit", { value: 2 });
  world.drain((call) => log.push(call.event.targetId + ":" + call.event.value));
  assert.deepEqual(log, ["awake:2"]);
  assert.throws(() => world.broadcast("hit", {}), /Unknown broadcast 'hit'/);
  assert.throws(() => world.broadcast("onHit", { nope: 1 }), /broadcast field 'nope' is not an event field/);
});

function nearEnough(actual, expected) {
  assert.equal(typeof actual, "number");
  assert.ok(Math.abs(actual - expected) <= 0.0001, `${actual} is not near ${expected}`);
}

function assertPartialList(actual, expected) {
  assert.ok(Array.isArray(actual));
  assert.equal(actual.length, expected.length);
  for (let index = 0; index < expected.length; index += 1) {
    const want = expected[index];
    const got = actual[index];
    for (const key of Object.keys(want)) {
      if (typeof want[key] === "number") nearEnough(got[key], want[key]);
      else if (want[key] !== null && typeof want[key] === "object") assert.deepEqual(got[key], want[key]);
      else assert.equal(got[key], want[key]);
    }
  }
}

function assertSnapshot(actual, expected) {
  if (expected.calls !== undefined) assert.deepEqual(actual.calls, expected.calls);
  if (expected.alpha !== undefined) nearEnough(actual.alpha, expected.alpha);
  if (expected.nodes !== undefined) assertPartialList(actual.nodes, expected.nodes);
  if (expected.draw !== undefined) assertPartialList(actual.draw, expected.draw);
  if (expected.draws !== undefined) {
    assert.ok(Array.isArray(actual.draws));
    assert.equal(actual.draws.length, expected.draws.length);
    for (let index = 0; index < expected.draws.length; index += 1) {
      assertPartialList(actual.draws[index], expected.draws[index]);
    }
  }
}

test("a boolean clip track holds the left key until the next time", () => {
  const clip = {
    length: 1,
    tracks: [{ path: "checked", keys: [{ time: 0, value: false }, { time: 0.5, value: true }] }],
  };
  assert.equal(sampleClip(clip, 0.49)[0].value, false);
  assert.equal(sampleClip(clip, 0.5)[0].value, true);
});

test("tile and slice together are refused", () => {
  assert.throws(() => loadScene({
    objects: [{
      id: "panel",
      components: [{ type: "sprite", tile: true, slice: { left: 1, right: 1, top: 1, bottom: 1 } }],
    }],
  }, "ui/play.scene", reader({})), /sprite does not support tile and slice together/);
});

test("an unknown sprite frame is refused", () => {
  const world = createWorld("view");
  world.defineSprites({ "hero.png#run": { u0: 0, v0: 0, u1: 1, v1: 1 } });
  world.place({
    id: "pawn",
    pose: {},
    components: [{ type: "sprite", image: "hero.png", frame: "missing" }],
    children: [],
  });
  assert.throws(() => world.drawList(), /Sprite 'missing' was not found in 'hero.png'/);
});

test("a trigger is false after it fires a transition", () => {
  const world = createWorld("view");
  world.defineClip("clips/idle.clip.json", {
    length: 1,
    tracks: [{ path: "x", keys: [{ time: 0, value: 0 }, { time: 1, value: 0 }] }],
  });
  world.place({
    id: "actor",
    pose: {},
    components: [
      { type: "sprite" },
      {
        type: "animator",
        clips: { idle: "clips/idle.clip.json", run: "clips/idle.clip.json" },
        states: [
          { name: "idle", clip: "idle", speed: 1, loop: true },
          { name: "run", clip: "run", speed: 1, loop: true },
        ],
        default: "idle",
        transitions: [{ from: "idle", to: "run", parameter: "jump", op: "true", duration: 0 }],
        parameters: { jump: { kind: "trigger", value: false } },
      },
    ],
    children: [],
  });
  world.setTrigger("actor", 1, "jump");
  const log = [];
  step(world, 0.016, log);
  assert.equal(world.animator("actor").state, "run");
  assert.equal(world.node("actor").components[1].parameters.jump.value, false);
});

test("a negative speed fires a clip event when playback crosses it", () => {
  const world = createWorld("view");
  world.defineClip("clips/back.clip.json", {
    length: 0.15,
    tracks: [{ path: "x", keys: [{ time: 0, value: 0 }, { time: 0.15, value: 10 }] }],
    events: [{ time: 0.05, function: "foot.step()" }],
  });
  world.place({
    id: "actor",
    pose: {},
    components: [
      { type: "sprite" },
      {
        type: "animator",
        clips: { back: "clips/back.clip.json" },
        states: [{ name: "back", clip: "back", speed: -1, loop: true }],
        default: "back",
        transitions: [],
        parameters: {},
      },
    ],
    children: [],
  });
  const log = [];
  step(world, 0.1, log);
  assert.deepEqual(log, ["clip:actor:0"]);
});

const fixtureDirectory = path.join(path.dirname(fileURLToPath(import.meta.url)), "fixtures");
const fixtureNames = fs.readdirSync(fixtureDirectory).filter((name) => name.endsWith(".json")).sort();

for (const name of fixtureNames) {
  test(`fixture ${name}`, () => {
    const document = JSON.parse(fs.readFileSync(path.join(fixtureDirectory, name), "utf8"));
    if (typeof document.expect.error === "string") {
      assert.throws(() => runFixture(document), { message: document.expect.error });
      return;
    }
    assertSnapshot(runFixture(document), document.expect);
  });
}
