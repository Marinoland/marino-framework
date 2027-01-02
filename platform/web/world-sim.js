/* Pure helpers for HUD layout, cameras, meshes, lights, fog, and sprite
 * batches. 2D physics lives in graphics-physics2d.js. Tilemaps, effects, and
 * motion live in their own modules. The world model calls these so the four
 * ports can follow the same numbers. */

export const SHAPE_NAMES = ["box", "sphere", "plane", "quad", "capsule", "cylinder"];
export const SHAPE_ERROR = "shape must be box, sphere, plane, quad, capsule, or cylinder.";
export const HISTORICAL_LIGHT = [0.4, 0.8, 0.5];

export function shapeMessage(value) {
  if (typeof value !== "string") return "shape must be a string.";
  if (!SHAPE_NAMES.includes(value)) return SHAPE_ERROR;
  return "";
}

export function orthoWidth(size, aspect) {
  return size * 2 * aspect;
}

export function layerBit(layer) {
  if (layer === 31) return 0x80000000;
  return 1 << layer;
}

export function layerVisible(mask, layer) {
  if (!Number.isInteger(layer) || layer < 0 || layer > 31) return false;
  return (mask & layerBit(layer)) !== 0;
}

export function pointAttenuation(distance, range) {
  const span = range > 0 ? range : 10;
  return 1 / (1 + (distance * distance) / (span * span));
}

export function spotCone(axisDot, angleDegrees) {
  const limit = Math.cos((angleDegrees * Math.PI) / 180);
  if (axisDot <= limit) return 0;
  if (axisDot >= 1) return 1;
  return (axisDot - limit) / (1 - limit);
}

export function normalize3(x, y, z) {
  const length = Math.hypot(x, y, z);
  if (length === 0) return { x: 0, y: 0, z: -1 };
  return { x: x / length, y: y / length, z: z / length };
}

export function historicalLightDirection() {
  return normalize3(HISTORICAL_LIGHT[0], HISTORICAL_LIGHT[1], HISTORICAL_LIGHT[2]);
}

/* A rotation of 0 leaves the node's +Z on world +Z. The shader shines along -Z. */
export function lightDirection(rotationX, rotationY, rotationZ) {
  const axis = rotateZAxis(rotationX || 0, rotationY || 0, rotationZ || 0);
  return { x: -axis.x, y: -axis.y, z: -axis.z };
}

function radians(degrees) {
  return (degrees * Math.PI) / 180;
}

function rotateZAxis(rotationX, rotationY, rotationZ) {
  let x = 0;
  let y = 0;
  let z = 1;
  const rx = radians(rotationX);
  const ry = radians(rotationY);
  const rz = radians(rotationZ);
  let cos = Math.cos(rx);
  let sin = Math.sin(rx);
  let ny = y * cos - z * sin;
  let nz = y * sin + z * cos;
  y = ny;
  z = nz;
  cos = Math.cos(ry);
  sin = Math.sin(ry);
  let nx = x * cos + z * sin;
  nz = -x * sin + z * cos;
  x = nx;
  z = nz;
  cos = Math.cos(rz);
  sin = Math.sin(rz);
  nx = x * cos - y * sin;
  ny = x * sin + y * cos;
  return { x: nx, y: ny, z };
}

export function fogFactor(distance, fog) {
  if (fog === null || fog === undefined) return 0;
  if (fog.mode === "exp") {
    const density = fog.density || 0;
    return 1 - Math.exp(-density * distance);
  }
  const start = fog.start;
  const end = fog.end;
  if (end === start) return distance >= end ? 1 : 0;
  const t = (distance - start) / (end - start);
  if (t < 0) return 0;
  if (t > 1) return 1;
  return t;
}

export function planShadowPasses(lights, quality) {
  const enabled = quality === undefined || quality.shadows !== false;
  const passes = [];
  if (enabled) {
    const light = (lights || []).find((item) => item.kind === "directional" && item.shadow === true);
    if (light !== undefined) {
      passes.push({ pass: "depth", size: 1024, bias: 0.005, clamp: 50 });
    }
  }
  passes.push(passes.length > 0 ? { pass: "color", samples: true } : { pass: "color" });
  return passes;
}

