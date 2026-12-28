import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const native = path.join(path.dirname(fileURLToPath(import.meta.url)), "bin", "world-fixture.dll");
function run(objects, steps, files = {}) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-canvas-"));
  const file = path.join(dir, "test.json");
  try {
    writeFileSync(file, JSON.stringify({ files: { ...files, "test.scene": { objects } }, scene: "test.scene", steps }));
    return JSON.parse(execFileSync("dotnet", [native, file], { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }));
  } finally { rmSync(dir, { recursive: true, force: true }); }
}

test("nested stretched and fixed rectangles lay out sprites and follow viewport changes", () => {
  const objects = [{ id: "canvas", components: [{ type: "canvas", safe: true }], children: [{
    id: "panel", components: [{ type: "rect", anchorMin: { x: 0.1, y: 0.1 }, anchorMax: { x: 0.9, y: 0.9 },
      left: 10, right: 20, top: 5, bottom: 15 }], children: [{
      id: "child", scaleX: 2, components: [
        { type: "rect", anchorMin: { x: 0.5, y: 0.5 }, anchorMax: { x: 0.5, y: 0.5 },
          pivot: { x: 0.25, y: 0.75 }, left: 3, bottom: 4, width: 40, height: 20 },
        { type: "sprite" },
      ],
    }],
  }] }];
  const result = run(objects, [
    { op: "viewport", width: 400, height: 200 }, { op: "layout", id: "panel" },
    { op: "layout", id: "child" }, { op: "uiDraw", id: "child" },
    { op: "viewport", width: 600, height: 300 }, { op: "layout", id: "child" },
    { op: "uiDraw", id: "child" },
  ]);
  assert.deepEqual(result.calls, [
    "layout:panel:50:25:290:140", "layout:child:188:76:40:20", "uiDraw:child:188:76:80:20:0:0",
    "layout:child:288:126:40:20", "uiDraw:child:288:126:80:20:0:0",
  ]);
});

test("explicit canvas size, disabled rects, nested canvases and world y orientation", () => {
  const result = run([{ id: "root", components: [{ type: "canvas", size: { width: 200, height: 100 } },
    { type: "rect", width: 50, height: 40 }], children: [
    { id: "disabled", components: [{ type: "rect", enabled: false }, { type: "sprite" }] },
    { id: "nested", components: [{ type: "canvas", mode: "world", size: { width: 40, height: 60 } },
      { type: "rect", anchorMin: { x: 1, y: 1 }, anchorMax: { x: 1, y: 1 },
        pivot: { x: 0, y: 0 }, bottom: 3, width: 10, height: 20 }] },
  ] }], [
    { op: "viewport", width: 900, height: 700 }, { op: "layout", id: "disabled" },
    { op: "layout", id: "nested" }, { op: "uiDraw", id: "disabled" },
  ]);
  assert.deepEqual(result.calls, ["layout:disabled:-25:-20:50:40", "layout:nested:40:43:10:20",
    "uiDraw:disabled:-25:-20:50:40:0:0"]);
});

test("canvas and rect snapshot fields restore layout atomically", () => {
  const objects = [{ id: "ui", components: [{ type: "canvas", size: { width: 200, height: 100 } },
    { type: "rect", anchorMax: { x: 1, y: 1 }, left: 10 }, { type: "sprite" }] }];
  const saved = JSON.parse(run(objects, [{ op: "capture" }]).calls[0].slice("capture:".length));
  saved.nodes[0].components[0].fields.size.width = 300;
  saved.nodes[0].components[1].fields.left = 25;
  assert.deepEqual(run(objects, [{ op: "apply", value: saved }, { op: "layout", id: "ui" }]).calls,
    ["layout:ui:25:0:275:100"]);
  saved.nodes[0].components[1].fields.anchorMin.x = 2;
  const failed = run(objects, [{ op: "tryApply", value: saved }, { op: "layout", id: "ui" }]).calls;
  assert.match(failed[0], /^applyError:/);
  assert.equal(failed[1], "layout:ui:10:0:190:100");
});

