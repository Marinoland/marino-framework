import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import test from "node:test";

const here = path.dirname(fileURLToPath(import.meta.url));
const game = path.resolve(here, "..", "..", "..", "..", "apps", "neon-siege", "ui");

test("the real Neon Siege scene loads, animates, pools shots, and emits particles", () => {
  const dir = mkdtempSync(path.join(os.tmpdir(), "marino-siege-"));
  const fixture = path.join(dir, "test.json");
  try {
    const files = {};
    for (const name of ["arena.scene", "pulse.clip.json", "shot.component", "enemy-shot.component"]) {
      files[`ui/${name}`] = JSON.parse(readFileSync(path.join(game, name), "utf8"));
    }
    writeFileSync(fixture, JSON.stringify({
      files, scene: "ui/arena.scene", deferClips: true,
      steps: [
        { op: "pool", path: "ui/shot.component", count: 2 },
        { op: "pool", path: "ui/enemy-shot.component", count: 2 },
        { op: "acquire", pool: "pool-1", x: 480, y: 270, z: 0 },
        { op: "set", id: "sparks", fields: { x: 480, y: 270 } },
        { op: "emit", id: "sparks", count: 3 },
        { op: "frame", dt: 0.04 },
      ],
    }));
    const output = execFileSync("dotnet", [path.join(here, "bin", "world-fixture.dll"), fixture],
      { encoding: "utf8" });
    const result = JSON.parse(output);
    assert.deepEqual(result.calls, ["pool:pool-1", "pool:pool-2", "acquire:node-1"]);
    assert.equal(result.nodes.find((node) => node.id === "node-1").x, 480);
    assert.equal(result.nodes.find((node) => node.id === "player-ring").parent, "player");
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
