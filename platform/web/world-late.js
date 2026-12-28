/* Helpers for the remaining engine tasks. The world model and the player
 * loaders call these. Native simulation of the new systems stays on this
 * oracle unless a host file says otherwise. */

import { pointAttenuation } from "./world-sim.js";

export const NET_LIMIT = 64 * 1024;
export const SKIN_LIMIT = 64;

export const SKIN_GLSL = `
attribute vec4 a_joints;
attribute vec4 a_weights;
uniform mat4 u_bones[64];
vec4 marinoSkin(vec4 position) {
  vec4 skinned = a_weights.x * u_bones[int(a_joints.x)] * position
    + a_weights.y * u_bones[int(a_joints.y)] * position
    + a_weights.z * u_bones[int(a_joints.z)] * position
    + a_weights.w * u_bones[int(a_joints.w)] * position;
  return skinned;
}
`;

export const SKIN_HLSL = `
cbuffer Bones : register(b1) { float4x4 bones[64]; };
struct SkinIn { float4 joints : JOINTS; float4 weights : WEIGHTS; };
float4 marinoSkin(float4 position, SkinIn skin) {
  float4 skinned = skin.weights.x * mul(bones[(int)skin.joints.x], position)
    + skin.weights.y * mul(bones[(int)skin.joints.y], position)
    + skin.weights.z * mul(bones[(int)skin.joints.z], position)
    + skin.weights.w * mul(bones[(int)skin.joints.w], position);
  return skinned;
}
`;

export function requireListedScene(scenes, path) {
  if (scenes == null) return;
  if (!Array.isArray(scenes) || !scenes.includes(path)) {
    throw new Error(`Scene '${path}' is not in the build.`);
  }
}

export function builtScenesFromProject(project) {
  if (project === null || typeof project !== "object") return null;
  const player = project.player;
  if (player === null || typeof player !== "object" || !Array.isArray(player.scenes)) return null;
  return player.scenes.slice();
}

export function gradeChannel(channel, grade) {
  const contrast = grade && grade.contrast !== undefined ? grade.contrast : 1;
  const brightness = grade && grade.brightness !== undefined ? grade.brightness : 0;
  const saturate = grade && grade.saturate !== undefined ? grade.saturate : 1;
  let value = (channel - 0.5) * contrast + 0.5 + brightness;
  value = 0.5 + (value - 0.5) * saturate;
  if (value < 0) return 0;
  if (value > 1) return 1;
  return value;
}

export function gradeColor(rgb, grade) {
  return rgb.map((channel) => gradeChannel(channel, grade));
}

export function msaaSamples(value) {
  if (value !== 1 && value !== 2 && value !== 4) {
    throw new Error("msaa must be 1, 2, or 4.");
  }
  return value;
}

export function configureFramebuffer(gl, samples) {
  const count = msaaSamples(samples);
  let used = count;
  let log = "";
  const maxSamples = gl && gl.maxSamples > 0 ? gl.maxSamples : count;
  if (count > 1 && maxSamples < count) {
    used = 1;
    log = `MSAA ${count} is unavailable.`;
  }
  if (gl && typeof gl.renderbufferStorageMultisample === "function") {
    gl.renderbufferStorageMultisample(gl.RENDERBUFFER, used, gl.RGBA8, gl.width, gl.height);
  }
  return { samples: used, log };
}

export function lodMesh(levels, distance) {
  const sorted = levels.slice().sort((left, right) => left.distance - right.distance);
  for (const level of sorted) {
    if (level.distance > distance) return level.mesh;
  }
  return sorted[sorted.length - 1].mesh;
}

function lightColor(light) {
  const color = light.color || [1, 1, 1];
  return [color[0], color[1], color[2]];
}