test("invalid anchor and canvas sizes are rejected", () => {
  for (const component of [
    { type: "canvas", size: { width: 0, height: 1 } },
    { type: "canvas", size: { width: 10 } },
    { type: "rect", anchorMin: { x: -0.1 } },
    { type: "rect", height: 0 },
  ]) {
    assert.throws(() => run([{ id: "bad", components: [component] }], []));
  }
});

const widgetRect = { type: "rect", pivot: { x: 0, y: 0 }, width: 100, height: 100 };
const pointer = (type, x, y = 50, pointerId = 1) => ({ op: "pointer", type, x, y, pointerId, record: true });

const worldRect = { type: "rect", pivot: { x: 0, y: 1 }, width: 2, height: 2 };
const camera = projection => ({ id: "camera", z: 10, components: [
  { type: "camera", projection, size: 5, fov: 90, targetX: 0, targetY: 0, targetZ: 0 },
] });
const planeDraws = calls => JSON.parse(calls.find(call => call.startsWith("planeDraw:")).slice(10));

test("world canvas projects sprites, text, and widget visuals onto the transformed plane", () => {
  const font = { size: 2, lineHeight: 2, glyphs: {
    A: { advance: 1, width: 1, height: 1, u0: 0, v0: 0, u1: 1, v1: 1 },
  } };
  const result = run([camera("orthographic"), {
    id: "canvas", x: 1, y: 2, z: 3, rotationY: 60, scaleX: 2, scaleY: 3,
    components: [{ type: "canvas", mode: "world", size: { width: 2, height: 2 } }],
    children: [
      { id: "sprite", components: [worldRect, { type: "sprite" }] },
      { id: "button", components: [worldRect, { type: "button", text: "A", font: "font.json" }] },
    ],
  }], [{ op: "planeDraw", id: "sprite" }, { op: "planeDraw", id: "button" }], { "font.json": font });
  const sprite = planeDraws(result.calls)[0];
  assert.equal(sprite.plane, true);
  assert.ok(Math.abs(sprite.x - 1) < 1e-8 && Math.abs(sprite.y - 8) < 1e-8 && Math.abs(sprite.z - 3) < 1e-8);
  assert.ok(Math.abs(sprite.right[0] - 2) < 1e-8 && Math.abs(sprite.right[2] + 2 * Math.sqrt(3)) < 1e-8);
  assert.deepEqual(sprite.down, [0, -6, 0]);
  const button = JSON.parse(result.calls[1].slice(10));
  assert.deepEqual(button.map(item => item.id), ["button#widget-background", "button#widget-label#glyph0"]);
  assert.ok(button.every(item => item.plane && Math.abs(item.right[2]) > 0));
});

test("world slider input follows the tilted plane and captured drags", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", x: -0.5, y: -1, rotationY: 60,
    components: [{ type: "canvas", mode: "world", size: { width: 2, height: 2 } }],
    children: [{ id: "slider", components: [worldRect, { type: "slider", change: "changed()" }] }],
  }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", 95, 100),
    pointer("move", 105, 100), pointer("move", 150, 100), pointer("up", 150, 100), { op: "capture" }]);
  assert.equal(result.calls[0], "pointer:true");
  assert.ok(Math.abs(JSON.parse(result.calls[1].slice(result.calls[1].indexOf("{"))).value - 0.25) < 1e-6);
  assert.ok(Math.abs(JSON.parse(result.calls[3].slice(result.calls[3].indexOf("{"))).value - 0.75) < 1e-6);
  assert.equal(JSON.parse(result.calls[5].slice(result.calls[5].indexOf("{"))).value, 1);
  assert.equal(JSON.parse(result.calls.at(-1).slice(8)).nodes.find(node => node.id === "slider").components[1].fields.value, 1);
});

test("perspective pointer rays track tilted sliders with depth-dependent scaling", () => {
  const screenX = fraction => 100 + 100 * (-0.5 + fraction) / (10 + Math.sqrt(3) * fraction);
  const result = run([camera("perspective"), {
    id: "canvas", x: -0.5, y: -1, rotationY: 60,
    components: [{ type: "canvas", mode: "world", size: { width: 2, height: 2 } }],
    children: [{ id: "slider", components: [worldRect, { type: "slider", change: "changed()" }] }],
  }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", screenX(0.25), 100),
    pointer("move", screenX(0.75), 100), pointer("up", screenX(0.75), 100)]);
  assert.ok(Math.abs(JSON.parse(result.calls[1].slice(result.calls[1].indexOf("{"))).value - 0.25) < 1e-6);
  assert.ok(Math.abs(JSON.parse(result.calls[3].slice(result.calls[3].indexOf("{"))).value - 0.75) < 1e-6);
});