export function sortMeshDraws(draws, camera) {
  const origin = camera || { x: 0, y: 0, z: 0 };
  const opaque = [];
  const alpha = [];
  draws.forEach((draw, index) => {
    const record = { draw, index };
    if (draw.blend === "alpha" && !(draw.cutoff > 0)) alpha.push(record);
    else opaque.push(record);
  });
  alpha.sort((left, right) => {
    const leftDistance = meshDistance(left.draw, origin);
    const rightDistance = meshDistance(right.draw, origin);
    if (Math.abs(leftDistance - rightDistance) <= 1e-9) return left.index - right.index;
    return rightDistance - leftDistance;
  });
  return opaque.map((item) => item.draw).concat(alpha.map((item) => item.draw));
}

function meshDistance(draw, camera) {
  return Math.hypot((draw.x || 0) - camera.x, (draw.y || 0) - camera.y, (draw.z || 0) - camera.z);
}

export function spriteBatches(records) {
  const batches = [];
  for (const record of records) {
    const sliced = record.sliced === true;
    const key = [record.image || "", record.filter || "", record.wrap || "", record.shader || "sprite"].join("\0");
    const last = batches[batches.length - 1];
    if (last && !last.sliced && !sliced && last.key === key) last.count += 1;
    else batches.push({ key, count: 1, sliced });
  }
  return batches;
}

function pushVertex(mesh, x, y, z, nx, ny, nz, u, v) {
  mesh.positions.push(x, y, z);
  mesh.normals.push(nx, ny, nz);
  mesh.uvs.push(u, v);
}

function boundsOf(positions) {
  let minX = Infinity;
  let minY = Infinity;
  let minZ = Infinity;
  let maxX = -Infinity;
  let maxY = -Infinity;
  let maxZ = -Infinity;
  for (let index = 0; index < positions.length; index += 3) {
    const x = positions[index];
    const y = positions[index + 1];
    const z = positions[index + 2];
    if (x < minX) minX = x;
    if (y < minY) minY = y;
    if (z < minZ) minZ = z;
    if (x > maxX) maxX = x;
    if (y > maxY) maxY = y;
    if (z > maxZ) maxZ = z;
  }
  return {
    min: { x: minX, y: minY, z: minZ },
    max: { x: maxX, y: maxY, z: maxZ },
  };
}

function addQuad(mesh, corners, normal) {
  const start = mesh.positions.length / 3;
  for (let index = 0; index < 4; index += 1) {
    const corner = corners[index];
    pushVertex(mesh, corner[0], corner[1], corner[2], normal[0], normal[1], normal[2], corner[3], corner[4]);
  }
  mesh.indices.push(start, start + 1, start + 2, start, start + 2, start + 3);
}

export function primitiveMesh(shape) {
  const message = shapeMessage(shape);
  if (message !== "") throw new Error(message);
  const mesh = { shape, positions: [], normals: [], uvs: [], indices: [] };
  if (shape === "plane" || shape === "quad") {
    addQuad(mesh, [
      [-0.5, 0, -0.5, 0, 0],
      [0.5, 0, -0.5, 1, 0],
      [0.5, 0, 0.5, 1, 1],
      [-0.5, 0, 0.5, 0, 1],
    ], [0, 1, 0]);
  } else if (shape === "box") {
    const faces = [
      { n: [0, 0, 1], p: [[-0.5, -0.5, 0.5], [0.5, -0.5, 0.5], [0.5, 0.5, 0.5], [-0.5, 0.5, 0.5]] },
      { n: [0, 0, -1], p: [[0.5, -0.5, -0.5], [-0.5, -0.5, -0.5], [-0.5, 0.5, -0.5], [0.5, 0.5, -0.5]] },
      { n: [1, 0, 0], p: [[0.5, -0.5, 0.5], [0.5, -0.5, -0.5], [0.5, 0.5, -0.5], [0.5, 0.5, 0.5]] },
      { n: [-1, 0, 0], p: [[-0.5, -0.5, -0.5], [-0.5, -0.5, 0.5], [-0.5, 0.5, 0.5], [-0.5, 0.5, -0.5]] },
      { n: [0, 1, 0], p: [[-0.5, 0.5, 0.5], [0.5, 0.5, 0.5], [0.5, 0.5, -0.5], [-0.5, 0.5, -0.5]] },
      { n: [0, -1, 0], p: [[-0.5, -0.5, -0.5], [0.5, -0.5, -0.5], [0.5, -0.5, 0.5], [-0.5, -0.5, 0.5]] },
    ];
    for (const face of faces) {
      addQuad(mesh, face.p.map((corner, index) => corner.concat(index === 0 || index === 3 ? 0 : 1, index < 2 ? 0 : 1)), face.n);
    }
  } else if (shape === "sphere" || shape === "capsule" || shape === "cylinder") {
    buildRound(mesh, shape);
  }
  mesh.bounds = boundsOf(mesh.positions);
  return mesh;
}