export function litSpriteColor(rgb, lights, position, space) {
  if (space === "screen") return rgb.slice();
  const sum = [0, 0, 0];
  let points = 0;
  for (const light of lights || []) {
    const color = lightColor(light);
    const intensity = light.intensity === undefined ? 1 : light.intensity;
    if (light.kind === "directional") {
      sum[0] += color[0] * intensity;
      sum[1] += color[1] * intensity;
      sum[2] += color[2] * intensity;
      continue;
    }
    if (light.kind !== "point" && light.kind !== "spot") continue;
    if (points >= 4) continue;
    points += 1;
    const dx = position.x - (light.x || 0);
    const dy = position.y - (light.y || 0);
    const dz = position.z - (light.z || 0);
    const distance = Math.hypot(dx, dy, dz);
    let gain = pointAttenuation(distance, light.range);
    if (light.kind === "spot") {
      const reach = Math.hypot(light.dx || 0, light.dy || -1, light.dz || 0) || 1;
      const dot = distance === 0 ? 1 : -(dx * (light.dx || 0) + dy * (light.dy || -1) + dz * (light.dz || 0)) / (distance * reach);
      const limit = Math.cos(((light.angle || 30) * Math.PI) / 180);
      if (dot <= limit) gain = 0;
    }
    sum[0] += color[0] * intensity * gain;
    sum[1] += color[1] * intensity * gain;
    sum[2] += color[2] * intensity * gain;
  }
  return [rgb[0] * sum[0], rgb[1] * sum[1], rgb[2] * sum[2]];
}

export function identityMat() {
  return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
}

export function translationMat(x, y, z) {
  return [1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z, 0, 0, 0, 1];
}

export function multiplyMat4(left, right) {
  const out = new Array(16).fill(0);
  for (let row = 0; row < 4; row += 1) {
    for (let col = 0; col < 4; col += 1) {
      let sum = 0;
      for (let k = 0; k < 4; k += 1) sum += left[row * 4 + k] * right[k * 4 + col];
      out[row * 4 + col] = sum;
    }
  }
  return out;
}

export function transformPoint(matrix, point) {
  const x = point.x;
  const y = point.y;
  const z = point.z;
  return {
    x: matrix[0] * x + matrix[1] * y + matrix[2] * z + matrix[3],
    y: matrix[4] * x + matrix[5] * y + matrix[6] * z + matrix[7],
    z: matrix[8] * x + matrix[9] * y + matrix[10] * z + matrix[11],
  };
}

export function skinPalette(path, bones) {
  if (bones.length > SKIN_LIMIT) throw new Error(`Skin '${path}' exceeds 64 bones.`);
  return bones.map((bone) => multiplyMat4(bone.world, bone.inverseBind));
}

export function skinVertex(position, joints, weights, palette) {
  let x = 0;
  let y = 0;
  let z = 0;
  for (let index = 0; index < 4; index += 1) {
    const weighted = transformPoint(palette[joints[index]] || identityMat(), position);
    const weight = weights[index] || 0;
    x += weight * weighted.x;
    y += weight * weighted.y;
    z += weight * weighted.z;
  }
  return { x, y, z };
}

function clamp(value, low, high) {
  return Math.min(high, Math.max(low, value));
}

function closestOnBox(point, box) {
  const hx = box.width / 2;
  const hy = box.height / 2;
  const hz = (box.depth || box.width) / 2;
  return {
    x: clamp(point.x, box.x - hx, box.x + hx),
    y: clamp(point.y, box.y - hy, box.y + hy),
    z: clamp(point.z, box.z - hz, box.z + hz),
  };
}

function sphereBoxContact(sphere, box) {
  const closest = closestOnBox(sphere, box);
  let dx = sphere.x - closest.x;
  let dy = sphere.y - closest.y;
  let dz = sphere.z - closest.z;
  let dist = Math.hypot(dx, dy, dz);
  if (dist >= sphere.radius) return null;
  if (dist < 1e-8) {
    dy = 1;
    dist = 1;
  }
  return { nx: dx / dist, ny: dy / dist, nz: dz / dist, pen: sphere.radius - dist };
}

function pair3d(bodies) {
  const contacts = [];
  for (let left = 0; left < bodies.length; left += 1) {
    for (let right = left + 1; right < bodies.length; right += 1) {
      const a = bodies[left];
      const b = bodies[right];
      if (a.motion !== "dynamic" && b.motion !== "dynamic") continue;
      const sphere = a.shape === "sphere" ? a : b.shape === "sphere" ? b : null;
      const box = a.shape === "box" ? a : b.shape === "box" ? b : null;
      if (sphere === null || box === null) continue;
      const contact = sphereBoxContact(sphere, box);
      if (contact === null) continue;
      contacts.push({ sphere, box, ...contact, trigger: sphere.trigger === true || box.trigger === true });
    }
  }
  contacts.sort((left, right) => {
    const name = `${left.sphere.id}\0${left.box.id}`;
    const other = `${right.sphere.id}\0${right.box.id}`;
    return name < other ? -1 : name > other ? 1 : 0;
  });
  return contacts;
}

