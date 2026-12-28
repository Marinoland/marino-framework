/* One JSON fixture drives a world and returns a snapshot.
 * Native hosts print the same object for the same fixture.
 * calls are "type:targetId:dt" using JavaScript's number-to-string rules.
 * nodes are in tree order: parents before children, siblings in scene order.
 * x, y, and z are the world pose. parent is "" at the root.
 */

import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { createWorld, loadScene, sampleClip } from "./world-model.js";

function requireObject(value, message) {
  if (value === null || typeof value !== "object" || Array.isArray(value)) {
    throw new Error(message);
  }
  return value;
}

function textFor(files, resourcePath) {
  if (!Object.prototype.hasOwnProperty.call(files, resourcePath)) {
    throw new Error(`Embedded resource '${resourcePath}' was not found.`);
  }
  const value = files[resourcePath];
  if (typeof value === "string") return value;
  return JSON.stringify(value);
}

function sceneDocument(files, scenePath) {
  if (!Object.prototype.hasOwnProperty.call(files, scenePath)) {
    throw new Error(`Embedded resource '${scenePath}' was not found.`);
  }
  const value = files[scenePath];
  if (typeof value === "string") return JSON.parse(value);
  return value;
}

function eventExtras(event) {
  const extra = {};
  if (event.text) extra.text = event.text;
  if (event.value !== null && event.value !== undefined) extra.value = event.value;
  if (event.checked !== null && event.checked !== undefined) extra.checked = event.checked;
  if (typeof event.from === "number" && event.from !== -1) extra.from = event.from;
  if (typeof event.index === "number" && event.index !== -1) extra.index = event.index;
  if (event.place) extra.place = event.place;
  return extra;
}

function invoke(calls) {
  return (call) => {
    const event = call.event;
    let line = `${event.type}:${event.targetId}:${event.dt}`;
    const fields = event.fields;
    const keys = fields === undefined || fields === null ? [] : Object.keys(fields);
    if (keys.length > 0) line += `:${JSON.stringify(fields)}`;
    const extra = eventExtras(event);
    const extraKeys = Object.keys(extra);
    if (extraKeys.length > 0) line += `:${JSON.stringify(extra)}`;
    calls.push(line);
  };
}

function allNodes(world) {
  const found = [];
  const walk = (id) => {
    const node = world.node(id);
    found.push({
      id: node.id,
      x: node.worldX,
      y: node.worldY,
      z: node.worldZ,
      parent: node.parent,
      enabled: node.enabled,
      active: node.active,
      tag: node.tag,
      layer: node.layer,
      scene: node.scene,
      components: node.components.map((item) => ({ ...item })),
    });
    for (const child of node.children) walk(child);
  };
  for (const id of world.liveIds()) walk(id);
  return found;
}

function knownIds(world) {
  return new Set(allNodes(world).map((node) => node.id));
}

function discardFresh(world, before) {
  for (const node of allNodes(world)) {
    if (!before.has(node.id)) world.discard(node.id);
  }
}

function frame(world, dt, calls) {
  const note = invoke(calls);
  world.beginFrame(dt);
  world.drain(note);
  world.stepFixed(note);
  world.queuePhase("update");
  world.drain(note);
  world.sampleAnimation();
  world.drain(note);
  world.queuePhase("lateUpdate");
  world.drain(note);
  world.stepTimers(note);
}