test("perspective world buttons respect camera projection and reject planes behind the camera", () => {
  const button = { id: "canvas", x: -1, y: -1, components: [
    { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
  ], children: [{ id: "button", components: [worldRect, { type: "button", click: "clicked()" }] }] };
  const steps = [{ op: "viewport", width: 200, height: 200 }, pointer("down", 100, 100),
    pointer("up", 100, 100), pointer("down", 120, 100)];
  assert.deepEqual(run([camera("perspective"), button], steps).calls,
    ["pointer:true", "click:button:0", "pointer:true", "pointer:false"]);
  assert.deepEqual(run([camera("perspective"), { ...button, z: 11 }], steps).calls,
    ["pointer:false", "pointer:false", "pointer:false"]);
});

test("world widget projection follows camera motion, resize, and snapshot restoration", () => {
  const objects = [camera("orthographic"), {
    id: "canvas", x: -1, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "button", components: [worldRect, { type: "button", click: "clicked()" }] }],
  }];
  const saved = JSON.parse(run(objects, [{ op: "capture" }]).calls[0].slice(8));
  const result = run(objects, [{ op: "viewport", width: 200, height: 200 },
    { op: "set", id: "camera", fields: { x: 10 } }, pointer("down", 82, 100), pointer("up", 82, 100),
    { op: "apply", value: saved }, { op: "viewport", width: 400, height: 400 },
    pointer("down", 164, 200), pointer("up", 164, 200)]);
  assert.deepEqual(result.calls, ["pointer:false", "pointer:false", "pointer:true", "click:button:0", "pointer:true"]);
});

test("edge-on world canvases do not accept pointer hits", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", rotationY: 90, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "button", components: [worldRect, { type: "button", click: "clicked()" }] }],
  }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", 100, 100)]);
  assert.deepEqual(result.calls, ["pointer:false"]);
});

test("child rotation follows the world canvas y-up orientation for rendering and input", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", components: [{ type: "canvas", mode: "world", size: { width: 2, height: 2 } }],
    children: [{ id: "button", rotation: 90, components: [
      worldRect, { type: "button", click: "clicked()" },
    ] }],
  }], [{ op: "viewport", width: 200, height: 200 }, { op: "planeDraw", id: "button" },
    pointer("down", 120, 40), pointer("up", 120, 40), pointer("down", 120, 80)]);
  const visual = planeDraws(result.calls)[0];
  assert.ok(Math.abs(visual.right[0]) < 1e-8 && Math.abs(visual.right[1] - 2) < 1e-8);
  assert.ok(Math.abs(visual.down[0] - 2) < 1e-8 && Math.abs(visual.down[1]) < 1e-8);
  assert.deepEqual(result.calls.slice(1), ["pointer:true", "click:button:0", "pointer:true", "pointer:false"]);
});

test("child 3D tilt transforms sprites, button labels and pointer hits together", () => {
  const font = { size: 2, lineHeight: 2, glyphs: {
    A: { advance: 1, width: 1, height: 1, u0: 0, v0: 0, u1: 1, v1: 1 },
  } };
  const result = run([camera("orthographic"), {
    id: "canvas", x: -0.5, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [
      { id: "sprite", rotationY: 60, components: [worldRect, { type: "sprite" }] },
      { id: "button", rotationY: 60, components: [
        worldRect, { type: "button", text: "A", font: "font.json", click: "clicked()" },
      ] },
    ],
  }], [{ op: "viewport", width: 200, height: 200 }, { op: "planeDraw", id: "sprite" },
    { op: "planeDraw", id: "button" }, pointer("down", 100, 100), pointer("up", 100, 100),
    pointer("down", 115, 100)], { "font.json": font });
  const sprite = planeDraws(result.calls)[0];
  assert.ok(Math.abs(sprite.x + 0.5) < 1e-8 && Math.abs(sprite.y - 1) < 1e-8);
  assert.ok(Math.abs(sprite.right[0] - 1) < 1e-8 && Math.abs(sprite.right[2] + Math.sqrt(3)) < 1e-8);
  const button = JSON.parse(result.calls[1].slice(10));
  assert.deepEqual(button.map(item => item.id), ["button#widget-background", "button#widget-label#glyph0"]);
  assert.ok(button.every(item => item.plane && Math.abs(item.right[2]) > 0));
  assert.deepEqual(result.calls.slice(2), ["pointer:true", "click:button:0", "pointer:true", "pointer:false"]);
});

