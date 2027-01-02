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
import { createPeer, createReplication } from "./world-late.js";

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
  if (!world.isPaused()) world.finishFrame();
  world.stepTimers(note);
}

const replicationState = { host: null, peers: new Map() };
function replicationHost() {
  if (replicationState.host === null) replicationState.host = createReplication();
  return replicationState.host;
}

function applyStep(world, files, scenePath, step, calls) {
  const op = step.op;
  if (op === "stats") {
    calls.push(`stats:${JSON.stringify(world.stats())}`);
    return;
  }
  if (op === "capture") {
    calls.push(`capture:${world.capture()}`);
    return;
  }
  if (op === "apply") {
    world.apply(step.value);
    return;
  }
  if (op === "replicate") {
    replicationHost().replicate(step.path);
    return;
  }
  if (op === "replPeer") {
    const peer = createPeer(step.id);
    peer.x = step.x || 0;
    peer.y = step.y || 0;
    peer.z = step.z || 0;
    replicationHost().addPeer(peer);
    replicationState.peers.set(step.id, peer);
    return;
  }
  if (op === "replMovePeer") {
    const peer = replicationState.peers.get(step.id);
    if (peer) { peer.x = step.x || 0; peer.y = step.y || 0; peer.z = step.z || 0; }
    return;
  }
  if (op === "replSpawn") {
    replicationHost().spawn(step.id, step.path, {
      x: step.x || 0, y: step.y || 0, z: step.z || 0,
    }, step.owner || "host");
    return;
  }
  if (op === "replMutate") {
    const change = {};
    if (step.fields !== undefined) change.fields = step.fields;
    for (const key of ["x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ"]) {
      if (Object.prototype.hasOwnProperty.call(step, key)) change[key] = step[key];
    }
    replicationHost().mutate(step.id, change);
    return;
  }
  if (op === "replPublish") {
    replicationHost().publish();
    return;
  }
  if (op === "replInterest") {
    replicationHost().interest(step.id, step.radius);
    return;
  }
  if (op === "replRemote") {
    const caller = step.caller || "host";
    const value = step.value === undefined ? null : step.value;
    const ok = replicationHost().remote(caller, step.id, step.name, value);
    calls.push(`replRemote:${caller}:${step.id}:${ok}`);
    return;
  }
  if (op === "replRemove") {
    replicationHost().remove(step.id);
    return;
  }
  if (op === "replNode") {
    const peer = replicationState.peers.get(step.peer);
    const node = peer ? peer.nodes.get(step.id) : undefined;
    calls.push(`replNode:${step.peer}:${step.id}:${JSON.stringify(node === undefined ? null : {
      x: node.x, y: node.y, z: node.z, fields: node.fields,
    })}`);
    return;
  }
  if (op === "replKinds") {
    const peer = replicationState.peers.get(step.peer);
    const kinds = peer ? peer.inbox.map((message) => message.kind) : [];
    calls.push(`replKinds:${step.peer}:${JSON.stringify(kinds)}`);
    return;
  }
  if (op === "replCalls") {
    const peer = replicationState.peers.get(step.peer);
    calls.push(`replCalls:${step.peer}:${peer ? peer.calls.length : 0}`);
    return;
  }
  if (op === "tryApply") {
    try { world.apply(step.value); } catch (error) { calls.push(`applyError:${error.message}`); }
    return;
  }
  if (op === "navPath") {
    const route = world.navPath(step.path, step.from, step.to);
    calls.push(`navPath:${JSON.stringify(route)}`);
    return;
  }
  if (op === "navBlock") {
    world.navBlock(step.path, step.x, step.z, step.radius);
    return;
  }
  if (op === "navClear") {
    world.navClear(step.path);
    return;
  }
  if (op === "tile") {
    calls.push(`tile:${step.id}:${world.tile(step.id, step.column, step.row)}`);
    return;
  }
  if (op === "setTile") {
    world.setTile(step.id, step.column, step.row, step.tile);
    return;
  }
  if (op === "setQuality") {
    world.setQuality({ shadows: step.shadows });
    return;
  }
  if (op === "shadowPasses") {
    world.drawList();
    calls.push(`shadowPasses:${JSON.stringify(world.shadowPasses())}`);
    return;
  }
  if (op === "meshDraw") {
    const meshId = String(step.id || "");
    const visuals = world.visuals();
    const visual = visuals.find((item) => item.id === meshId) ??
      visuals.find((item) => item.kind === "mesh" && String(item.id).split("#")[0] === meshId);
    if (visual === undefined) throw new Error(`Graphics object '${meshId}' has no sprite or mesh.`);
    const material = visual.material;
    calls.push(`meshDraw:${JSON.stringify({
      mesh: visual.mesh ?? "", shape: visual.shape,
      vertices: visual.meshVertices ?? null, uvs: visual.meshUvs ?? null,
      materialPath: visual.materialPath ?? "",
      material: material === undefined ? null : {
        shader: material.shader, color: material.color, albedo: material.albedo,
        cutoff: material.cutoff, blend: material.blend,
      },
    })}`);
    return;
  }
  if (op === "meshCalls") {
    world.drawList();
    calls.push(`meshCalls:${JSON.stringify(world.meshCalls())}`);
    return;
  }
  if (op === "fogFactor") {
    calls.push(`fogFactor:${step.distance}:${world.fogFactor(step.distance)}`);
    return;
  }
  if (op === "logs") {
    world.drawList();
    calls.push(`logs:${JSON.stringify(world.logs)}`);
    return;
  }
  if (op === "renderInfo") {
    calls.push(`renderInfo:${JSON.stringify(world.renderInfo())}`);
    return;
  }
  if (op === "path") {
    calls.push(`path:${step.id}:${JSON.stringify(world.path(step.id, step.fromColumn, step.fromRow, step.toColumn, step.toRow))}`);
    return;
  }
  if (op === "tileDraw") {
    for (const cell of world.drawList().filter((item) => item.tile !== undefined && item.id.startsWith(`${step.id}#`)))
      calls.push(`tileDraw:${cell.id}:${cell.x}:${cell.y}:${cell.width}:${cell.height}`);
    return;
  }
  if (op === "timeline") {
    world.timeline(step.id, step.action);
    return;
  }
  if (op === "animator") {
    calls.push(`animator:${step.id}:${world.animator(step.id).state}`);
    return;
  }
  if (op === "emit") {
    world.emit(step.id, step.count);
    return;
  }
  if (op === "particles") {
    const visuals = world.visuals().filter((visual) => visual.id === step.id && visual.kind === "sprite");
    for (const visual of visuals) calls.push(`particle:${step.id}:${visual.x}:${visual.y}:${visual.width}`);
    return;
  }
  if (op === "pool") {
    if (!world.templates.has(step.path)) {
      const loaded = loadScene({ objects: [{ id: "pool-template", component: step.path }] },
        "app.scene", (resourcePath) => textFor(files, resourcePath));
      world.defineTemplate(step.path, loaded.placements[0]);
    }
    const id = world.pool(step.path, step.count);
    world.drain(invoke(calls));
    calls.push(`pool:${id}`);
    return;
  }
  if (op === "acquire") {
    const id = world.acquire(step.pool, step.x, step.y, step.z);
    world.drain(invoke(calls));
    calls.push(`acquire:${id}`);
    return;
  }
  if (op === "release") {
    world.release(step.id);
    world.drain(invoke(calls));
    return;
  }
  if (op === "setGravity") {
    world.setGravity({ x: step.x, y: step.y });
    return;
  }
  if (op === "setVelocity") {
    world.setVelocity(step.id, step.vx, step.vy);
    return;
  }
  if (op === "setVelocity3d") {
    world.setVelocity3d(step.id, step.vx, step.vy, step.vz);
    return;
  }
  if (op === "bodyState3d") {
    calls.push(`bodyState3d:${step.id}:${JSON.stringify(world.bodyState3d(step.id))}`);
    return;
  }
  if (op === "setPhysicsMatrix") {
    world.setPhysicsMatrix(step.matrix);
    return;
  }
  if (op === "bodyState") {
    calls.push(`bodyState:${step.id}:${JSON.stringify(world.bodyState(step.id))}`);
    return;
  }
  if (op === "move3d") {
    const result = world.move3d(step.id, step.dx, step.dy, step.dz);
    calls.push(`move3d:${step.id}:${result.grounded}`);
    return;
  }
  if (op === "raycast3d") {
    calls.push(`raycast3d:${JSON.stringify(world.raycast3d(step.origin, step.direction, step.mask))}`);
    return;
  }
  if (op === "raycast2d") {
    calls.push(`raycast2d:${JSON.stringify(world.raycast2d(step.x, step.y, step.dx, step.dy, step.mask))}`);
    return;
  }
  if (op === "overlap2d") {
    calls.push(`overlap2d:${JSON.stringify(world.overlap2d(step.x, step.y, step.radius, step.mask))}`);
    return;
  }
  if (op === "move2d") {
    const result = world.move2d(step.id, step.dx, step.dy);
    calls.push(`move2d:${step.id}:${result.x}:${result.y}:${result.grounded}`);
    return;
  }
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
  if (op === "field") {
    const value = world.field(step.id, step.index, step.name);
    calls.push(`field:${step.name}:${JSON.stringify(value)}`);
    return;
  }
  if (op === "componentField") {
    const list = world.components(step.id, step.type);
    const component = list[0];
    const present = component !== undefined &&
      Object.prototype.hasOwnProperty.call(component, step.name);
    const encoded = present ? JSON.stringify(component[step.name]) : "missing";
    calls.push(`componentField:${step.type}:${step.name}:${encoded}`);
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
      const hadFog = world.fog !== null;
      const hadSky = world.sky !== null;
      world.addScene(loaded, scenePath);
      world.drain(invoke(calls));
      if (!hadFog && loaded.fog !== undefined) world.fog = loaded.fog;
      if (!hadSky && loaded.sky !== undefined) world.sky = loaded.sky;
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
  if (op === "viewport") {
    world.setViewport(step.width, step.height);
    return;
  }
  if (op === "safeInsets") {
    world.setSafeInsets({
      left: step.left || 0,
      top: step.top || 0,
      right: step.right || 0,
      bottom: step.bottom || 0,
    });
    return;
  }
  if (op === "layout") {
    const rect = world.layoutOf(step.id);
    calls.push(rect === null
      ? `layout:${step.id}:null`
      : `layout:${step.id}:${rect.x}:${rect.y}:${rect.width}:${rect.height}`);
    return;
  }
  if (op === "pointer") {
    world.offerPointer({
      type: step.type,
      x: step.x,
      y: step.y,
      pointerId: step.pointerId,
    });
    world.drain(invoke(calls));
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
  if (fixture.binaryFiles && typeof fixture.binaryFiles === "object") {
    for (const [key, encoded] of Object.entries(fixture.binaryFiles)) {
      world.defineMesh(key, new Uint8Array(Buffer.from(encoded, "base64")));
    }
  }
  if (fixture.sprites !== undefined) world.defineSprites(fixture.sprites);
  if (fixture.fonts && typeof fixture.fonts === "object") {
    for (const [key, doc] of Object.entries(fixture.fonts)) {
      world.defineFont(key, doc);
    }
  }
  for (const key of Object.keys(files)) {
    if (key.endsWith(".json") && !key.endsWith(".clip.json") && !key.endsWith(".timeline.json") &&
        !key.endsWith(".tileset.json") && !key.endsWith(".material.json")) {
      const rawValue = files[key];
      const rawDocument = typeof rawValue === "string" ? JSON.parse(rawValue) : rawValue;
      if (rawDocument && typeof rawDocument === "object" && rawDocument.skin !== undefined &&
          rawDocument.skin !== null) {
        world.defineMeshMeta(key.replace(/\.json$/, ".mesh"), rawDocument);
      }
      continue;
    }
    if (!key.endsWith(".clip.json") && !key.endsWith(".timeline.json") && !key.endsWith(".tileset.json") &&
        !key.endsWith(".nav") && !key.endsWith(".material.json")) continue;
    const value = files[key];
    const document = typeof value === "string" ? JSON.parse(value) : value;
    if (key.endsWith(".clip.json")) world.defineClip(key, document);
    else if (key.endsWith(".timeline.json")) world.defineTimeline(key, document);
    else if (key.endsWith(".nav")) world.defineNavDoc(key, document);
    else if (key.endsWith(".material.json")) world.defineMaterial(key, document);
    else world.defineTileset(key, document);
  }
  const calls = [];
  if (fixture.timelineAudio !== false) world.playSound = (path) => calls.push(`timelineAudio:${path}`);
  world.loadTimelineScene = (path) => calls.push(`timelineLoad:${path}`);
  const before = knownIds(world);
  try {
    for (const placement of loaded.placements) world.place(placement);
    world.drain(invoke(calls));
    if (loaded.camera !== null) world.setCamera(loaded.camera);
    world.fog = loaded.fog === undefined ? null : loaded.fog;
    world.sky = loaded.sky === undefined ? null : loaded.sky;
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
