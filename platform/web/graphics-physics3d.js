import { physics3d } from "./physics-hooks.js";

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

physics3d.stepBodies3d = stepBodies3d;
physics3d.raycast3d = raycast3d;
physics3d.move3d = move3d;