test("child 3D tilt composes with the canvas rotation and nonuniform scale", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", x: 1, y: 2, z: 3, rotationX: 90, scaleX: 2, scaleY: 3, scaleZ: 4,
    components: [{ type: "canvas", mode: "world", size: { width: 2, height: 2 } }],
    children: [{ id: "sprite", rotationY: 60, components: [worldRect, { type: "sprite" }] }],
  }], [{ op: "planeDraw", id: "sprite" }]);
  const sprite = planeDraws(result.calls)[0];
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-8, `${a} != ${b}`);
  [sprite.x, sprite.y, sprite.z].forEach((value, i) => near(value, [1, 2, 9][i]));
  sprite.right.forEach((value, i) => near(value, [2, 4 * Math.sqrt(3), 0][i]));
  sprite.down.forEach((value, i) => near(value, [0, 0, -6][i]));
});

test("nested world rectangles inherit parent tilt, scale and local depth", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", components: [{ type: "canvas", mode: "world", size: { width: 2, height: 2 } }],
    children: [{ id: "parent", rotationY: 60, scaleX: 2, scaleY: 2, components: [worldRect], children: [{
      id: "child", z: 2, rotationX: 60, components: [
        { type: "rect", pivot: { x: 0, y: 1 }, left: 1, width: 1, height: 1 }, { type: "sprite" },
      ],
    }] }],
  }], [{ op: "planeDraw", id: "child" }]);
  const visual = planeDraws(result.calls)[0];
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-8, `${a} != ${b}`);
  [visual.x, visual.y, visual.z].forEach((value, i) => near(value, [1 + Math.sqrt(3), 0, 1 - Math.sqrt(3)][i]));
  visual.right.forEach((value, i) => near(value, [1, 0, -Math.sqrt(3)][i]));
  visual.down.forEach((value, i) => near(value, [-0.75, -1, -Math.sqrt(3) / 4][i]));
});

test("nested world widget hits follow the tilted parent rectangle", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", x: -1, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "parent", rotationY: 60, components: [worldRect], children: [{
      id: "button", components: [
        { type: "rect", pivot: { x: 0, y: 1 }, left: 1, width: 1, height: 1 },
        { type: "button", click: "clicked()" },
      ],
    }] }],
  }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", 95, 110),
    pointer("up", 95, 110), pointer("down", 110, 110)]);
  assert.deepEqual(result.calls, ["pointer:true", "click:button:0", "pointer:true", "pointer:false"]);
});

