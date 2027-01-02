import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.join(here, "world-fixture");
const font = {
  size: 16,
  lineHeight: 20,
  glyphs: {
    H: { advance: 10, width: 8, height: 12, u0: 0, v0: 0, u1: 0.5, v1: 0.5 },
    i: { advance: 4, width: 2, height: 12, u0: 0.5, v0: 0, u1: 0.75, v1: 0.5 },
  },
};

function run(objects, steps) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-android-hud-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: { "ui/test.scene": { objects } },
      scene: "ui/test.scene",
      fonts: { "ui.font.json": font },
      steps,
    }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    assert.deepEqual(
      actual.nodes.map(({ id, x, y, z, parent }) => ({ id, x, y, z, parent })),
      expected.nodes.map(({ id, x, y, z, parent }) => ({ id, x, y, z, parent })),
    );
    return { expected, actual };
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

const hud = {
  id: "hud",
  components: [{ type: "canvas", safe: true, size: { width: 200, height: 100 } }],
  children: [
    {
      id: "panel",
      components: [
        { type: "rect", anchorMin: { x: 0, y: 0 }, anchorMax: { x: 1, y: 1 } },
        { type: "sprite", width: 8, height: 8 },
      ],
    },
    {
      id: "button",
      components: [
        { type: "rect", pivot: { x: 0, y: 0 }, width: 100, height: 40 },
        { type: "button", click: { function: "pressed" } },
      ],
    },
    {
      id: "label",
      x: 20,
      y: 30,
      components: [{ type: "text", font: "ui.font.json", text: "Hi", size: 32, align: "left" }],
    },
  ],
};

test("a stretch child fills a 200 by 100 canvas and follows a top safe inset", () => {
  const { actual } = run([hud], [
    { op: "viewport", width: 400, height: 200 },
    { op: "layout", id: "panel" },
    { op: "safeInsets", top: 20 },
    { op: "layout", id: "panel" },
  ]);
  assert.deepEqual(actual.calls, [
    "layout:panel:0:0:200:100",
    "layout:panel:0:20:200:80",
  ]);
  const panel = actual.draw.find((item) => item.id === "panel");
  assert.equal(panel.x, 0);
  assert.equal(panel.y, 20);
  assert.equal(panel.width, 200);
  assert.equal(panel.height, 80);
  const button = actual.draw.find((item) => item.id === "button#widget-background");
  assert.equal(button.x, 0);
  assert.equal(button.y, 20);
  assert.equal(button.width, 100);
  assert.equal(button.height, 40);
});

test("a button click fires on pointer down and Hi glyphs match layoutText", () => {
  const { expected, actual } = run([hud], [
    { op: "viewport", width: 400, height: 200 },
    { op: "pointer", type: "down", x: 10, y: 10, pointerId: 1 },
    { op: "pointer", type: "up", x: 10, y: 10, pointerId: 1 },
  ]);
  assert.deepEqual(actual.calls, ["click:button:0"]);
  const glyphs = actual.draw.filter((item) => item.id.startsWith("label#glyph"));
  assert.deepEqual(glyphs.map((item) => [item.id, item.x, item.y, item.width, item.height]), [
    ["label#glyph0", 20, 30, 16, 24],
    ["label#glyph1", 40, 30, 4, 24],
  ]);
  assert.deepEqual(
    glyphs.map((item) => [item.image, item.u0, item.v0, item.u1, item.v1]),
    expected.draw
      .filter((item) => item.id.startsWith("label#glyph"))
      .map((item) => [item.image, item.u0, item.v0, item.u1, item.v1]),
  );
});
