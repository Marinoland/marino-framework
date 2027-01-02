import assert from "node:assert/strict";
import test from "node:test";
import { createWorld } from "./world-model.js";
import {
  SKIN_GLSL,
  SKIN_HLSL,
  builtScenesFromProject,
  configureFramebuffer,
  createNet,
  createPeer,
  createReplication,
  gradeColor,
  identityMat,
  layoutText,
  litSpriteColor,
  lodMesh,
  msaaSamples,
  requireListedScene,
  skinPalette,
  skinVertex,
  solveIk2,
  translationMat,
} from "./world-late.js";
import { move3d, raycast3d, rejectDynamicMesh, stepBodies3d } from "./graphics-physics3d.js";

function near(actual, expected, epsilon) {
  assert.ok(Math.abs(actual - expected) <= epsilon, `${actual} is not within ${epsilon} of ${expected}`);
}

test("a two-scene list embeds the named scenes and a loader rejects a third path", () => {
  const scenes = builtScenesFromProject({
    player: { scene: "one.scene", scenes: ["one.scene", "two.scene"] },
  });
  assert.deepEqual(scenes, ["one.scene", "two.scene"]);
  requireListedScene(scenes, "one.scene");
  requireListedScene(scenes, "two.scene");
  requireListedScene(null, "three.scene");
  assert.throws(
    () => requireListedScene(scenes, "three.scene"),
    /Scene 'three\.scene' is not in the build\./,
  );
});

test("identity grade keeps a color and brightness 1 lifts mid-gray to 1", () => {
  const identity = { contrast: 1, brightness: 0, saturate: 1 };
  assert.deepEqual(gradeColor([0.2, 0.4, 0.6], identity), [0.2, 0.4, 0.6]);
  assert.equal(gradeColor([0.5, 0.5, 0.5], { contrast: 1, brightness: 1, saturate: 1 })[0], 1);
});

test("msaa 4 is requested and 8 throws", () => {
  const calls = [];
  const gl = {
    RENDERBUFFER: 1,
    RGBA8: 2,
    width: 16,
    height: 16,
    maxSamples: 4,
    renderbufferStorageMultisample(_target, samples) {
      calls.push(samples);
    },
  };
  const result = configureFramebuffer(gl, 4);
  assert.equal(result.samples, 4);
  assert.deepEqual(calls, [4]);
  assert.throws(() => msaaSamples(8), /msaa must be 1, 2, or 4\./);
  const refused = configureFramebuffer({ ...gl, maxSamples: 1, renderbufferStorageMultisample(_t, samples) { calls.push(samples); } }, 4);
  assert.equal(refused.samples, 1);
  assert.equal(refused.log, "MSAA 4 is unavailable.");
});

test("lod picks a nearer mesh and the last mesh past the last distance", () => {
  const levels = [
    { mesh: "far.mesh", distance: 30 },
    { mesh: "near.mesh", distance: 10 },
  ];
  assert.equal(lodMesh(levels, 4), "near.mesh");
  assert.equal(lodMesh(levels, 40), "far.mesh");
});

test("a point light at the sprite keeps the tint and halves it at range", () => {
  const rgb = [0.4, 0.5, 0.6];
  const onTop = litSpriteColor(rgb, [{
    kind: "point", color: [1, 1, 1], intensity: 1, range: 10, x: 0, y: 0, z: 0,
  }], { x: 0, y: 0, z: 0 }, "world");
  near(onTop[0], 0.4, 1e-6);
  near(onTop[1], 0.5, 1e-6);
  near(onTop[2], 0.6, 1e-6);
  const far = litSpriteColor(rgb, [{
    kind: "point", color: [1, 1, 1], intensity: 1, range: 10, x: 10, y: 0, z: 0,
  }], { x: 0, y: 0, z: 0 }, "world");
  near(far[0], 0.2, 1e-6);
  near(far[1], 0.25, 1e-6);
  near(far[2], 0.3, 1e-6);
  const screen = litSpriteColor(rgb, [{ kind: "point", intensity: 1, range: 10 }], { x: 0, y: 0, z: 0 }, "screen");
  assert.deepEqual(screen, rgb);
});

