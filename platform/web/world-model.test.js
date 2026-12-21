import assert from "node:assert/strict";
import test from "node:test";
import {
  createWorld,
  loadScene,
  registerComponent,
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
  world.queuePhase("update");
  world.drain(note);
  world.queuePhase("lateUpdate");
  world.drain(note);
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
    objects: [{ id: "a", components: [{ type: "light" }] }],
  }, "ui/play.scene", reader({})), /Unknown component type 'light'/);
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
  }]);
  world.setCamera({ x: 1, fov: 50 });
  assert.equal(world.cameras()[0].x, 1);
  assert.equal(world.cameras()[0].fov, 50);
  assert.equal(world.cameras()[0].y, 1.2);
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
  assert.throws(() => world.visual("flag"), /has no sprite or mesh/);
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