export function stepBodies3d(bodies, dt, gravity) {
  const weight = gravity || { x: 0, y: -9.81, z: 0 };
  for (const body of bodies) {
    if (body.motion !== "dynamic") continue;
    const mass = body.mass > 0 ? body.mass : 1;
    const scale = body.gravityScale === undefined ? 1 : body.gravityScale;
    body.vx += (weight.x * scale + (body.fx || 0) / mass) * dt;
    body.vy += (weight.y * scale + (body.fy || 0) / mass) * dt;
    body.vz += (weight.z * scale + (body.fz || 0) / mass) * dt;
    body.x += body.vx * dt;
    body.y += body.vy * dt;
    body.z += body.vz * dt;
    body.fx = 0;
    body.fy = 0;
    body.fz = 0;
  }
  for (let iteration = 0; iteration < 8; iteration += 1) {
    for (const contact of pair3d(bodies)) {
      if (contact.trigger) continue;
      const dynamic = contact.sphere.motion === "dynamic" ? contact.sphere : contact.box;
      if (dynamic.motion !== "dynamic") continue;
      const rel = dynamic.vx * contact.nx + dynamic.vy * contact.ny + dynamic.vz * contact.nz;
      const bounce = Math.max(contact.sphere.bounce || 0, contact.box.bounce || 0);
      if (rel > 0) continue;
      const change = -(1 + bounce) * rel;
      dynamic.vx += change * contact.nx;
      dynamic.vy += change * contact.ny;
      dynamic.vz += change * contact.nz;
    }
  }
  for (let iteration = 0; iteration < 3; iteration += 1) {
    for (const contact of pair3d(bodies)) {
      if (contact.trigger || !(contact.pen > 0)) continue;
      const dynamic = contact.sphere.motion === "dynamic" ? contact.sphere : contact.box;
      if (dynamic.motion !== "dynamic") continue;
      dynamic.x += contact.nx * contact.pen;
      dynamic.y += contact.ny * contact.pen;
      dynamic.z += contact.nz * contact.pen;
    }
  }
  return pair3d(bodies).map((contact) => ({
    a: contact.sphere.id,
    b: contact.box.id,
    trigger: contact.trigger,
  }));
}

function raySlab(origin, dir, min, max) {
  let tNear = 0;
  let tFar = Infinity;
  let nearAxis = 0;
  let nearSign = 1;
  for (let axis = 0; axis < 3; axis += 1) {
    const o = axis === 0 ? origin.x : axis === 1 ? origin.y : origin.z;
    const d = axis === 0 ? dir.x : axis === 1 ? dir.y : dir.z;
    if (Math.abs(d) < 1e-12) {
      if (o < min[axis] || o > max[axis]) return null;
      continue;
    }
    let t1 = (min[axis] - o) / d;
    let t2 = (max[axis] - o) / d;
    let sign = d > 0 ? -1 : 1;
    if (t1 > t2) {
      const swap = t1;
      t1 = t2;
      t2 = swap;
      sign = -sign;
    }
    if (t1 > tNear) {
      tNear = t1;
      nearAxis = axis;
      nearSign = sign;
    }
    tFar = Math.min(tFar, t2);
    if (tNear > tFar) return null;
  }
  if (tFar < 0) return null;
  const distance = tNear >= 0 ? tNear : tFar;
  const normal = [0, 0, 0];
  normal[nearAxis] = nearSign;
  return { distance, nx: normal[0], ny: normal[1], nz: normal[2] };
}

function rayBox(origin, dir, box) {
  const hx = box.width / 2;
  const hy = box.height / 2;
  const hz = (box.depth || box.width) / 2;
  return raySlab(origin, dir, [box.x - hx, box.y - hy, box.z - hz], [box.x + hx, box.y + hy, box.z + hz]);
}

