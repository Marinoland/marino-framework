/* Pure helpers for audio-adjacent world work, 2D physics, HUD layout,
 * cameras, meshes, lights, fog, and sprite batches. The world model calls
 * these so the four ports can follow the same numbers. */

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
  passes.push({ pass: "color" });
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

export function decodeMesh(bytes, path) {
  const label = path || "";
  if (!(bytes instanceof Uint8Array) || bytes.length < 24) {
    throw new Error(`Mesh '${label}' is not a Marino mesh.`);
  }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const magic = String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]);
  const version = view.getUint32(4, true);
  if (magic !== "MMSH" || version !== 1) throw new Error(`Mesh '${label}' is not a Marino mesh.`);
  const vertices = view.getUint32(8, true);
  const indexCount = view.getUint32(12, true);
  const flags = view.getUint32(16, true);
  const normals = (flags & 1) !== 0;
  const stride = (3 + (normals ? 3 : 0) + 2) * 4;
  const needed = 24 + vertices * stride + indexCount * 2;
  if (bytes.length < needed) throw new Error(`Mesh '${label}' is not a Marino mesh.`);
  const positions = [];
  let offset = 24;
  for (let index = 0; index < vertices; index += 1) {
    positions.push(view.getFloat32(offset, true), view.getFloat32(offset + 4, true), view.getFloat32(offset + 8, true));
    offset += 12;
    if (normals) offset += 12;
    offset += 8;
  }
  const indices = [];
  for (let index = 0; index < indexCount; index += 1) {
    indices.push(view.getUint16(offset, true));
    offset += 2;
  }
  return { vertices, indices, positions };
}