test("nested sheared sliders match their plane under both camera projections", () => {
  for (const projection of ["orthographic", "perspective"]) {
    const objects = [camera(projection), {
      id: "canvas", x: -1, y: -1, rotationX: 10, scaleX: 1.5, components: [
        { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
      ], children: [{ id: "parent", rotationY: 40, scaleY: 1.5, components: [worldRect], children: [{
        id: "slider", rotationX: 35, rotationZ: 20, z: 0.2, components: [
          worldRect, { type: "sprite" }, { type: "slider", change: "changed()" },
        ],
      }] }],
    }];
    const visual = planeDraws(run(objects, [{ op: "planeDraw", id: "slider" }]).calls)[0];
    const screen = (u, v) => {
      const xyz = [visual.x, visual.y, visual.z]
        .map((origin, i) => origin + u * visual.right[i] + v * visual.down[i]);
      const scale = projection === "orthographic" ? 20 : 100 / (10 - xyz[2]);
      return [100 + xyz[0] * scale, 100 - xyz[1] * scale];
    };
    const [x0, y0] = screen(0.25, 0.5), [x1, y1] = screen(0.75, 0.5);
    const calls = run(objects, [{ op: "viewport", width: 200, height: 200 },
      pointer("down", x0, y0), pointer("move", x1, y1), pointer("up", x1, y1)]).calls;
    assert.ok(Math.abs(JSON.parse(calls[1].slice(calls[1].indexOf("{"))).value - 0.25) < 1e-6, projection);
    assert.ok(Math.abs(JSON.parse(calls[3].slice(calls[3].indexOf("{"))).value - 0.75) < 1e-6, projection);
  }
});

test("tilted child sliders track perspective drags and snapshot restoration", () => {
  const objects = [camera("perspective"), {
    id: "canvas", x: -0.5, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "slider", rotationY: 60, components: [
      worldRect, { type: "slider", change: "changed()" },
    ] }],
  }];
  const saved = JSON.parse(run(objects, [{ op: "capture" }]).calls[0].slice(8));
  const screenX = fraction => 100 + 100 * (-0.5 + fraction) / (10 + Math.sqrt(3) * fraction);
  const result = run(objects, [{ op: "viewport", width: 200, height: 200 },
    pointer("down", screenX(0.25), 100), pointer("move", screenX(0.75), 100), pointer("up", screenX(0.75), 100),
    { op: "set", id: "slider", fields: { rotationY: 90 } }, pointer("down", 100, 100),
    { op: "apply", value: saved }, pointer("down", screenX(0.5), 100)]);
  assert.ok(Math.abs(JSON.parse(result.calls[1].slice(result.calls[1].indexOf("{"))).value - 0.25) < 1e-6);
  assert.ok(Math.abs(JSON.parse(result.calls[3].slice(result.calls[3].indexOf("{"))).value - 0.75) < 1e-6);
  assert.equal(result.calls[5], "pointer:false");
  assert.equal(result.calls[6], "pointer:true");
  assert.ok(Math.abs(JSON.parse(result.calls[7].slice(result.calls[7].indexOf("{"))).value - 0.5) < 1e-6);
});

test("world widgets are occluded by the actual rendered primitive meshes", () => {
  for (const shape of ["box", "sphere", "capsule", "cylinder", "plane", "quad"]) {
    const result = run([camera("orthographic"), {
      id: "canvas", x: -1, y: -1, components: [
        { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
      ], children: [{ id: "button", components: [worldRect, { type: "button", click: "clicked()" }] }],
    }, {
      id: "blocker", z: 2, rotationX: shape === "plane" || shape === "quad" ? 90 : 0,
      components: [{ type: "mesh", shape, width: 1, height: 1, depth: 1 }],
    }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", 100, 100),
      pointer("down", 85, 100), pointer("up", 85, 100),
      { op: "set", id: "blocker", fields: { z: -2 } }, pointer("down", 100, 100), pointer("up", 100, 100),
      { op: "set", id: "blocker", fields: { z: 2, enabled: false } }, pointer("down", 100, 100)]);
    assert.deepEqual(result.calls, ["pointer:false", "pointer:true", "click:button:0", "pointer:true",
      "pointer:true", "click:button:0", "pointer:true", "pointer:true", "click:button:0"], shape);
  }
});

test("camera masks hide world widgets and exclude masked meshes from hit occlusion", () => {
  const cam = camera("orthographic");
  cam.components[0].mask = 2;
  const result = run([cam, {
    id: "canvas", x: -1, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "button", layer: 1, components: [
      worldRect, { type: "button", click: "clicked()" },
    ] }],
  }, {
    id: "blocker", layer: 2, z: 2, components: [{ type: "mesh" }],
  }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", 100, 100),
    pointer("up", 100, 100), { op: "set", id: "blocker", fields: { layer: 1 } },
    pointer("down", 100, 100), { op: "set", id: "button", fields: { layer: 2 } },
    { op: "set", id: "blocker", fields: { layer: 2 } }, pointer("down", 100, 100)]);
  assert.deepEqual(result.calls, ["pointer:true", "click:button:0", "pointer:true", "pointer:false", "pointer:false"]);
});