function raySphere(origin, dir, sphere) {
  const ox = origin.x - sphere.x;
  const oy = origin.y - sphere.y;
  const oz = origin.z - sphere.z;
  const b = ox * dir.x + oy * dir.y + oz * dir.z;
  const c = ox * ox + oy * oy + oz * oz - sphere.radius * sphere.radius;
  const disc = b * b - c;
  if (disc < 0) return null;
  const root = Math.sqrt(disc);
  const distance = -b - root >= 0 ? -b - root : -b + root;
  if (distance < 0) return null;
  const x = origin.x + dir.x * distance;
  const y = origin.y + dir.y * distance;
  const z = origin.z + dir.z * distance;
  return {
    distance,
    nx: (x - sphere.x) / sphere.radius,
    ny: (y - sphere.y) / sphere.radius,
    nz: (z - sphere.z) / sphere.radius,
  };
}

function rayTriangle(origin, dir, a, b, c) {
  const abx = b.x - a.x;
  const aby = b.y - a.y;
  const abz = b.z - a.z;
  const acx = c.x - a.x;
  const acy = c.y - a.y;
  const acz = c.z - a.z;
  const px = dir.y * acz - dir.z * acy;
  const py = dir.z * acx - dir.x * acz;
  const pz = dir.x * acy - dir.y * acx;
  const det = abx * px + aby * py + abz * pz;
  if (Math.abs(det) < 1e-8) return null;
  const inv = 1 / det;
  const tx = origin.x - a.x;
  const ty = origin.y - a.y;
  const tz = origin.z - a.z;
  const u = (tx * px + ty * py + tz * pz) * inv;
  if (u < 0 || u > 1) return null;
  const qx = ty * abz - tz * aby;
  const qy = tz * abx - tx * abz;
  const qz = tx * aby - ty * abx;
  const v = (dir.x * qx + dir.y * qy + dir.z * qz) * inv;
  if (v < 0 || u + v > 1) return null;
  const distance = (acx * qx + acy * qy + acz * qz) * inv;
  if (distance < 0) return null;
  const nx = aby * acz - abz * acy;
  const ny = abz * acx - abx * acz;
  const nz = abx * acy - aby * acx;
  const length = Math.hypot(nx, ny, nz) || 1;
  return { distance, nx: nx / length, ny: ny / length, nz: nz / length };
}

function layerAllows(mask, layer) {
  if (mask === undefined || mask === null) return true;
  const bit = layer === 31 ? 0x80000000 : (1 << (layer || 0));
  return (mask & bit) !== 0;
}

export function raycast3d(bodies, origin, direction, mask) {
  const length = Math.hypot(direction.x, direction.y, direction.z);
  if (!(length > 0)) return null;
  const dir = { x: direction.x / length, y: direction.y / length, z: direction.z / length };
  let best = null;
  for (const body of bodies) {
    if (!layerAllows(mask, body.layer || 0)) continue;
    let hit = null;
    if (body.shape === "sphere") hit = raySphere(origin, dir, body);
    else if (body.shape === "mesh") {
      const positions = body.positions || [];
      const indices = body.indices || [];
      for (let index = 0; index + 2 < indices.length; index += 3) {
        const tri = [0, 1, 2].map((offset) => {
          const vertex = indices[index + offset] * 3;
          return { x: positions[vertex], y: positions[vertex + 1], z: positions[vertex + 2] };
        });
        const next = rayTriangle(origin, dir, tri[0], tri[1], tri[2]);
        if (next !== null && (hit === null || next.distance < hit.distance)) hit = next;
      }
    } else hit = rayBox(origin, dir, body);
    if (hit === null) continue;
    if (best === null || hit.distance < best.distance) {
      best = {
        id: body.id,
        x: origin.x + dir.x * hit.distance,
        y: origin.y + dir.y * hit.distance,
        z: origin.z + dir.z * hit.distance,
        nx: hit.nx,
        ny: hit.ny,
        nz: hit.nz,
        distance: hit.distance,
      };
    }
  }
  return best;
}

export function rejectDynamicMesh(motion) {
  if (motion !== "static") throw new Error("mesh3d requires a static body.");
}

function overlapsRange(minA, maxA, minB, maxB) {
  return minA < maxB && maxA > minB;
}

