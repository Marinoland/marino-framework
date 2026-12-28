import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { copyFileSync, existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const native = path.join(here, "bin", "world-fixture.dll");
const tools = path.resolve(here, "..", "..", "..", "tools");
const font = {
  size: 16, lineHeight: 20,
  glyphs: {
    H: { advance: 10, width: 8, height: 12, u0: 0, v0: 0, u1: 0.5, v1: 0.5 },
    i: { advance: 4, width: 2, height: 12, u0: 0.5, v0: 0, u1: 0.75, v1: 0.5 },
    " ": { advance: 5, width: 0, height: 0, u0: 0, v0: 0, u1: 0, v1: 0 },
    "😀": { advance: 12, width: 10, height: 12, u0: 0, v0: 0.5, u1: 0.5, v1: 1 },
    j: { advance: 5, width: 4, height: 10, offsetX: -2, offsetY: 3, u0: 0.5, v0: 0.5, u1: 0.75, v1: 1 },
  },
};

function run(objects, steps, files = { "ui.font.json": font }) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-text-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({ files: { ...files, "test.scene": { objects } }, scene: "test.scene", steps }));
    return JSON.parse(execFileSync("dotnet", [native, fixture], { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }));
  } finally { rmSync(dir, { recursive: true, force: true }); }
}

test("multiline text scales, aligns, advances missing glyphs, and updates through set", () => {
  const objects = [{ id: "label", x: 100, y: 50, components: [
    { type: "text", font: "ui.font.json", text: "Hi?\nH", size: 32, align: "center" },
  ] }];
  const output = run(objects, [{ op: "textDraw", id: "label" }, { op: "set", id: "label", fields: { text: "i" } },
    { op: "textDraw", id: "label" }]);
  assert.deepEqual(output.calls, [
    "textDraw:label#glyph0:78:50:16:24:ui.font.png:0:0:0.5:0.5",
    "textDraw:label#glyph1:98:50:4:24:ui.font.png:0.5:0:0.75:0.5",
    "textDraw:label#glyph2:90:90:16:24:ui.font.png:0:0:0.5:0.5",
    "textDraw:label#glyph0:96:50:4:24:ui.font.png:0.5:0:0.75:0.5",
  ]);
});

test("explicit anchors, supplementary Unicode, spaces, and missing fonts", () => {
  const output = run([
    { id: "unicode", components: [{ type: "text", font: "ui.font.png", text: "😀 H",
      anchorX: 1, anchorY: 0.5, space: "world" }] },
    { id: "missing", components: [{ type: "text", font: "missing.json", text: "H" }] },
    { id: "disabled", components: [{ type: "text", font: "ui.font.json", text: "H", enabled: false }] },
  ], [{ op: "textDraw", id: "unicode" }, { op: "textDraw", id: "missing" }, { op: "textDraw", id: "disabled" }]);
  assert.deepEqual(output.calls, [
    "textDraw:unicode#glyph0:-27:10:10:12:ui.font.png:0:0.5:0.5:1",
    "textDraw:unicode#glyph1:-10:10:8:12:ui.font.png:0:0:0.5:0.5",
  ]);
});

test("cooked glyph offsets and world-space lines use the correct directions", () => {
  const result = run([
    { id: "screen", x: 10, y: 20, components: [{ type: "text", font: "ui.font.json", text: "j", size: 32 }] },
    { id: "world", x: 10, y: 20, components: [{ type: "text", font: "ui.font.json", text: "H\nj", space: "world" }] },
  ], [{ op: "textDraw", id: "screen" }, { op: "textDraw", id: "world" }]);
  assert.deepEqual(result.calls, [
    "textDraw:screen#glyph0:6:26:8:20:ui.font.png:0.5:0.5:0.75:1",
    "textDraw:world#glyph0:10:20:8:12:ui.font.png:0:0:0.5:0.5",
    "textDraw:world#glyph1:8:-3:4:10:ui.font.png:0.5:0.5:0.75:1",
  ]);
});

test("glyphs participate in sprite sorting layers and order", () => {
  const result = run([
    { id: "front", components: [{ type: "sprite", sortingLayer: 2 }] },
    { id: "label", components: [{ type: "text", font: "ui.font.json", text: "Hi", sortingLayer: 1 }] },
    { id: "back", components: [{ type: "sprite" }] },
  ], [{ op: "drawIds" }]);
  assert.deepEqual(result.calls, ["drawIds:back,label#glyph0,label#glyph1,front"]);
});

test("screen text aligns inside a canvas rect and follows viewport changes", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [{
    id: "label", components: [{ type: "rect", anchorMax: { x: 1, y: 1 }, left: 10, right: 10 },
      { type: "text", font: "ui.font.json", text: "Hi", align: "center", anchorY: 0.5 }],
  }] }], [
    { op: "viewport", width: 200, height: 100 }, { op: "textDraw", id: "label" },
    { op: "viewport", width: 400, height: 200 }, { op: "textDraw", id: "label" },
  ]);
  assert.deepEqual(result.calls, [
    "textDraw:label#glyph0:93:40:8:12:ui.font.png:0:0:0.5:0.5",
    "textDraw:label#glyph1:103:40:2:12:ui.font.png:0.5:0:0.75:0.5",
    "textDraw:label#glyph0:193:90:8:12:ui.font.png:0:0:0.5:0.5",
    "textDraw:label#glyph1:203:90:2:12:ui.font.png:0.5:0:0.75:0.5",
  ]);
});