test("camera masks do not hide overlay widgets or prevent their input", () => {
  const cam = camera("orthographic");
  cam.components[0].mask = 0;
  const result = run([cam, { id: "canvas", components: [{ type: "canvas" }], children: [{
    id: "button", layer: 31, components: [widgetRect, { type: "button", click: "clicked()" }],
  }] }], [{ op: "viewport", width: 200, height: 200 }, { op: "drawIds" },
    pointer("down", 50, 50), pointer("up", 50, 50)]);
  assert.deepEqual(result.calls, ["drawIds:button#widget-background",
    "pointer:true", "click:button:0", "pointer:true"]);
});

test("mesh back faces do not occlude and captured slider drags survive occlusion", () => {
  const scene = [camera("orthographic"), {
    id: "canvas", x: -1, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "slider", components: [worldRect, { type: "slider", change: "changed()" }] }],
  }, {
    id: "blocker", z: 2, rotationX: -90,
    components: [{ type: "mesh", shape: "plane", width: 1, depth: 1 }],
  }];
  const result = run(scene, [{ op: "viewport", width: 200, height: 200 },
    pointer("down", 100, 100), pointer("up", 100, 100),
    { op: "set", id: "blocker", fields: { rotationX: 90 } },
    pointer("down", 85, 100), pointer("move", 100, 100), pointer("up", 100, 100)]);
  assert.equal(result.calls[0], "pointer:true");
  assert.equal(result.calls[3], "pointer:true");
  assert.equal(result.calls[5], "pointer:true");
  assert.ok(Math.abs(JSON.parse(result.calls[6].slice(result.calls[6].indexOf("{"))).value - 0.5) < 1e-8);
});

test("clipped and camera-enclosing meshes do not occlude world input", () => {
  const result = run([camera("perspective"), {
    id: "canvas", x: -1, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "button", components: [worldRect, { type: "button", click: "clicked()" }] }],
  }, {
    id: "blocker", z: 9.95, rotationX: 90, components: [{ type: "mesh", shape: "plane" }],
  }], [{ op: "viewport", width: 200, height: 200 }, pointer("down", 100, 100), pointer("up", 100, 100),
    { op: "set", id: "blocker", fields: {
      shape: "box", z: 10, rotationX: 0, width: 4, height: 4, depth: 4,
    } }, pointer("down", 100, 100), pointer("up", 100, 100)]);
  assert.deepEqual(result.calls, ["pointer:true", "click:button:0", "pointer:true",
    "pointer:true", "click:button:0", "pointer:true"]);
});

test("world toggle release behind a mesh does not activate", () => {
  const result = run([camera("orthographic"), {
    id: "canvas", x: -1, y: -1, components: [
      { type: "canvas", mode: "world", size: { width: 2, height: 2 } },
    ], children: [{ id: "toggle", components: [worldRect, { type: "toggle", change: "changed()" }] }],
  }, { id: "blocker", z: 2, components: [{ type: "mesh" }] }],
  [{ op: "viewport", width: 200, height: 200 }, pointer("down", 85, 100), pointer("up", 100, 100),
    pointer("down", 85, 100), pointer("up", 85, 100)]);
  assert.deepEqual(result.calls, ["pointer:true", "pointer:true", "pointer:true", "pointer:true",
    'change:toggle:0:{"value":true}']);
});

test("the front sprite's sorting order determines which button receives input", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "front", components: [widgetRect, { type: "sprite", sortingLayer: 2 },
      { type: "button", click: "front()" }] },
    { id: "back", components: [widgetRect, { type: "sprite" }, { type: "button", click: "back()" }] },
  ] }], [pointer("down", 50), pointer("up", 50)]);
  assert.deepEqual(result.calls, ["pointer:true", "click:front:0", "pointer:true"]);
});

test("sliders drag and clamp independently across pointer ids", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "slider", components: [widgetRect, { type: "slider", min: -10, max: 10, change: "changed()" }] },
  ] }], [pointer("down", 25, 50, 1), pointer("move", 150, 50, 1),
    pointer("move", 20, 50, 2), pointer("cancel", 0, 0, 1), pointer("move", 0, 50, 1),
    { op: "capture" }]);
  assert.deepEqual(result.calls.slice(0, -1), [
    "pointer:true", 'change:slider:0:{"value":-5}', "pointer:true", 'change:slider:0:{"value":10}',
    "pointer:false", "pointer:true", "pointer:false",
  ]);
  const saved = JSON.parse(result.calls.at(-1).slice("capture:".length));
  assert.equal(saved.nodes.find(node => node.id === "slider").components[1].fields.value, 10);
  assert.equal(saved.nodes.find(node => node.id === "slider").components[1].fields.change, "changed()");
});