test("a sphere rests on a static box and a ray reports that distance", () => {
  const ball = {
    id: "ball", motion: "dynamic", shape: "sphere", radius: 0.5, mass: 1,
    bounce: 0, friction: 0.2, x: 0, y: 4, z: 0, vx: 0, vy: 0, vz: 0,
  };
  const floor = {
    id: "floor", motion: "static", shape: "box", width: 4, height: 1, depth: 4,
    x: 0, y: -0.5, z: 0,
  };
  for (let step = 0; step < 80; step += 1) {
    stepBodies3d([ball, floor], 0.02, { x: 0, y: -9.81, z: 0 });
  }
  near(ball.y, 0.5, 1e-3);
  near(ball.vy, 0, 1e-3);
  const hit = raycast3d([floor], { x: 0, y: 4, z: 0 }, { x: 0, y: -1, z: 0 });
  near(hit.distance, 4, 1e-3);
  near(hit.y, 0, 1e-3);
});

test("a capsule stays on the floor and out of the wall", () => {
  const hero = { x: 0, y: 1, z: 0, radius: 0.4, height: 2, step: 0.4, slope: 50 };
  const floor = {
    id: "floor", motion: "static", shape: "box", x: 0, y: -0.5, z: 0, width: 10, height: 1, depth: 10,
  };
  const wall = {
    id: "wall", motion: "static", shape: "box", x: 2, y: 1, z: 0, width: 1, height: 2, depth: 4,
  };
  const moved = move3d(hero, 5, -1, 0, [floor, wall]);
  assert.equal(moved.grounded, true);
  near(moved.y, 1, 1e-3);
  assert.ok(moved.x < 1.5 - 0.4 + 1e-3);
  assert.ok(moved.x > 0);
});

test("a ray hits one triangle and a dynamic mesh3d fails to load", () => {
  const mesh = {
    id: "tri", motion: "static", shape: "mesh",
    positions: [0, 0, 0, 1, 0, 0, 0, 0, 1],
    indices: [0, 1, 2],
  };
  const hit = raycast3d([mesh], { x: 0.2, y: 2, z: 0.2 }, { x: 0, y: -1, z: 0 });
  near(hit.distance, 2, 1e-3);
  assert.throws(() => rejectDynamicMesh("dynamic"), /mesh3d requires a static body\./);
  const world = createWorld("view");
  assert.throws(() => world.place({
    id: "bad",
    pose: {},
    components: [
      { type: "body3d", motion: "dynamic" },
      { type: "mesh3d", mesh: "tri.mesh" },
    ],
    children: [],
  }), /mesh3d requires a static body\./);
});

test("a weight of 1 on the child bone lands on that bone", () => {
  assert.match(SKIN_GLSL, /a_weights/);
  assert.match(SKIN_HLSL, /weights/);
  const palette = skinPalette("hero.mesh", [
    { world: identityMat(), inverseBind: identityMat() },
    { world: translationMat(1, 2, 0), inverseBind: translationMat(-1, 0, 0) },
  ]);
  const point = skinVertex({ x: 1, y: 0, z: 0 }, [1, 0, 0, 0], [1, 0, 0, 0], palette);
  near(point.x, 1, 1e-4);
  near(point.y, 2, 1e-4);
  near(point.z, 0, 1e-4);
  assert.throws(() => skinPalette("big.mesh", new Array(65).fill({ world: identityMat(), inverseBind: identityMat() })),
    /Skin 'big\.mesh' exceeds 64 bones\./);
});

test("a bone track rotates the child 90 degrees about Z", () => {
  const world = createWorld("view");
  world.place({
    id: "parent",
    pose: {},
    components: [{ type: "mesh", shape: "box" }],
    children: [],
  });
  world.place({
    id: "child",
    parent: "parent",
    pose: { x: 1 },
    components: [{ type: "mesh", shape: "box" }],
    children: [],
  });
  world.applyWrites("parent", [{ path: "bone:parent.rotationZ", value: 90 }]);
  const child = world.node("child");
  near(child.worldX, 0, 1e-4);
  near(child.worldY, 1, 1e-4);
  near(child.worldZ, 0, 1e-4);
});

test("an in-reach target puts the end on the target", () => {
  const solved = solveIk2(1, 1, { x: 1, y: 0, z: 0 }, { x: 0, y: 1, z: 0 });
  near(solved.end.x, 1, 1e-3);
  near(solved.end.y, 0, 1e-3);
  near(solved.end.z, 0, 1e-3);
  assert.ok(Math.abs(solved.elbow.y) > 0.2);
});