function buildRound(mesh, shape) {
  const segments = 12;
  const rings = shape === "cylinder" ? 1 : 6;
  const radius = 0.5;
  const cap = shape === "capsule" ? 0.5 : 0;
  const half = shape === "capsule" ? 0.5 : shape === "cylinder" ? 0.5 : 0;
  const rows = [];
  for (let ring = 0; ring <= rings; ring += 1) {
    const v = ring / rings;
    const row = [];
    for (let step = 0; step <= segments; step += 1) {
      const u = step / segments;
      const theta = u * Math.PI * 2;
      let x;
      let y;
      let z;
      let nx;
      let ny;
      let nz;
      if (shape === "cylinder") {
        x = Math.cos(theta) * radius;
        z = Math.sin(theta) * radius;
        y = ring === 0 ? -half : half;
        nx = Math.cos(theta);
        ny = 0;
        nz = Math.sin(theta);
      } else if (shape === "sphere") {
        const phi = v * Math.PI;
        nx = Math.sin(phi) * Math.cos(theta);
        ny = Math.cos(phi);
        nz = Math.sin(phi) * Math.sin(theta);
        x = nx * radius;
        y = ny * radius;
        z = nz * radius;
      } else {
        const phi = v * Math.PI;
        const localY = Math.cos(phi);
        const belt = Math.sin(phi);
        nx = belt * Math.cos(theta);
        ny = localY;
        nz = belt * Math.sin(theta);
        y = localY * radius + (localY >= 0 ? half : -half);
        x = nx * radius;
        z = nz * radius;
      }
      row.push(mesh.positions.length / 3);
      pushVertex(mesh, x, y, z, nx, ny, nz, u, v);
    }
    rows.push(row);
  }
  for (let ring = 0; ring < rows.length - 1; ring += 1) {
    for (let step = 0; step < segments; step += 1) {
      const a = rows[ring][step];
      const b = rows[ring][step + 1];
      const c = rows[ring + 1][step + 1];
      const d = rows[ring + 1][step];
      mesh.indices.push(a, b, c, a, c, d);
    }
  }
  if (shape === "cylinder") {
    addQuad(mesh, [
      [-radius, half, -radius, 0, 0],
      [radius, half, -radius, 1, 0],
      [radius, half, radius, 1, 1],
      [-radius, half, radius, 0, 1],
    ], [0, 1, 0]);
    addQuad(mesh, [
      [-radius, -half, radius, 0, 0],
      [radius, -half, radius, 1, 0],
      [radius, -half, -radius, 1, 1],
      [-radius, -half, -radius, 0, 1],
    ], [0, -1, 0]);
  }
  void cap;
}

export function encodeMesh(positions, normals, uvs, indices) {
  const count = positions.length / 3;
  const flagged = normals !== null && normals !== undefined && normals.length === positions.length;
  const floats = count * (3 + (flagged ? 3 : 0) + 2);
  const bytes = new ArrayBuffer(24 + floats * 4 + indices.length * 2);
  const view = new DataView(bytes);
  view.setUint8(0, 77);
  view.setUint8(1, 77);
  view.setUint8(2, 83);
  view.setUint8(3, 72);
  view.setUint32(4, 1, true);
  view.setUint32(8, count, true);
  view.setUint32(12, indices.length, true);
  view.setUint32(16, flagged ? 1 : 0, true);
  let offset = 24;
  for (let index = 0; index < count; index += 1) {
    view.setFloat32(offset, positions[index * 3], true);
    view.setFloat32(offset + 4, positions[index * 3 + 1], true);
    view.setFloat32(offset + 8, positions[index * 3 + 2], true);
    offset += 12;
    if (flagged) {
      view.setFloat32(offset, normals[index * 3], true);
      view.setFloat32(offset + 4, normals[index * 3 + 1], true);
      view.setFloat32(offset + 8, normals[index * 3 + 2], true);
      offset += 12;
    }
    const u = uvs ? uvs[index * 2] : 0;
    const v = uvs ? uvs[index * 2 + 1] : 0;
    view.setFloat32(offset, u, true);
    view.setFloat32(offset + 4, v, true);
    offset += 8;
  }
  for (let index = 0; index < indices.length; index += 1) {
    view.setUint16(offset, indices[index], true);
    offset += 2;
  }
  return new Uint8Array(bytes);
}