function boxBounds(box) {
  const hx = box.width / 2;
  const hy = box.height / 2;
  const hz = (box.depth || box.width) / 2;
  return {
    minX: box.x - hx, maxX: box.x + hx,
    minY: box.y - hy, maxY: box.y + hy,
    minZ: box.z - hz, maxZ: box.z + hz,
  };
}

export function move3d(body, dx, dy, dz, solids) {
  let x = body.x;
  let y = body.y;
  let z = body.z;
  const radius = body.radius === undefined ? 0.4 : body.radius;
  const height = body.height === undefined ? 2 : body.height;
  const half = height / 2;
  const slide = (axis, delta) => {
    if (delta === 0) return axis === "x" ? x : axis === "z" ? z : y;
    let value = (axis === "x" ? x : axis === "z" ? z : y) + delta;
    const dir = Math.sign(delta);
    for (const solid of solids) {
      if (solid.motion === "dynamic" || solid.trigger === true) continue;
      const bounds = solid.shape === "mesh" ? meshBounds(solid) : boxBounds(solid);
      const y0 = y - half;
      const y1 = y + half;
      const x0 = x - radius;
      const x1 = x + radius;
      const z0 = z - radius;
      const z1 = z + radius;
      if (axis === "x") {
        if (!overlapsRange(y0, y1, bounds.minY, bounds.maxY)) continue;
        if (!overlapsRange(z0, z1, bounds.minZ, bounds.maxZ)) continue;
        if (dir > 0 && x + radius <= bounds.maxX + 1e-6) value = Math.min(value, bounds.minX - radius);
        if (dir < 0 && x - radius >= bounds.minX - 1e-6) value = Math.max(value, bounds.maxX + radius);
      } else if (axis === "z") {
        if (!overlapsRange(y0, y1, bounds.minY, bounds.maxY)) continue;
        if (!overlapsRange(x0, x1, bounds.minX, bounds.maxX)) continue;
        if (dir > 0 && z + radius <= bounds.maxZ + 1e-6) value = Math.min(value, bounds.minZ - radius);
        if (dir < 0 && z - radius >= bounds.minZ - 1e-6) value = Math.max(value, bounds.maxZ + radius);
      } else {
        if (!overlapsRange(x0, x1, bounds.minX, bounds.maxX)) continue;
        if (!overlapsRange(z0, z1, bounds.minZ, bounds.maxZ)) continue;
        if (dir > 0 && y + half <= bounds.maxY + 1e-6) value = Math.min(value, bounds.minY - half);
        if (dir < 0 && y - half >= bounds.minY - 1e-6) value = Math.max(value, bounds.maxY + half);
      }
    }
    return value;
  };
  x = slide("x", dx);
  z = slide("z", dz);
  const nextY = slide("y", dy);
  const grounded = dy < 0 && nextY > y + dy - 1e-6 && nextY !== y + dy;
  y = nextY;
  return { x, y, z, grounded };
}

function meshBounds(body) {
  const bounds = body.bounds;
  if (bounds && bounds.min && bounds.max) {
    return {
      minX: bounds.min[0], maxX: bounds.max[0],
      minY: bounds.min[1], maxY: bounds.max[1],
      minZ: bounds.min[2], maxZ: bounds.max[2],
    };
  }
  return boxBounds({ x: body.x || 0, y: body.y || 0, z: body.z || 0, width: 1, height: 1, depth: 1 });
}