function applyStep(world, files, scenePath, step, calls) {
  const op = step.op;
  if (op === "frame") {
    frame(world, step.dt, calls);
    return;
  }
  if (op === "set") {
    world.set(step.id, requireObject(step.fields, "set fields must be an object."));
    world.drain(invoke(calls));
    return;
  }
  if (op === "phase") {
    world.queuePhase(step.type);
    world.drain(invoke(calls));
    return;
  }
  if (op === "pause") {
    world.setPause(step.paused);
    return;
  }
  if (op === "timeScale") {
    world.setTimeScale(step.scale);
    return;
  }
  if (op === "remove") {
    world.remove(step.id);
    world.drain(invoke(calls));
    return;
  }
  if (op === "addComponent") {
    world.addComponent(step.id, requireObject(step.component, "A component must be an object."));
    world.drain(invoke(calls));
    return;
  }
  if (op === "removeComponent") {
    world.removeComponent(step.id, step.index);
    world.drain(invoke(calls));
    return;
  }
  if (op === "setField") {
    const name = step.name;
    if (typeof name !== "string" || name === "") {
      throw new Error("script field name must be a non-empty string.");
    }
    world.setField(step.id, step.index, name, step.value);
    return;
  }
  if (op === "broadcast") {
    world.broadcast(step.name, step.extra);
    world.drain(invoke(calls));
    return;
  }
  if (op === "after" || op === "every") {
    const seconds = step.seconds;
    const source = step.source;
    if (op === "after") world.after(seconds, source);
    else world.every(seconds, source);
    return;
  }
  if (op === "cancel") {
    world.cancel(step.id);
    return;
  }
  if (op === "load" || op === "loadAdditive") {
    const scenePath = step.path;
    if (typeof scenePath !== "string" || scenePath === "") {
      throw new Error(op === "load" ? "load requires a scene path." : "loadAdditive requires a scene path.");
    }
    const loaded = loadScene(sceneDocument(files, scenePath), scenePath, (resourcePath) => textFor(files, resourcePath));
    if (op === "load") world.loadScene(loaded, scenePath, invoke(calls));
    else {
      world.addScene(loaded, scenePath);
      world.drain(invoke(calls));
    }
    return;
  }
  if (op === "unload") {
    world.unload(step.path);
    world.drain(invoke(calls));
    return;
  }
  if (op === "sample") {
    const clip = requireObject(step.clip, "a clip must be an object.");
    world.applyWrites(step.id, sampleClip(clip, step.time));
    return;
  }
  if (op === "setParameter") {
    world.setParameter(step.id, step.index, step.name, step.value);
    return;
  }
  if (op === "setTrigger") {
    world.setTrigger(step.id, step.index, step.name);
    return;
  }
  if (op === "pointer") {
    world.offerPointer({
      type: step.type,
      x: step.x,
      y: step.y,
      pointerId: step.pointerId,
    });
    return;
  }
  if (op === "instantiate") {
    const description = { ...requireObject(step.description, "instantiate description must be an object.") };
    if (description.id === undefined || description.id === "") description.id = world.uniqueId();
    const loaded = loadScene({ objects: [description] }, scenePath, (resourcePath) => textFor(files, resourcePath));
    const before = knownIds(world);
    try {
      world.place(loaded.placements[0]);
      world.drain(invoke(calls));
    } catch (error) {
      discardFresh(world, before);
      throw error;
    }
    return;
  }
  throw new Error(`Unknown fixture op '${op}'.`);
}

export function runFixture(document) {
  const fixture = requireObject(document, "A fixture must be an object.");
  const files = requireObject(fixture.files, "Fixture files must be an object.");
  if (typeof fixture.scene !== "string" || fixture.scene === "") {
    throw new Error("Fixture scene must be a non-empty path.");
  }
  const steps = fixture.steps === undefined ? [] : fixture.steps;
  if (!Array.isArray(steps)) throw new Error("Fixture steps must be an array.");
  const loaded = loadScene(
    sceneDocument(files, fixture.scene),
    fixture.scene,
    (resourcePath) => textFor(files, resourcePath),
  );
  const world = createWorld("fixture");
  if (fixture.sprites !== undefined) world.defineSprites(fixture.sprites);
  for (const key of Object.keys(files)) {
    if (!key.endsWith(".clip.json")) continue;
    const value = files[key];
    world.defineClip(key, typeof value === "string" ? JSON.parse(value) : value);
  }
  const calls = [];
  const before = knownIds(world);
  try {
    for (const placement of loaded.placements) world.place(placement);
    world.drain(invoke(calls));
    if (loaded.camera !== null) world.setCamera(loaded.camera);
  } catch (error) {
    discardFresh(world, before);
    throw error;
  }
  const draws = [];
  for (const step of steps) {
    applyStep(world, files, fixture.scene, requireObject(step, "A fixture step must be an object."), calls);
    draws.push(world.drawList());
  }
  const snapshot = { calls, nodes: allNodes(world), draw: world.drawList(), draws, alpha: world.alpha() };
  if (fixture.recordActions === true) {
    snapshot.actions = {};
    for (const name of world.actionNames()) {
      const item = world.actionContribution(name);
      if (item === null) continue;
      snapshot.actions[name] = item.kind === "button"
        ? { value: item.active ? 1 : 0 }
        : { x: item.x, y: item.y };
    }
  }
  return snapshot;
}

function main() {
  const fixturePath = process.argv[2];
  if (typeof fixturePath !== "string" || fixturePath === "") {
    process.stderr.write("Usage: node world-fixture.js <fixture.json>\n");
    process.exit(2);
  }
  try {
    const document = JSON.parse(fs.readFileSync(fixturePath, "utf8"));
    process.stdout.write(`${JSON.stringify(runFixture(document))}\n`);
  } catch (error) {
    const message = error && error.message ? error.message : String(error);
    process.stderr.write(`${message}\n`);
    process.exit(1);
  }
}

const entry = process.argv[1];
if (typeof entry === "string" && import.meta.url === pathToFileURL(path.resolve(entry)).href) {
  main();
}