export function layoutRect(parent, rect) {
  const min = rect.anchorMin || { x: 0, y: 0 };
  const max = rect.anchorMax || { x: 0, y: 0 };
  const pivot = rect.pivot || { x: 0.5, y: 0.5 };
  const left = rect.left || 0;
  const right = rect.right || 0;
  const top = rect.top || 0;
  const bottom = rect.bottom || 0;
  const yDown = parent.yDown !== false;
  if (min.x === max.x && min.y === max.y) {
    const width = rect.width;
    const height = rect.height;
    const anchorX = parent.x + min.x * parent.width;
    const anchorY = parent.y + (yDown ? min.y * parent.height : min.y * parent.height);
    const pivotX = anchorX + left;
    const pivotY = yDown ? anchorY - bottom : anchorY + bottom;
    return {
      x: pivotX - pivot.x * width,
      y: yDown ? pivotY - pivot.y * height : pivotY - (1 - pivot.y) * height,
      width,
      height,
    };
  }
  const x0 = parent.x + min.x * parent.width + left;
  const x1 = parent.x + max.x * parent.width - right;
  if (yDown) {
    const y0 = parent.y + min.y * parent.height + top;
    const y1 = parent.y + max.y * parent.height - bottom;
    return { x: x0, y: y0, width: x1 - x0, height: y1 - y0 };
  }
  const y0 = parent.y + min.y * parent.height + bottom;
  const y1 = parent.y + max.y * parent.height - top;
  return { x: x0, y: y0, width: x1 - x0, height: y1 - y0 };
}

export function insetCanvas(rect, insets, mode, safe) {
  if (!safe || mode === "world") return { ...rect };
  const pad = insets || { left: 0, top: 0, right: 0, bottom: 0 };
  return {
    x: rect.x + (pad.left || 0),
    y: rect.y + (pad.top || 0),
    width: rect.width - (pad.left || 0) - (pad.right || 0),
    height: rect.height - (pad.top || 0) - (pad.bottom || 0),
  };
}


function materialKey(draw) {
  if (typeof draw.material === "string") return draw.material;
  if (draw.material && typeof draw.material === "object") {
    return [draw.material.shader || "", draw.material.albedo || "", draw.material.blend || "", draw.material.color || ""].join("\0");
  }
  return "";
}

export function groupMeshCalls(draws) {
  const calls = [];
  for (const draw of draws) {
    const transparent = draw.blend === "alpha" && !(draw.cutoff > 0);
    const shared = transparent !== true && draw.skinned !== true;
    const key = shared ? [draw.mesh || draw.shape || "", materialKey(draw)].join("\0") : "";
    const instance = {
      x: draw.x || 0,
      y: draw.y || 0,
      z: draw.z || 0,
      rotationX: draw.rotationX || 0,
      rotationY: draw.rotationY || 0,
      rotationZ: draw.rotationZ || 0,
      width: draw.width,
      height: draw.height,
      depth: draw.depth,
      color: draw.color || "#ffffff",
    };
    const last = calls[calls.length - 1];
    if (shared && last && last.key === key) last.instances.push(instance);
    else {
      calls.push({
        key,
        mesh: draw.mesh || draw.shape || "",
        material: materialKey(draw),
        blend: transparent ? "alpha" : "opaque",
        instances: [instance],
      });
    }
  }
  return calls;
}

export function graphicsScene(project, control) {
  const chosen = control && typeof control.scene === "string" ? control.scene.trim() : "";
  if (chosen !== "") return chosen;
  const player = project && typeof project === "object" ? project.player : null;
  if (player && typeof player.scene === "string" && player.scene.trim() !== "") return player.scene;
  return "";
}

export function logLine(message) {
  return String(message === undefined || message === null ? "" : message).replace(/\r?\n/g, " ");
}

export function collectLights(nodes) {
  const lights = [];
  let dropped = false;
  for (const node of nodes) {
    if (node.type !== "light" || node.enabled === false) continue;
    if (lights.length >= 4) {
      dropped = true;
      continue;
    }
    lights.push(node);
  }
  return { lights, dropped };
}
