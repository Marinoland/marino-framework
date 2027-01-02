/* Particles, trails, ribbons, and lines. world-model.js imports this for a graphics-fx build. */
import { fxSim } from "./sim-hooks.js";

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

function emitParticles(emitter, origin, count) {
  const alive = emitter.alive || [];
  const amount = count > 0 ? Math.floor(count) : 0;
  for (let index = 0; index < amount; index += 1) spawnParticle(emitter, origin, alive);
  emitter.alive = alive;
  return alive;
}

function stepEmitter(emitter, origin, dt) {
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

function pushTrail(samples, point, limit, time, dt) {
  const next = (samples || []).map((sample) => ({ ...sample, age: sample.age + dt }));
  next.push({ x: point.x || 0, y: point.y || 0, z: point.z || 0, age: 0 });
  const kept = next.filter((sample) => sample.age <= time);
  while (kept.length > limit) kept.shift();
  return kept;
}

let host = null;

function emit(world, id, count) {
  const node = host.nodeOrThrow(id, "emit");
  const emitter = node.components.find((item) => item.type === "particles");
  if (emitter === undefined) throw new Error(`Graphics object '${id}' has no particles.`);
  const pose = host.worldPose(node);
  emitParticles(emitter, { x: pose.x, y: pose.y, z: pose.z }, count);
}

function step(world, dt) {
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
    const emitter = node.components.find((item) => item.type === "particles" && item.enabled !== false);
    if (emitter === undefined) continue;
    const pose = host.worldPose(node);
    stepEmitter(emitter, { x: pose.x, y: pose.y, z: pose.z }, dt);
  }
}

function stepTrails(world) {
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
    const pose = host.worldPose(node);
    const trail = node.components.find((item) => item.type === "trail" && item.enabled !== false);
    if (trail === undefined) continue;
    trail.samples = pushTrail(trail.samples, pose, trail.length, trail.time, world.frameDt);
  }
}

fxSim.bind = (value) => { host = value; };
fxSim.emitParticles = emitParticles;
fxSim.stepEmitter = stepEmitter;
fxSim.pushTrail = pushTrail;
fxSim.emit = emit;
fxSim.step = step;
fxSim.stepTrails = stepTrails;

export { emitParticles, stepEmitter, pushTrail };
