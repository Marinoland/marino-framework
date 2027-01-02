import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, "..", "..", "web", "world-fixture.js");
const native = path.resolve(here, "..", "build", "world-fixture");

test("two-bone IK matches Web for rotated scaled parents and point targets", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-ik-"));
  const fixture = path.join(dir, "test.json");
  try {
    writeFileSync(fixture, JSON.stringify({
      files: {
        "test.scene": {
          objects: [
            {
              id: "rig",
              x: 10,
              y: 5,
              rotation: 90,
              scaleX: 2,
              scaleY: 0.5,
              components: [
                { type: "ik2", upper: "upper", lower: "lower", end: "end", target: "goal" },
              ],
              children: [
                {
                  id: "upper",
                  components: [],
                  children: [{
                    id: "lower",
                    x: 1,
                    components: [],
                    children: [{ id: "end", x: 1, components: [] }],
                  }],
                },
              ],
            },
            { id: "goal", x: 11, y: 6, components: [] },
            {
              id: "point-rig",
              components: [
                { type: "ik2", upper: "p-upper", lower: "p-lower", end: "p-end", target: { x: 0.5, y: 0.9, z: 0 } },
              ],
              children: [
                {
                  id: "p-upper",
                  components: [],
                  children: [{
                    id: "p-lower",
                    x: 1,
                    components: [],
                    children: [{ id: "p-end", x: 1, components: [] }],
                  }],
                },
              ],
            },
            {
              id: "broken",
              components: [
                { type: "ik2", upper: "missing", lower: "b-lower", end: "b-end", target: { x: 0, y: 1, z: 0 } },
              ],
              children: [{
                id: "b-lower",
                x: 1,
                components: [],
                children: [{ id: "b-end", x: 1, components: [] }],
              }],
            },
          ],
        },
      },
      scene: "test.scene",
      steps: [{ op: "frame", dt: 0.016 }],
    }));
    const actual = JSON.parse(execFileSync(native, [fixture], { encoding: "utf8" }));
    const expected = JSON.parse(execFileSync(process.execPath, [web, fixture], { encoding: "utf8" }));
    assert.deepEqual(actual.calls, expected.calls);
    const actualNodes = new Map(actual.nodes.map((node) => [node.id, node]));
    const expectedNodes = new Map(expected.nodes.map((node) => [node.id, node]));
    assert.deepEqual([...actualNodes.keys()], [...expectedNodes.keys()]);
    for (const [id, node] of actualNodes) {
      const want = expectedNodes.get(id);
      for (const axis of ["x", "y", "z"]) {
        assert.ok(Math.abs((node[axis] ?? 0) - (want[axis] ?? 0)) < 1e-9, `${id}.${axis}`);
      }
    }
    const rigLower = actualNodes.get("lower");
    const rigEnd = actualNodes.get("end");
    assert.notDeepEqual([rigLower.x, rigLower.y, rigEnd.x, rigEnd.y], [1, 0, 1, 0]);
    assert.deepEqual([actualNodes.get("b-lower").x, actualNodes.get("b-lower").y], [1, 0]);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