test("canvas text anchors follow the rectangle's scale and rotation", () => {
  const result = run([{ id: "canvas", components: [{ type: "canvas" }], children: [{
    id: "label", scaleX: 2, scaleY: 3, rotation: 90, components: [
      { type: "rect", pivot: { x: 0, y: 0 }, width: 100, height: 20 },
      { type: "text", font: "ui.font.json", text: "Hi", align: "center", anchorY: 0.5 },
    ],
  }] }], [{ op: "textTransform", id: "label" }]);
  const positions = result.calls.map(call => call.split(":").slice(2).map(Number));
  assert.ok(Math.abs(positions[0][0]) < 1e-12 && Math.abs(positions[0][1] - 86) < 1e-12);
  assert.ok(Math.abs(positions[1][0]) < 1e-12 && Math.abs(positions[1][1] - 106) < 1e-12);
  assert.deepEqual(positions[0].slice(2), [16, 36, 90]);
});

test("glyphs inherit parent screen-space scale and rotation", () => {
  const result = run([{ id: "parent", x: 10, y: 20, scaleX: 2, scaleY: 3, rotation: 90,
    components: [{ type: "sprite", enabled: false }], children: [
    { id: "label", components: [{ type: "text", font: "ui.font.json", text: "Hi" }] },
  ] }],
  [{ op: "textTransform", id: "label" }]);
  assert.deepEqual(result.calls, ["textTransform:label#glyph0:10:20:16:36:90",
    "textTransform:label#glyph1:10:40:4:36:90"]);
});

test("text component snapshots restore content and reject invalid fields atomically", () => {
  const objects = [{ id: "label", components: [{ type: "text", font: "ui.font.json", text: "Hi" }] }];
  const saved = JSON.parse(run(objects, [{ op: "capture" }]).calls[0].slice("capture:".length));
  assert.equal(saved.nodes[0].components[0].fields.size, undefined);
  saved.nodes[0].components[0].fields.text = "i";
  const restored = run(objects, [{ op: "apply", value: saved }, { op: "textDraw", id: "label" }]);
  assert.deepEqual(restored.calls, ["textDraw:label#glyph0:0:0:2:12:ui.font.png:0.5:0:0.75:0.5"]);
  saved.nodes[0].components[0].fields.size = 0;
  const failed = run(objects, [{ op: "tryApply", value: saved }, { op: "textDraw", id: "label" }]);
  assert.match(failed.calls[0], /^applyError:/);
  assert.equal(failed.calls.length, 3);
  assert.throws(() => run(objects, [{ op: "set", id: "label", fields: { text: 10 } }]), /text must be a string/);
});

test("invalid text components and malformed font documents fail predictably", () => {
  assert.throws(() => run([{ id: "bad", components: [{ type: "text", size: 0 }] }], []));
  assert.throws(() => run([{ id: "bad", components: [{ type: "text", align: "middle" }] }], []));
  assert.throws(() => run([{ id: "bad", components: [{ type: "text", font: "bad.json", text: "H" }] }],
    [{ op: "textDraw", id: "bad" }], { "bad.json": "{ broken" }), /not valid JSON/);
});

const systemFont = process.platform === "win32" ? "C:\\Windows\\Fonts\\arial.ttf" : "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
test("real cooked font metadata and atlas are embedded and usable", { skip: !existsSync(systemFont) }, () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-font-cook-"));
  try {
    writeFileSync(path.join(dir, `${path.basename(dir)}.mfproj`), "{}");
    copyFileSync(systemFont, path.join(dir, "face.ttf"));
    writeFileSync(path.join(dir, "face.ttf.import.json"), JSON.stringify({
      importer: "font", source: "face.ttf", size: 16, characters: "Hi ",
    }));
    const output = path.join(dir, "embedded.json");
    execFileSync("python", [path.join(tools, "embed_resources.py"), "--platform", "json", "--project-dir", dir, "--output", output]);
    const embedded = JSON.parse(readFileSync(output, "utf8")).files;
    assert.ok(embedded["imported/face.ttf.json"]);
    assert.ok(embedded["imported/face.ttf.png"]);
    const cooked = JSON.parse(readFileSync(path.join(dir, "imported", "face.ttf.json"), "utf8"));
    const result = run([{ id: "label", components: [{ type: "text", font: "face.ttf", text: "Hi" }] }],
      [{ op: "textDraw", id: "label" }], { "imported/face.ttf.json": cooked });
    assert.equal(result.calls.length, 2);
    assert.match(result.calls[0], /:imported\/face\.ttf\.png:/);
    assert.ok(cooked.glyphs.H.advance > 0);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