export function solveIk2(upperLength, lowerLength, target, hint) {
  const distance = Math.hypot(target.x, target.y, target.z);
  const reach = upperLength + lowerLength;
  const dir = distance < 1e-8
    ? { x: 1, y: 0, z: 0 }
    : { x: target.x / distance, y: target.y / distance, z: target.z / distance };
  let pole = hint || { x: 0, y: 1, z: 0 };
  const along = pole.x * dir.x + pole.y * dir.y + pole.z * dir.z;
  pole = { x: pole.x - along * dir.x, y: pole.y - along * dir.y, z: pole.z - along * dir.z };
  let span = Math.hypot(pole.x, pole.y, pole.z);
  if (span < 1e-8) {
    const alt = Math.abs(dir.y) < 0.9 ? { x: 0, y: 1, z: 0 } : { x: 1, y: 0, z: 0 };
    const dot = alt.x * dir.x + alt.y * dir.y + alt.z * dir.z;
    pole = { x: alt.x - dot * dir.x, y: alt.y - dot * dir.y, z: alt.z - dot * dir.z };
    span = Math.hypot(pole.x, pole.y, pole.z) || 1;
  }
  pole = { x: pole.x / span, y: pole.y / span, z: pole.z / span };
  if (distance >= reach - 1e-8) {
    return {
      elbow: { x: dir.x * upperLength, y: dir.y * upperLength, z: dir.z * upperLength },
      end: { x: dir.x * reach, y: dir.y * reach, z: dir.z * reach },
    };
  }
  const used = Math.max(distance, Math.abs(upperLength - lowerLength));
  const cosA = clamp(
    (upperLength * upperLength + used * used - lowerLength * lowerLength) / (2 * upperLength * used),
    -1,
    1,
  );
  const side = Math.sqrt(Math.max(0, 1 - cosA * cosA)) * upperLength;
  const forward = cosA * upperLength;
  return {
    elbow: {
      x: dir.x * forward + pole.x * side,
      y: dir.y * forward + pole.y * side,
      z: dir.z * forward + pole.z * side,
    },
    end: { x: dir.x * used, y: dir.y * used, z: dir.z * used },
  };
}

export function layoutText(text, font, size, align, anchorX, anchorY) {
  const fontSize = font.size > 0 ? font.size : 16;
  const scale = (size > 0 ? size : fontSize) / fontSize;
  const lineHeight = (font.lineHeight > 0 ? font.lineHeight : fontSize) * scale;
  const lines = String(text).split("\n");
  const widths = lines.map((line) => {
    let width = 0;
    for (const char of line) {
      const glyph = font.glyphs[char];
      width += ((glyph && glyph.advance) || fontSize * 0.5) * scale;
    }
    return width;
  });
  const blockWidth = widths.reduce((max, width) => Math.max(max, width), 0);
  const blockHeight = lines.length * lineHeight;
  const ax = anchorX === undefined || anchorX === null
    ? (align === "center" ? 0.5 : align === "right" ? 1 : 0)
    : anchorX;
  const ay = anchorY === undefined || anchorY === null ? 0 : anchorY;
  const originX = ax === 0 ? 0 : -ax * blockWidth;
  const originY = ay === 0 ? 0 : -ay * blockHeight;
  const records = [];
  lines.forEach((line, index) => {
    let x = originX;
    if (align === "center") x += (blockWidth - widths[index]) / 2;
    if (align === "right") x += blockWidth - widths[index];
    const y = originY + index * lineHeight;
    for (const char of line) {
      const glyph = font.glyphs[char];
      const advance = ((glyph && glyph.advance) || fontSize * 0.5) * scale;
      if (glyph && glyph.u1 > glyph.u0) {
        records.push({
          char,
          x,
          y,
          width: (glyph.width || 0) * scale,
          height: (glyph.height || 0) * scale,
          u0: glyph.u0,
          v0: glyph.v0,
          u1: glyph.u1,
          v1: glyph.v1,
        });
      }
      x += advance;
    }
  });
  return records;
}

function utf8Length(text) {
  return new TextEncoder().encode(text).length;
}

export function createNet(socket) {
  const sent = [];
  const received = [];
  let messageHandler = null;
  let closeHandler = null;
  const link = socket || { send(frame) { sent.push(frame); } };
  return {
    sent,
    received,
    host(port) {
      this.port = port;
      this.url = `ws://127.0.0.1:${port}`;
    },
    join(url) {
      this.url = url;
      if (typeof link.join === "function") link.join(url);
    },
    send(text) {
      if (typeof text !== "string") throw new Error("Net message must be a string.");
      if (utf8Length(text) > NET_LIMIT) throw new Error("Net message exceeds 64 KB.");
      sent.push(text);
      if (typeof link.send === "function") link.send(text);
    },
    onMessage(handler) {
      messageHandler = handler;
    },
    onClose(handler) {
      closeHandler = handler;
    },
    receive(text) {
      received.push(text);
      if (typeof messageHandler === "function") messageHandler(text);
    },
    close() {
      if (typeof closeHandler === "function") closeHandler();
    },
  };
}