test("nonblocking toggles forward every pointer but still toggle on release inside", () => {
  const objects = [{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "toggle", components: [widgetRect, { type: "toggle", blocks: false, change: "changed()" }] },
  ] }];
  const result = run(objects, [pointer("down", 20), pointer("up", 20), pointer("down", 20),
    pointer("cancel", 20), pointer("down", 20), pointer("up", 200), { op: "capture" }]);
  assert.deepEqual(result.calls.slice(0, -1), ["pointer:false", "pointer:false",
    'change:toggle:0:{"value":true}', "pointer:false", "pointer:false", "pointer:false", "pointer:false"]);
  const saved = JSON.parse(result.calls.at(-1).slice("capture:".length));
  assert.equal(saved.nodes.find(node => node.id === "toggle").components[1].fields.checked, true);
  const restored = run(objects, [{ op: "apply", value: saved }, pointer("down", 20), pointer("up", 20)]);
  assert.deepEqual(restored.calls, ["pointer:false", "pointer:false", 'change:toggle:0:{"value":false}']);
});

test("disabled widgets and inactive nodes do not capture pointer input", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "off", components: [widgetRect, { type: "button", enabled: false, click: "off()" }] },
    { id: "hidden", enabled: false, components: [widgetRect, { type: "button", click: "hidden()" }] },
  ] }], [pointer("down", 50)]);
  assert.deepEqual(result.calls, ["pointer:false"]);
});

const draws = calls => calls.filter(call => call.startsWith("widgetDraw:"))
  .map(call => JSON.parse(call.slice("widgetDraw:".length)));

test("buttons render their background and centered cooked-font label", () => {
  const font = { size: 16, lineHeight: 20, glyphs: {
    H: { advance: 10, width: 8, height: 12, u0: 0, v0: 0, u1: 0.5, v1: 0.5 },
    i: { advance: 4, width: 2, height: 12, u0: 0.5, v0: 0, u1: 0.75, v1: 0.5 },
  } };
  const output = run([{ id: "canvas", components: [{ type: "canvas" }], children: [{
    id: "button", components: [{ ...widgetRect, height: 20 }, {
      type: "button", text: "Hi", font: "ui.font.json", color: "#ff0000", background: "#123456",
    }],
  }] }], [{ op: "widgetDraw", id: "button" }], { "ui.font.json": font });
  const visuals = draws(output.calls)[0];
  assert.deepEqual(visuals.map(item => item.id),
    ["button#widget-background", "button#widget-label#glyph0", "button#widget-label#glyph1"]);
  assert.deepEqual([visuals[0].x, visuals[0].y, visuals[0].width, visuals[0].height, visuals[0].color],
    [0, 0, 100, 20, "#123456"]);
  assert.deepEqual([visuals[1].x, visuals[2].x, visuals[1].color, visuals[1].image, visuals[2].u0, visuals[2].u1],
    [43, 53, "#ff0000", "ui.font.png", 0.5, 0.75]);
});

