import { layerVisible } from "./world-sim.js";
import { physics2d } from "./physics-hooks.js";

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

physics2d.stepBodies = stepBodies;
physics2d.raycast2d = raycast2d;
physics2d.overlap2d = overlap2d;
physics2d.moveCharacter = moveCharacter;