test("Hi lays two glyphs with the second one advance to the right", () => {
  const font = {
    size: 16,
    lineHeight: 20,
    glyphs: {
      H: { advance: 10, width: 8, height: 12, u0: 0, v0: 0, u1: 0.5, v1: 0.5 },
      i: { advance: 4, width: 2, height: 12, u0: 0.5, v0: 0, u1: 0.6, v1: 0.5 },
    },
  };
  const records = layoutText("Hi", font, 32, "left");
  assert.equal(records.length, 2);
  assert.equal(records[0].x, 0);
  assert.equal(records[1].x, 20);
  const world = createWorld("view");
  world.defineFont("ui.font.json", font);
  world.place({
    id: "label",
    pose: { x: 20, y: 30 },
    components: [{ type: "text", font: "ui.font.json", text: "Hi", size: 32, align: "left" }],
    children: [],
  });
  const glyphs = world.visuals().filter((visual) => visual.id.startsWith("label"));
  assert.equal(glyphs.length, 2);
  assert.equal(glyphs[0].x, 20);
  assert.equal(glyphs[1].x, 40);
  world.set("label", { text: "i" });
  const next = world.visuals().filter((visual) => visual.id.startsWith("label"));
  assert.equal(next.length, 1);
});

test("a fake socket records a sent frame and a 64 KB message throws", () => {
  const frames = [];
  const net = createNet({ send(frame) { frames.push(frame); } });
  let heard = "";
  net.onMessage((frame) => { heard = frame; });
  net.host(8787);
  net.join("ws://127.0.0.1:8787");
  net.send('{"ok":true}');
  assert.deepEqual(frames, ['{"ok":true}']);
  net.receive('{"hi":1}');
  assert.equal(heard, '{"hi":1}');
  assert.throws(() => net.send("x".repeat(65537)), /Net message exceeds 64 KB\./);
});

test("a host spawn arrives on the peer and a field follows on the state message", () => {
  const host = createReplication();
  const peer = createPeer("peer");
  host.addPeer(peer);
  host.replicate("coin.component");
  host.spawn("coin", "coin.component", { x: 1, y: 2, z: 3 }, "host");
  assert.equal(peer.nodes.get("coin").id, "coin");
  host.mutate("coin", { fields: { score: 4 } });
  host.publish();
  const state = peer.inbox.find((message) => message.kind === "state");
  assert.equal(state.nodes[0].id, "coin");
  assert.equal(state.nodes[0].fields.score, 4);
  assert.equal(peer.nodes.get("coin").fields.score, 4);
});

test("an owner call runs and a non-owner call does not", () => {
  const host = createReplication();
  const peer = createPeer("owner");
  host.addPeer(peer);
  host.spawn("pawn", "pawn.component", { x: 0, y: 0, z: 0 }, "owner");
  peer.nodes.get("pawn").actions = { onHit() {} };
  assert.equal(host.remote("owner", "pawn", "onHit", 1), true);
  assert.equal(peer.calls.length, 1);
  assert.equal(host.remote("other", "pawn", "onHit", 2), false);
  assert.equal(peer.calls.length, 1);
  assert.equal(host.remote("host", "pawn", "onHit", null), true);
  assert.equal(peer.calls.length, 2);
});

test("a far peer misses the moving node and a near peer receives it", () => {
  const host = createReplication();
  const nearPeer = createPeer("near");
  nearPeer.x = 1;
  const farPeer = createPeer("far");
  farPeer.x = 100;
  host.addPeer(nearPeer);
  host.addPeer(farPeer);
  host.spawn("mover", "pawn.component", { x: 0, y: 0, z: 0 }, "host");
  host.interest("mover", 10);
  host.mutate("mover", { x: 2 });
  host.publish();
  const nearState = nearPeer.inbox.filter((message) => message.kind === "state");
  const farState = farPeer.inbox.filter((message) => message.kind === "state");
  assert.equal(nearState.length, 1);
  assert.equal(nearState[0].nodes[0].id, "mover");
  assert.equal(farState.length, 0);
  assert.equal(nearPeer.inbox.some((message) => message.kind === "spawn"), true);
  assert.equal(farPeer.inbox.some((message) => message.kind === "spawn"), true);
});