function snapshotNode(node) {
  return {
    id: node.id,
    x: node.x,
    y: node.y,
    z: node.z,
    rotation: node.rotation || 0,
    rotationX: node.rotationX || 0,
    rotationY: node.rotationY || 0,
    rotationZ: node.rotationZ || 0,
    fields: { ...(node.fields || {}) },
  };
}

function inInterest(peer, node, radius) {
  if (!(radius > 0)) return true;
  const dx = (peer.x || 0) - node.x;
  const dy = (peer.y || 0) - node.y;
  const dz = (peer.z || 0) - node.z;
  return Math.hypot(dx, dy, dz) <= radius;
}

export function createPeer(id) {
  return {
    id,
    x: 0,
    y: 0,
    z: 0,
    inbox: [],
    nodes: new Map(),
    calls: [],
    apply(message) {
      this.inbox.push(message);
      if (message.kind === "spawn") {
        this.nodes.set(message.id, {
          id: message.id,
          path: message.path,
          x: message.x,
          y: message.y,
          z: message.z,
          fields: {},
          actions: {},
        });
      } else if (message.kind === "state") {
        for (const item of message.nodes) {
          const node = this.nodes.get(item.id) || { id: item.id, fields: {}, actions: {} };
          node.x = item.x;
          node.y = item.y;
          node.z = item.z;
          node.rotation = item.rotation;
          node.rotationX = item.rotationX;
          node.rotationY = item.rotationY;
          node.rotationZ = item.rotationZ;
          node.fields = { ...node.fields, ...(item.fields || {}) };
          this.nodes.set(item.id, node);
        }
      } else if (message.kind === "call") {
        const node = this.nodes.get(message.id);
        if (node === undefined) return;
        if (node.actions && typeof node.actions[message.name] === "function") {
          node.actions[message.name](message.value);
        }
        this.calls.push(message);
      } else if (message.kind === "remove") {
        this.nodes.delete(message.id);
      }
    },
  };
}

export function createReplication() {
  const replicated = new Set();
  const nodes = new Map();
  const interest = new Map();
  const peers = [];
  const deliver = (peer, message) => peer.apply(message);
  return {
    replicated,
    nodes,
    peers,
    replicate(path) {
      replicated.add(path);
    },
    addPeer(peer) {
      peers.push(peer);
    },
    spawn(id, path, pose, owner) {
      const node = {
        id,
        path,
        x: pose.x || 0,
        y: pose.y || 0,
        z: pose.z || 0,
        rotation: pose.rotation || 0,
        rotationX: pose.rotationX || 0,
        rotationY: pose.rotationY || 0,
        rotationZ: pose.rotationZ || 0,
        fields: { ...(pose.fields || {}) },
        owner: owner || "host",
        dirty: false,
      };
      nodes.set(id, node);
      const message = { kind: "spawn", id, path, x: node.x, y: node.y, z: node.z, owner: node.owner };
      for (const peer of peers) deliver(peer, message);
      return id;
    },
    mutate(id, fields) {
      const node = nodes.get(id);
      if (node === undefined) return;
      if (fields.fields) node.fields = { ...node.fields, ...fields.fields };
      for (const key of ["x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ"]) {
        if (fields[key] !== undefined) node[key] = fields[key];
      }
      node.dirty = true;
    },
    publish() {
      const changed = [];
      for (const node of nodes.values()) {
        if (!node.dirty) continue;
        changed.push(snapshotNode(node));
        node.dirty = false;
      }
      if (changed.length === 0) return;
      for (const peer of peers) {
        const visible = changed.filter((node) => inInterest(peer, node, interest.get(node.id) || 0));
        if (visible.length === 0) continue;
        deliver(peer, { kind: "state", nodes: visible });
      }
    },
    interest(id, radius) {
      interest.set(id, radius);
    },
    remote(caller, id, name, value) {
      const node = nodes.get(id);
      if (node === undefined) return false;
      if (caller !== "host" && caller !== node.owner) return false;
      const message = { kind: "call", id, name, value };
      for (const peer of peers) deliver(peer, message);
      return true;
    },
    remove(id) {
      nodes.delete(id);
      for (const peer of peers) deliver(peer, { kind: "remove", id });
    },
  };
}