export function loadMaterial(document) {
  if (document === null || typeof document !== "object" || Array.isArray(document)) {
    throw new Error("a material must be an object.");
  }
  if (document.shader !== "lit" && document.shader !== "unlit") {
    throw new Error("shader must be lit or unlit.");
  }
  const blend = document.blend === undefined ? "opaque" : document.blend;
  if (blend !== "opaque" && blend !== "alpha") throw new Error('blend must be "opaque" or "alpha".');
  const cutoff = document.cutoff === undefined ? 0 : document.cutoff;
  if (typeof cutoff !== "number" || !Number.isFinite(cutoff) || cutoff < 0 || cutoff > 1) {
    throw new Error("cutoff must be from 0 through 1.");
  }
  return {
    shader: document.shader,
    color: typeof document.color === "string" ? document.color : "#ffffff",
    albedo: typeof document.albedo === "string" ? document.albedo : "",
    cutoff,
    blend,
  };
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

export function parallaxShift(previous, current, factor) {
  if (previous === null || previous === undefined) {
    return { x: 0, y: 0, z: 0 };
  }
  return {
    x: (current.x - previous.x) * (1 - factor.x),
    y: (current.y - previous.y) * (1 - factor.y),
    z: (current.z - previous.z) * (1 - factor.z),
  };
}

function invMassOf(body) {
  if (body.motion !== "dynamic") return 0;
  return body.mass > 0 ? 1 / body.mass : 0;
}

function inertiaOf(body) {
  if (body.motion !== "dynamic" || body.freezeRotation) return 0;
  if (body.shape === "circle") return body.mass * body.radius * body.radius * 0.5;
  const w = body.width;
  const h = body.height;
  return body.mass * (w * w + h * h) / 12;
}

function layersCollide(matrix, left, right) {
  if (matrix === null || matrix === undefined) return true;
  const rowA = matrix[left] || "";
  const rowB = matrix[right] || "";
  return rowA[right] === "1" && rowB[left] === "1";
}

function circleCircle(a, b) {
  const dx = b.x - a.x;
  const dy = b.y - a.y;
  const distance = Math.hypot(dx, dy);
  const limit = a.radius + b.radius;
  if (distance >= limit) return null;
  if (distance < 1e-8) {
    return { nx: 1, ny: 0, overlap: limit, px: a.x + a.radius, py: a.y };
  }
  const nx = dx / distance;
  const ny = dy / distance;
  return { nx, ny, overlap: limit - distance, px: a.x + nx * a.radius, py: a.y + ny * a.radius };
}

function boxExtents(body) {
  return { hw: body.width / 2, hh: body.height / 2 };
}

function circleBox(circle, box) {
  const ext = boxExtents(box);
  const minX = box.x - ext.hw;
  const maxX = box.x + ext.hw;
  const minY = box.y - ext.hh;
  const maxY = box.y + ext.hh;
  const px = Math.max(minX, Math.min(circle.x, maxX));
  const py = Math.max(minY, Math.min(circle.y, maxY));
  let dx = circle.x - px;
  let dy = circle.y - py;
  const inside = circle.x > minX && circle.x < maxX && circle.y > minY && circle.y < maxY;
  if (!inside) {
    const distance = Math.hypot(dx, dy);
    if (distance >= circle.radius) return null;
    if (distance < 1e-8) return { nx: 0, ny: 1, overlap: circle.radius, px, py };
    const nx = dx / distance;
    const ny = dy / distance;
    return { nx, ny, overlap: circle.radius - distance, px, py };
  }
  const left = circle.x - minX;
  const right = maxX - circle.x;
  const bottom = circle.y - minY;
  const top = maxY - circle.y;
  const min = Math.min(left, right, bottom, top);
  if (min === left) return { nx: -1, ny: 0, overlap: circle.radius + left, px: minX, py: circle.y };
  if (min === right) return { nx: 1, ny: 0, overlap: circle.radius + right, px: maxX, py: circle.y };
  if (min === bottom) return { nx: 0, ny: -1, overlap: circle.radius + bottom, px: circle.x, py: minY };
  return { nx: 0, ny: 1, overlap: circle.radius + top, px: circle.x, py: maxY };
}

function boxBox(a, b) {
  const ae = boxExtents(a);
  const be = boxExtents(b);
  const dx = b.x - a.x;
  const dy = b.y - a.y;
  const ox = ae.hw + be.hw - Math.abs(dx);
  const oy = ae.hh + be.hh - Math.abs(dy);
  if (ox <= 0 || oy <= 0) return null;
  let nx = 0;
  let ny = 0;
  let overlap = 0;
  if (ox < oy) {
    overlap = ox;
    nx = dx >= 0 ? 1 : -1;
  } else {
    overlap = oy;
    ny = dy >= 0 ? 1 : -1;
  }
  const minX = Math.max(a.x - ae.hw, b.x - be.hw);
  const maxX = Math.min(a.x + ae.hw, b.x + be.hw);
  const minY = Math.max(a.y - ae.hh, b.y - be.hh);
  const maxY = Math.min(a.y + ae.hh, b.y + be.hh);
  return { nx, ny, overlap, px: (minX + maxX) / 2, py: (minY + maxY) / 2 };
}

function contactOf(a, b) {
  if (a.shape === "circle" && b.shape === "circle") return circleCircle(a, b);
  if (a.shape === "circle" && b.shape === "box") {
    const hit = circleBox(a, b);
    if (hit === null) return null;
    return { nx: -hit.nx, ny: -hit.ny, overlap: hit.overlap, px: hit.px, py: hit.py };
  }
  if (a.shape === "box" && b.shape === "circle") return circleBox(b, a);
  if (a.shape === "box" && b.shape === "box") return boxBox(a, b);
  return null;
}

function pairContacts(bodies, matrix) {
  const found = [];
  const ordered = bodies.slice().sort((left, right) => (left.id < right.id ? -1 : left.id > right.id ? 1 : 0));
  for (let left = 0; left < ordered.length; left += 1) {
    for (let right = left + 1; right < ordered.length; right += 1) {
      const a = ordered[left];
      const b = ordered[right];
      if (!layersCollide(matrix, a.layer, b.layer)) continue;
      if (a.motion !== "dynamic" && b.motion !== "dynamic" && !a.trigger && !b.trigger) continue;
      const hit = contactOf(a, b);
      if (hit === null) continue;
      found.push({
        a, b, nx: hit.nx, ny: hit.ny, overlap: hit.overlap, px: hit.px, py: hit.py,
        trigger: a.trigger === true || b.trigger === true,
        friction: (a.friction + b.friction) / 2,
        bounce: Math.max(a.bounce, b.bounce),
      });
    }
  }
  return found;
}

function bodyById(bodies, id) {
  return bodies.find((body) => body.id === id);
}

function correctDistance(bodies, joint) {
  const a = bodyById(bodies, joint.id);
  const b = bodyById(bodies, joint.other);
  if (a === undefined || b === undefined) return;
  const dx = b.x - a.x;
  const dy = b.y - a.y;
  const distance = Math.hypot(dx, dy);
  if (!(distance > 1e-8)) return;
  let error = 0;
  if (distance > joint.max) error = distance - joint.max;
  else if (distance < joint.min) error = distance - joint.min;
  if (Math.abs(error) <= 1e-8) return;
  const nx = dx / distance;
  const ny = dy / distance;
  const invA = invMassOf(a);
  const invB = invMassOf(b);
  const total = invA + invB;
  if (total === 0) return;
  const share = error / total;
  a.x += nx * share * invA;
  a.y += ny * share * invA;
  b.x -= nx * share * invB;
  b.y -= ny * share * invB;
}

function correctHinge(bodies, joint) {
  const a = bodyById(bodies, joint.id);
  const b = bodyById(bodies, joint.other);
  if (a === undefined || b === undefined) return;
  const angle = (a.rotation || 0) * Math.PI / 180;
  const ax = a.x + joint.anchorX * Math.cos(angle) - joint.anchorY * Math.sin(angle);
  const ay = a.y + joint.anchorX * Math.sin(angle) + joint.anchorY * Math.cos(angle);
  const dx = b.x - ax;
  const dy = b.y - ay;
  const invA = invMassOf(a);
  const invB = invMassOf(b);
  const total = invA + invB;
  if (total === 0) return;
  a.x += dx * (invA / total);
  a.y += dy * (invA / total);
  b.x -= dx * (invB / total);
  b.y -= dy * (invB / total);
  if (joint.lower === undefined || joint.upper === undefined) return;
  let relative = (b.rotation || 0) - (a.rotation || 0);
  while (relative > 180) relative -= 360;
  while (relative < -180) relative += 360;
  let fix = 0;
  if (relative < joint.lower) fix = joint.lower - relative;
  else if (relative > joint.upper) fix = joint.upper - relative;
  if (fix === 0) return;
  const inertiaA = inertiaOf(a);
  const inertiaB = inertiaOf(b);
  const invInertia = (inertiaA > 0 ? 1 / inertiaA : 0) + (inertiaB > 0 ? 1 / inertiaB : 0);
  if (!(invInertia > 0)) return;
  const share = (fix * Math.PI / 180) / invInertia;
  if (inertiaA > 0) a.rotation -= (share / inertiaA) * 180 / Math.PI;
  if (inertiaB > 0) b.rotation += (share / inertiaB) * 180 / Math.PI;
}

function correctJointPositions(bodies, joints) {
  if (!Array.isArray(joints)) return;
  for (const joint of joints) {
    if (joint.kind === "distance") correctDistance(bodies, joint);
    else correctHinge(bodies, joint);
  }
}

function correctPositions(bodies, matrix, joints) {
  for (let iteration = 0; iteration < 3; iteration += 1) {
    const contacts = pairContacts(bodies, matrix);
    for (const contact of contacts) {
      if (contact.trigger || contact.overlap <= 0) continue;
      const invA = invMassOf(contact.a);
      const invB = invMassOf(contact.b);
      const total = invA + invB;
      if (total === 0) continue;
      const share = contact.overlap / total;
      contact.a.x -= contact.nx * share * invA;
      contact.a.y -= contact.ny * share * invA;
      contact.b.x += contact.nx * share * invB;
      contact.b.y += contact.ny * share * invB;
    }
    correctJointPositions(bodies, joints);
  }
}

function velocityAt(body, px, py) {
  const rx = px - body.x;
  const ry = py - body.y;
  return { x: body.vx - body.av * ry, y: body.vy + body.av * rx };
}

function applyImpulse(body, jx, jy, px, py) {
  const inv = invMassOf(body);
  if (inv === 0) return;
  body.vx += jx * inv;
  body.vy += jy * inv;
  const inertia = inertiaOf(body);
  if (!(inertia > 0)) return;
  const rx = px - body.x;
  const ry = py - body.y;
  body.av += (rx * jy - ry * jx) / inertia;
}

function dampJointVelocity(bodies, joint) {
  if (joint.kind !== "distance") return;
  const a = bodyById(bodies, joint.id);
  const b = bodyById(bodies, joint.other);
  if (a === undefined || b === undefined) return;
  const dx = b.x - a.x;
  const dy = b.y - a.y;
  const distance = Math.hypot(dx, dy);
  if (!(distance > 1e-8)) return;
  const nx = dx / distance;
  const ny = dy / distance;
  const closing = (b.vx - a.vx) * nx + (b.vy - a.vy) * ny;
  const stretched = distance > joint.max - 1e-4 && closing > 0;
  const crushed = distance < joint.min + 1e-4 && closing < 0;
  if (!stretched && !crushed) return;
  const invA = invMassOf(a);
  const invB = invMassOf(b);
  const total = invA + invB;
  if (total === 0) return;
  const impulse = closing / total;
  a.vx += nx * impulse * invA;
  a.vy += ny * impulse * invA;
  b.vx -= nx * impulse * invB;
  b.vy -= ny * impulse * invB;
}

function resolveVelocities(bodies, matrix, joints) {
  for (let iteration = 0; iteration < 8; iteration += 1) {
    const contacts = pairContacts(bodies, matrix);
    for (const contact of contacts) {
      if (contact.trigger) continue;
      const va = velocityAt(contact.a, contact.px, contact.py);
      const vb = velocityAt(contact.b, contact.px, contact.py);
      const rvx = vb.x - va.x;
      const rvy = vb.y - va.y;
      const closing = -(rvx * contact.nx + rvy * contact.ny);
      if (closing <= 0) continue;
      const bounce = closing > 1 ? contact.bounce : 0;
      const invA = invMassOf(contact.a);
      const invB = invMassOf(contact.b);
      const inertiaA = inertiaOf(contact.a);
      const inertiaB = inertiaOf(contact.b);
      const rax = contact.px - contact.a.x;
      const ray = contact.py - contact.a.y;
      const rbx = contact.px - contact.b.x;
      const rby = contact.py - contact.b.y;
      const crossA = rax * contact.ny - ray * contact.nx;
      const crossB = rbx * contact.ny - rby * contact.nx;
      const angular = (inertiaA > 0 ? (crossA * crossA) / inertiaA : 0) +
        (inertiaB > 0 ? (crossB * crossB) / inertiaB : 0);
      const denom = invA + invB + angular;
      if (!(denom > 0)) continue;
      const desired = bounce * closing;
      const impulse = (desired + closing) / denom;
      const jx = contact.nx * impulse;
      const jy = contact.ny * impulse;
      applyImpulse(contact.a, -jx, -jy, contact.px, contact.py);
      applyImpulse(contact.b, jx, jy, contact.px, contact.py);
      const tangentX = rvx - contact.nx * (rvx * contact.nx + rvy * contact.ny);
      const tangentY = rvy - contact.ny * (rvx * contact.nx + rvy * contact.ny);
      const tangent = Math.hypot(tangentX, tangentY);
      if (tangent > 1e-8) {
        const friction = Math.min(tangent / denom, contact.friction * impulse);
        const fx = (-tangentX / tangent) * friction;
        const fy = (-tangentY / tangent) * friction;
        applyImpulse(contact.a, -fx, -fy, contact.px, contact.py);
        applyImpulse(contact.b, fx, fy, contact.px, contact.py);
      }
    }
    if (Array.isArray(joints)) {
      for (const joint of joints) dampJointVelocity(bodies, joint);
    }
  }
}

function sweepCircle(body, dx, dy, obstacles) {
  const length = Math.hypot(dx, dy);
  if (!(length > 0)) return;
  let dirX = dx / length;
  let dirY = dy / length;
  let x = body.x;
  let y = body.y;
  let remain = length;
  let best = null;
  for (const obstacle of obstacles) {
    if (obstacle.motion === "dynamic" || obstacle.trigger) continue;
    const hit = sweepOne(x, y, dirX, dirY, body.radius, obstacle);
    if (hit !== null && hit.distance <= remain && (best === null || hit.distance < best.distance)) best = hit;
  }
  if (best === null) {
    body.x = x + dx;
    body.y = y + dy;
    return;
  }
  const travel = Math.max(0, best.distance - 1e-4);
  x += dirX * travel;
  y += dirY * travel;
  remain -= travel;
  const dot = dirX * best.nx + dirY * best.ny;
  let tx = dirX - best.nx * dot;
  let ty = dirY - best.ny * dot;
  const tangent = Math.hypot(tx, ty);
  if (tangent > 1e-8) {
    tx /= tangent;
    ty /= tangent;
    x += tx * remain;
    y += ty * remain;
  }
  body.x = x;
  body.y = y;
  const into = body.vx * best.nx + body.vy * best.ny;
  if (into < 0) {
    body.vx -= into * best.nx;
    body.vy -= into * best.ny;
  }
}

function sweepOne(x, y, dirX, dirY, radius, obstacle) {
  if (obstacle.shape === "circle") {
    const fx = obstacle.x - x;
    const fy = obstacle.y - y;
    const limit = radius + obstacle.radius;
    const a = dirX * dirX + dirY * dirY;
    const b = -2 * (fx * dirX + fy * dirY);
    const c = fx * fx + fy * fy - limit * limit;
    const disc = b * b - 4 * a * c;
    if (disc < 0 || a === 0) return null;
    const root = Math.sqrt(disc);
    const t0 = (-b - root) / (2 * a);
    const t1 = (-b + root) / (2 * a);
    const t = t0 >= 0 ? t0 : t1;
    if (!(t >= 0)) return null;
    const hx = x + dirX * t;
    const hy = y + dirY * t;
    const nx = (hx - obstacle.x) / limit;
    const ny = (hy - obstacle.y) / limit;
    return { distance: t, nx, ny };
  }
  const ext = boxExtents(obstacle);
  const minX = obstacle.x - ext.hw - radius;
  const maxX = obstacle.x + ext.hw + radius;
  const minY = obstacle.y - ext.hh - radius;
  const maxY = obstacle.y + ext.hh + radius;
  let tMin = 0;
  let tMax = Infinity;
  let nx = 0;
  let ny = 0;
  const slabs = [
    { origin: x, dir: dirX, min: minX, max: maxX, axis: "x" },
    { origin: y, dir: dirY, min: minY, max: maxY, axis: "y" },
  ];
  for (const slab of slabs) {
    if (Math.abs(slab.dir) < 1e-12) {
      if (slab.origin < slab.min || slab.origin > slab.max) return null;
      continue;
    }
    let t1 = (slab.min - slab.origin) / slab.dir;
    let t2 = (slab.max - slab.origin) / slab.dir;
    let enterNormal = slab.dir > 0 ? -1 : 1;
    if (t1 > t2) {
      const swap = t1;
      t1 = t2;
      t2 = swap;
      enterNormal = -enterNormal;
    }
    if (t1 > tMin) {
      tMin = t1;
      nx = slab.axis === "x" ? enterNormal : 0;
      ny = slab.axis === "y" ? enterNormal : 0;
    }
    if (t2 < tMax) tMax = t2;
    if (tMin > tMax) return null;
  }
  if (!(tMin >= 0) || !Number.isFinite(tMin)) return null;
  return { distance: tMin, nx, ny };
}

export function stepBodies(bodies, dt, gravity, matrix, joints) {
  const weight = gravity || { x: 0, y: 980 };
  for (const body of bodies) {
    if (body.motion !== "dynamic") continue;
    const mass = body.mass > 0 ? body.mass : 1;
    body.vx += (weight.x * body.gravityScale + body.fx / mass) * dt;
    body.vy += (weight.y * body.gravityScale + body.fy / mass) * dt;
    const inertia = inertiaOf(body);
    if (inertia > 0) body.av += (body.torque / inertia) * dt;
    const dx = body.vx * dt;
    const dy = body.vy * dt;
    body.fx = 0;
    body.fy = 0;
    body.torque = 0;
    if (body.shape === "circle" && Math.hypot(dx, dy) > body.radius) {
      sweepCircle(body, dx, dy, bodies);
    } else {
      body.x += dx;
      body.y += dy;
    }
    if (!body.freezeRotation) body.rotation += (body.av * dt * 180) / Math.PI;
  }
  resolveVelocities(bodies, matrix, joints);
  correctPositions(bodies, matrix, joints);
  return pairContacts(bodies, matrix).map((contact) => ({
    a: contact.a.id,
    b: contact.b.id,
    trigger: contact.trigger,
  }));
}

export function raycast2d(bodies, x, y, dx, dy, mask) {
  const length = Math.hypot(dx, dy);
  if (!(length > 0)) return null;
  const dirX = dx / length;
  const dirY = dy / length;
  let best = null;
  for (const body of bodies) {
    if (mask !== undefined && mask !== null && !layerVisible(mask, body.layer || 0)) continue;
    const hit = body.shape === "circle"
      ? rayCircle(x, y, dirX, dirY, body)
      : rayBox(x, y, dirX, dirY, body);
    if (hit === null) continue;
    if (best === null || hit.distance < best.distance) best = { ...hit, id: body.id };
  }
  return best;
}

function rayCircle(x, y, dirX, dirY, body) {
  const fx = body.x - x;
  const fy = body.y - y;
  const closest = fx * dirX + fy * dirY;
  const dist2 = fx * fx + fy * fy - closest * closest;
  const radius2 = body.radius * body.radius;
  if (dist2 > radius2) return null;
  const offset = Math.sqrt(radius2 - dist2);
  const t = closest - offset >= 0 ? closest - offset : closest + offset;
  if (!(t >= 0)) return null;
  const hx = x + dirX * t;
  const hy = y + dirY * t;
  const nx = (hx - body.x) / body.radius;
  const ny = (hy - body.y) / body.radius;
  return { x: hx, y: hy, nx, ny, distance: t };
}

function rayBox(x, y, dirX, dirY, body) {
  const ext = boxExtents(body);
  const hit = sweepOne(x, y, dirX, dirY, 0, {
    shape: "box",
    x: body.x,
    y: body.y,
    width: ext.hw * 2,
    height: ext.hh * 2,
  });
  if (hit === null) return null;
  return {
    x: x + dirX * hit.distance,
    y: y + dirY * hit.distance,
    nx: hit.nx,
    ny: hit.ny,
    distance: hit.distance,
  };
}

export function overlap2d(bodies, x, y, radius, mask) {
  const ids = [];
  for (const body of bodies) {
    if (mask !== undefined && mask !== null && !layerVisible(mask, body.layer || 0)) continue;
    const probe = { shape: "circle", x, y, radius, motion: "dynamic", id: "probe", layer: 0, trigger: true };
    if (contactOf(probe, body) !== null) ids.push(body.id);
  }
  ids.sort();
  return ids;
}

function solidSpan(solid) {
  if (solid.shape === "circle") {
    return {
      minX: solid.x - solid.radius,
      maxX: solid.x + solid.radius,
      minY: solid.y - solid.radius,
      maxY: solid.y + solid.radius,
    };
  }
  return {
    minX: solid.x - solid.width / 2,
    maxX: solid.x + solid.width / 2,
    minY: solid.y - solid.height / 2,
    maxY: solid.y + solid.height / 2,
  };
}

export function moveCharacter(body, dx, dy, solids) {
  let x = body.x;
  let y = body.y;
  const radius = body.radius;
  const height = body.height;
  const step = body.step === undefined ? 0.4 : body.step;
  const slope = body.slope === undefined ? 50 : body.slope;
  const feetOf = () => y - height / 2;
  if (dx !== 0) {
    const dir = Math.sign(dx);
    let limit = x + dx;
    let rise = 0;
    for (const solid of solids) {
      const span = solidSpan(solid);
      const capBottom = feetOf();
      const capTop = y + height / 2;
      if (!(capBottom < span.maxY && capTop > span.minY)) continue;
      if (dir > 0 && x + radius <= span.maxX + 1e-6 && x < span.minX) {
        const hitX = span.minX - radius;
        const climb = span.maxY - capBottom;
        const flat = 0;
        if (climb > 0 && climb <= step + 1e-6 && span.maxY < capTop && flat <= slope) {
          if (hitX < x + dx) rise = Math.max(rise, climb);
        } else if (hitX < limit) limit = hitX;
      } else if (dir < 0 && x - radius >= span.minX - 1e-6 && x > span.maxX) {
        const hitX = span.maxX + radius;
        const climb = span.maxY - capBottom;
        const flat = 0;
        if (climb > 0 && climb <= step + 1e-6 && span.maxY < capTop && flat <= slope) {
          if (hitX > x + dx) rise = Math.max(rise, climb);
        } else if (hitX > limit) limit = hitX;
      }
    }
    if (rise > 0 && Math.abs(limit - (x + dx)) < 1e-8) y += rise;
    x = limit;
  }
  if (dy !== 0) {
    const dir = Math.sign(dy);
    let limit = y + dy;
    for (const solid of solids) {
      const span = solidSpan(solid);
      const left = x - radius;
      const right = x + radius;
      if (!(left < span.maxX && right > span.minX)) continue;
      if (dir > 0 && feetOf() + height <= span.maxY && y < span.minY) {
        const hitY = span.minY - height / 2;
        if (hitY < limit) limit = hitY;
      } else if (dir < 0 && feetOf() >= span.minY && y > span.maxY) {
        const hitY = span.maxY + height / 2;
        if (hitY > limit) limit = hitY;
      }
    }
    y = limit;
  }
  let grounded = false;
  const probeFeet = y - height / 2;
  for (const solid of solids) {
    const span = solidSpan(solid);
    const left = x - radius;
    const right = x + radius;
    if (!(left < span.maxX && right > span.minX)) continue;
    const gap = probeFeet - span.maxY;
    if (gap >= -1e-4 && gap <= 0.05) grounded = true;
  }
  return { x, y, grounded };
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

export function tileCoord(columns, rows, column, row) {
  if (!Number.isInteger(column) || !Number.isInteger(row) ||
      column < 0 || row < 0 || column >= columns || row >= rows) {
    throw new Error("Tile coordinate is outside the map.");
  }
  return row * columns + column;
}

export function tileSprites(component) {
  const cell = component.cell;
  const columns = component.columns;
  const rows = component.rows;
  const data = component.data || [];
  const draws = [];
  for (let row = 0; row < rows; row += 1) {
    for (let column = 0; column < columns; column += 1) {
      const tile = data[row * columns + column] || 0;
      if (tile === 0) continue;
      draws.push({
        column,
        row,
        tile,
        x: column * cell,
        y: row * cell,
        width: cell,
        height: cell,
      });
    }
  }
  return draws;
}

export function tileBoxes(component, solidIds) {
  const cell = component.cell;
  const columns = component.columns;
  const rows = component.rows;
  const data = component.data || [];
  const boxes = [];
  const solid = solidIds instanceof Set ? solidIds : new Set(solidIds || []);
  for (let row = 0; row < rows; row += 1) {
    let start = -1;
    for (let column = 0; column <= columns; column += 1) {
      const tile = column < columns ? (data[row * columns + column] || 0) : 0;
      const blocked = solid.has(tile);
      if (blocked && start < 0) start = column;
      if ((!blocked || column === columns) && start >= 0) {
        const span = column - start;
        boxes.push({
          id: `~tile:${row}:${start}`,
          motion: "static",
          shape: "box",
          x: (start + span / 2) * cell,
          y: (row + 0.5) * cell,
          width: span * cell,
          height: cell,
          radius: 0,
          rotation: 0,
          vx: 0,
          vy: 0,
          av: 0,
          fx: 0,
          fy: 0,
          torque: 0,
          mass: 0,
          gravityScale: 0,
          freezeRotation: true,
          layer: 0,
          trigger: false,
          friction: 0.2,
          bounce: 0,
          space: "world",
        });
        start = -1;
      }
    }
  }
  return boxes;
}

function spawnParticle(emitter, origin, alive) {
  while (alive.length >= emitter.max) alive.shift();
  const spread = emitter.spread || 0;
  const offset = spread === 0 ? 0 : ((alive.length % 5) - 2) * (spread / 4);
  const angle = ((emitter.angle || 0) + offset) * Math.PI / 180;
  const speed = emitter.speed || 0;
  alive.push({
    x: origin.x || 0,
    y: origin.y || 0,
    z: origin.z || 0,
    vx: Math.cos(angle) * speed,
    vy: Math.sin(angle) * speed,
    vz: 0,
    age: 0,
    life: emitter.life > 0 ? emitter.life : 1,
    size: emitter.size,
  });
}

export function emitParticles(emitter, origin, count) {
  const alive = emitter.alive || [];
  const amount = count > 0 ? Math.floor(count) : 0;
  for (let index = 0; index < amount; index += 1) spawnParticle(emitter, origin, alive);
  emitter.alive = alive;
  return alive;
}

export function stepEmitter(emitter, origin, dt) {
  const alive = emitter.alive || [];
  emitter.credit = (emitter.credit || 0) + (emitter.rate || 0) * dt;
  let guard = 0;
  while (emitter.credit >= 1 && guard < emitter.max) {
    emitter.credit -= 1;
    guard += 1;
    spawnParticle(emitter, origin, alive);
  }
  const next = [];
  for (const particle of alive) {
    particle.age += dt;
    particle.x += particle.vx * dt;
    particle.y += particle.vy * dt;
    particle.z += particle.vz * dt;
    if (particle.age < particle.life) next.push(particle);
  }
  emitter.alive = next;
  return next;
}

export function pushTrail(samples, point, limit, time, dt) {
  const next = (samples || []).map((sample) => ({ ...sample, age: sample.age + dt }));
  next.push({ x: point.x || 0, y: point.y || 0, z: point.z || 0, age: 0 });
  const kept = next.filter((sample) => sample.age <= time);
  while (kept.length > limit) kept.shift();
  return kept;
}

export function timelineCrossings(previous, next, tracks) {
  return (tracks || []).filter((track) => previous < track.time && next >= track.time);
}

export function gridPath(columns, rows, blocked, fromColumn, fromRow, toColumn, toRow) {
  function inside(column, row) {
    return column >= 0 && row >= 0 && column < columns && row < rows;
  }
  function key(column, row) {
    return `${column},${row}`;
  }
  function solid(column, row) {
    return blocked.has(key(column, row));
  }
  if (!inside(fromColumn, fromRow) || !inside(toColumn, toRow)) return null;
  if (solid(fromColumn, fromRow) || solid(toColumn, toRow)) return null;
  const goal = key(toColumn, toRow);
  const open = [{ c: fromColumn, r: fromRow, g: 0, f: 0 }];
  const came = new Map();
  const cost = new Map([[key(fromColumn, fromRow), 0]]);
  const seen = new Set();
  let expanded = 0;
  const budget = columns * rows;
  const dirs = [
    [1, 0, 1], [-1, 0, 1], [0, 1, 1], [0, -1, 1],
    [1, 1, 1.414], [1, -1, 1.414], [-1, 1, 1.414], [-1, -1, 1.414],
  ];
  while (open.length > 0) {
    open.sort((left, right) => left.f - right.f);
    const current = open.shift();
    const id = key(current.c, current.r);
    if (seen.has(id)) continue;
    seen.add(id);
    expanded += 1;
    if (expanded > budget) return null;
    if (id === goal) {
      const path = [];
      let walk = id;
      while (walk !== undefined) {
        const parts = walk.split(",");
        path.push({ column: Number(parts[0]), row: Number(parts[1]) });
        walk = came.get(walk);
      }
      path.reverse();
      return path;
    }
    for (const dir of dirs) {
      const column = current.c + dir[0];
      const row = current.r + dir[1];
      if (!inside(column, row) || solid(column, row)) continue;
      if (dir[0] !== 0 && dir[1] !== 0) {
        if (solid(current.c + dir[0], current.r) || solid(current.c, current.r + dir[1])) continue;
      }
      const next = key(column, row);
      const g = current.g + dir[2];
      const known = cost.get(next);
      if (known !== undefined && g >= known - 1e-9) continue;
      cost.set(next, g);
      came.set(next, id);
      open.push({ c: column, r: row, g, f: g + Math.hypot(toColumn - column, toRow - row) });
    }
  }
  return null;
}

function pointInTriangle(px, pz, triangle) {
  const ax = triangle[0].x;
  const az = triangle[0].z;
  const bx = triangle[1].x;
  const bz = triangle[1].z;
  const cx = triangle[2].x;
  const cz = triangle[2].z;
  const v0x = cx - ax;
  const v0z = cz - az;
  const v1x = bx - ax;
  const v1z = bz - az;
  const v2x = px - ax;
  const v2z = pz - az;
  const dot00 = v0x * v0x + v0z * v0z;
  const dot01 = v0x * v1x + v0z * v1z;
  const dot02 = v0x * v2x + v0z * v2z;
  const dot11 = v1x * v1x + v1z * v1z;
  const dot12 = v1x * v2x + v1z * v2z;
  const denom = dot00 * dot11 - dot01 * dot01;
  if (Math.abs(denom) < 1e-12) return false;
  const u = (dot11 * dot02 - dot01 * dot12) / denom;
  const v = (dot00 * dot12 - dot01 * dot02) / denom;
  return u >= -1e-6 && v >= -1e-6 && u + v <= 1 + 1e-6;
}

function triangleHeight(px, pz, triangle) {
  const ax = triangle[0].x;
  const az = triangle[0].z;
  const bx = triangle[1].x;
  const bz = triangle[1].z;
  const cx = triangle[2].x;
  const cz = triangle[2].z;
  const v0x = cx - ax;
  const v0z = cz - az;
  const v1x = bx - ax;
  const v1z = bz - az;
  const v2x = px - ax;
  const v2z = pz - az;
  const dot00 = v0x * v0x + v0z * v0z;
  const dot01 = v0x * v1x + v0z * v1z;
  const dot02 = v0x * v2x + v0z * v2z;
  const dot11 = v1x * v1x + v1z * v1z;
  const dot12 = v1x * v2x + v1z * v2z;
  const denom = dot00 * dot11 - dot01 * dot01;
  const u = (dot11 * dot02 - dot01 * dot12) / denom;
  const v = (dot00 * dot12 - dot01 * dot02) / denom;
  const w = 1 - u - v;
  return triangle[0].y * w + triangle[1].y * v + triangle[2].y * u;
}

export function bakeNav(triangles, settings) {
  const cell = settings.cell > 0 ? settings.cell : 0.3;
  const radius = settings.radius > 0 ? settings.radius : 0;
  const slope = settings.slope === undefined ? 45 : settings.slope;
  const minNormal = Math.cos(slope * Math.PI / 180);
  let minX = Infinity;
  let minZ = Infinity;
  let maxX = -Infinity;
  let maxZ = -Infinity;
  for (const triangle of triangles) {
    for (const point of triangle) {
      if (point.x < minX) minX = point.x;
      if (point.z < minZ) minZ = point.z;
      if (point.x > maxX) maxX = point.x;
      if (point.z > maxZ) maxZ = point.z;
    }
  }
  const columns = Math.max(1, Math.ceil((maxX - minX) / cell));
  const rows = Math.max(1, Math.ceil((maxZ - minZ) / cell));
  const walk = [];
  for (let row = 0; row < rows; row += 1) {
    walk.push(new Array(columns).fill(false));
    for (let column = 0; column < columns; column += 1) {
      const x = minX + (column + 0.5) * cell;
      const z = minZ + (row + 0.5) * cell;
      for (const triangle of triangles) {
        const ab = [triangle[1].x - triangle[0].x, triangle[1].y - triangle[0].y, triangle[1].z - triangle[0].z];
        const ac = [triangle[2].x - triangle[0].x, triangle[2].y - triangle[0].y, triangle[2].z - triangle[0].z];
        const nx = ab[1] * ac[2] - ab[2] * ac[1];
        let ny = ab[2] * ac[0] - ab[0] * ac[2];
        const nz = ab[0] * ac[1] - ab[1] * ac[0];
        const length = Math.hypot(nx, ny, nz) || 1;
        if (ny < 0) ny = -ny;
        if (ny / length < minNormal) continue;
        if (!pointInTriangle(x, z, triangle)) continue;
        walk[row][column] = { x, y: triangleHeight(x, z, triangle), z };
        break;
      }
    }
  }
  const reach = Math.ceil(radius / cell);
  const open = walk.map((row) => row.slice());
  for (let row = 0; row < rows; row += 1) {
    for (let column = 0; column < columns; column += 1) {
      if (!walk[row][column]) continue;
      let blocked = false;
      for (let dz = -reach; dz <= reach && !blocked; dz += 1) {
        for (let dx = -reach; dx <= reach; dx += 1) {
          if (dx * dx + dz * dz > reach * reach) continue;
          const nearRow = row + dz;
          const nearColumn = column + dx;
          if (nearRow < 0 || nearColumn < 0 || nearRow >= rows || nearColumn >= columns || !walk[nearRow][nearColumn]) {
            blocked = true;
            break;
          }
        }
      }
      if (blocked) open[row][column] = false;
    }
  }
  const polygons = [];
  const indexOf = new Map();
  for (let row = 0; row < rows; row += 1) {
    for (let column = 0; column < columns; column += 1) {
      const point = open[row][column];
      if (!point) continue;
      indexOf.set(`${column},${row}`, polygons.length);
      polygons.push({
        indices: [polygons.length],
        center: point,
        neighbors: [],
        column,
        row,
        blocked: false,
      });
    }
  }
  for (const polygon of polygons) {
    for (const dir of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const next = indexOf.get(`${polygon.column + dir[0]},${polygon.row + dir[1]}`);
      if (next !== undefined) polygon.neighbors.push(next);
    }
  }
  return { cell, radius, polygons };
}

function nearestPolygon(nav, point) {
  let best = null;
  let bestDistance = Infinity;
  for (const polygon of nav.polygons) {
    if (polygon.blocked) continue;
    const distance = Math.hypot(polygon.center.x - point.x, polygon.center.z - point.z);
    if (distance < bestDistance) {
      best = polygon;
      bestDistance = distance;
    }
  }
  if (best === null || bestDistance > nav.cell * 2) return null;
  return best;
}

export function navQuery(nav, from, to) {
  const start = nearestPolygon(nav, from);
  const goal = nearestPolygon(nav, to);
  if (start === null || goal === null) return null;
  const open = [{ index: nav.polygons.indexOf(start), g: 0, f: 0 }];
  const came = new Map();
  const cost = new Map([[nav.polygons.indexOf(start), 0]]);
  const seen = new Set();
  const goalIndex = nav.polygons.indexOf(goal);
  while (open.length > 0) {
    open.sort((left, right) => left.f - right.f);
    const current = open.shift();
    if (seen.has(current.index)) continue;
    seen.add(current.index);
    if (current.index === goalIndex) {
      const indexes = [];
      let walk = current.index;
      while (walk !== undefined) {
        indexes.push(walk);
        walk = came.get(walk);
      }
      indexes.reverse();
      return indexes.map((index) => ({ ...nav.polygons[index].center }));
    }
    const polygon = nav.polygons[current.index];
    for (const next of polygon.neighbors) {
      if (nav.polygons[next].blocked || seen.has(next)) continue;
      const step = Math.hypot(
        nav.polygons[next].center.x - polygon.center.x,
        nav.polygons[next].center.z - polygon.center.z,
      );
      const g = current.g + step;
      const known = cost.get(next);
      if (known !== undefined && g >= known - 1e-9) continue;
      cost.set(next, g);
      came.set(next, current.index);
      const end = nav.polygons[goalIndex].center;
      open.push({
        index: next,
        g,
        f: g + Math.hypot(end.x - nav.polygons[next].center.x, end.z - nav.polygons[next].center.z),
      });
    }
  }
  return null;
}

export function smoothDamp(current, target, velocity, smooth, dt) {
  const smoothTime = Math.max(0.0001, smooth || 0);
  const omega = 2 / smoothTime;
  const x = omega * dt;
  const exp = 1 / (1 + x + 0.48 * x * x + 0.235 * x * x * x);
  const change = current - target;
  const temp = (velocity + omega * change) * dt;
  return {
    value: target + (change + temp) * exp,
    velocity: (velocity - omega * temp) * exp,
  };
}

export function followAxes(camera, target, follow, velocity, dt) {
  function axis(current, goal, dead, speed) {
    const delta = goal - current;
    let error = 0;
    if (delta > dead) error = delta - dead;
    else if (delta < -dead) error = delta + dead;
    return smoothDamp(current, current + error, speed, follow.smooth, dt);
  }
  const x = axis(camera.x, target.x, follow.deadX || 0, velocity.x || 0);
  const y = axis(camera.y, target.y, follow.deadY || 0, velocity.y || 0);
  const z = axis(camera.z, target.z, follow.deadZ || 0, velocity.z || 0);
  return {
    x: x.value,
    y: y.value,
    z: z.value,
    velocity: { x: x.velocity, y: y.velocity, z: z.velocity },
  };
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