test("slider and toggle visuals follow live pointer state and snapshot restoration", () => {
  const objects = [{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "slider", components: [{ ...widgetRect, height: 20 }, { type: "slider" }] },
    { id: "toggle", components: [{ ...widgetRect, left: 120, height: 20 }, { type: "toggle" }] },
  ] }];
  const output = run(objects, [
    { op: "widgetDraw", id: "slider" }, pointer("down", 50, 10), { op: "widgetDraw", id: "slider" },
    pointer("move", 100, 10), { op: "widgetDraw", id: "slider" }, pointer("up", 100, 10),
    { op: "widgetDraw", id: "toggle" }, pointer("down", 130, 10), pointer("up", 130, 10),
    { op: "widgetDraw", id: "toggle" }, { op: "capture" },
  ]);
  const visuals = draws(output.calls);
  assert.deepEqual(visuals[0].map(item => item.id), ["slider#widget-track", "slider#widget-thumb"]);
  assert.equal(visuals[1].find(item => item.id.endsWith("-fill")).width, 50);
  assert.equal(visuals[2].find(item => item.id.endsWith("-fill")).width, 100);
  assert.equal(visuals[2].find(item => item.id.endsWith("-thumb")).x +
    visuals[2].find(item => item.id.endsWith("-thumb")).width, 100);
  assert.equal(visuals[3].length, 1);
  assert.deepEqual(visuals[4].map(item => item.id), ["toggle#widget-background", "toggle#widget-check"]);
  const saved = JSON.parse(output.calls.find(call => call.startsWith("capture:")).slice("capture:".length));
  const restored = draws(run(objects, [{ op: "apply", value: saved }, { op: "widgetDraw", id: "slider" },
    { op: "widgetDraw", id: "toggle" }]).calls);
  assert.equal(restored[0].find(item => item.id.endsWith("-fill")).width, 100);
  assert.equal(restored[1].length, 2);
});

test("authored sprites suppress default widget visuals; disabled widgets remain invisible", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "custom", components: [widgetRect, { type: "sprite" }, { type: "button" }] },
    { id: "disabled", components: [widgetRect, { type: "toggle", checked: true, enabled: false }] },
    { id: "no-rect", components: [{ type: "slider" }] },
  ] }], [{ op: "widgetDraw", id: "custom" }, { op: "widgetDraw", id: "disabled" },
    { op: "widgetDraw", id: "no-rect" }]);
  assert.deepEqual(draws(result.calls), [[], [], []]);
});

test("transformed widget hit tests and slider input match their rendered geometry", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [{
    id: "slider", rotation: 90, scaleX: 2, scaleY: 3,
    components: [{ ...widgetRect, height: 20 }, { type: "slider", change: "changed()" }],
  }] }], [pointer("down", -30, 50), { op: "widgetDraw", id: "slider" },
    pointer("move", -30, 150), pointer("up", -30, 150), pointer("down", 50, 10)]);
  assert.deepEqual(result.calls.filter(call => !call.startsWith("widgetDraw:")), [
    "pointer:true", 'change:slider:0:{"value":0.25}', "pointer:true",
    'change:slider:0:{"value":0.75}', "pointer:true", "pointer:false",
  ]);
  const track = draws(result.calls)[0].find(item => item.id.endsWith("-track"));
  assert.equal(track.rotation, 90);
  assert.equal(track.width, 200);
});

test("extreme slider ranges produce finite values and visual geometry", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [{
    id: "slider", components: [widgetRect, {
      type: "slider", min: -1e308, max: 1e308, value: 0, change: "changed()",
    }],
  }] }], [{ op: "widgetDraw", id: "slider" }, pointer("down", 75),
    { op: "widgetDraw", id: "slider" }]);
  const visuals = draws(result.calls);
  assert.equal(visuals[0].find(item => item.id.endsWith("-fill")).width, 50);
  assert.equal(visuals[1].find(item => item.id.endsWith("-fill")).width, 75);
  const change = result.calls.find(call => call.startsWith("change:slider:0:"));
  const value = JSON.parse(change.slice("change:slider:0:".length)).value;
  assert.ok(Number.isFinite(value) && Math.abs(value / 1e308 - 0.5) < 1e-14);
});

test("reversed and zero-width slider ranges render and respond safely", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [
    { id: "reversed", components: [widgetRect, { type: "slider", min: 10, max: 0, value: 5, change: "changed()" }] },
    { id: "fixed", components: [{ ...widgetRect, left: 120 }, { type: "slider", min: 5, max: 5, value: 20, change: "changed()" }] },
  ] }], [{ op: "widgetDraw", id: "reversed" }, { op: "widgetDraw", id: "fixed" },
    pointer("down", 25), pointer("up", 25), pointer("down", 170)]);
  const visuals = draws(result.calls);
  assert.equal(visuals[0].find(item => item.id.endsWith("-fill")).width, 50);
  assert.equal(visuals[1].some(item => item.id.endsWith("-fill")), false);
  assert.ok(result.calls.includes('change:reversed:0:{"value":7.5}'));
  assert.ok(result.calls.includes('change:fixed:0:{"value":5}'));
});
