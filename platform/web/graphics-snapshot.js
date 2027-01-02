/* Pools, capture, apply, and stats. world-model.js imports this for a graphics-snapshot build. */
import { groupMeshCalls, spriteBatches } from "./world-sim.js";
import { snapshotSim } from "./sim-hooks.js";

const helpers = {
  finite(value, name) {
    throw new Error(`${name} must be a finite number.`);
  },
  requireObject() {
    throw new Error("capture must be an object.");
  },
  normalizeComponent(source) {
    return source;
  },
  readFields() {},
  componentCopy(item) {
    return { ...item };
  },
};

snapshotSim.bind = (next) => {
  Object.assign(helpers, next);
};

function capturedFields(component) {
  const copy = helpers.componentCopy(component);
  delete copy.type;
  delete copy.index;
  return copy;
}

snapshotSim.capture = (world) => {
  const nodes = [];
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing) continue;
    nodes.push({
      id: node.id,
      scene: node.scene || "",
      x: node.pose.x,
      y: node.pose.y,
      z: node.pose.z,
      rotation: node.pose.rotation,
      rotationX: node.pose.rotationX,
      rotationY: node.pose.rotationY,
      rotationZ: node.pose.rotationZ,
      components: node.components.map((component, index) => ({
        index,
        fields: capturedFields(component),
      })),
    });
  }
  return JSON.stringify({ nodes });
};

snapshotSim.apply = (world, json) => {
  let document = json;
  if (typeof json === "string") document = JSON.parse(json);
  helpers.requireObject(document, "capture must be an object.");
  if (!Array.isArray(document.nodes)) throw new Error("capture must be an object.");
  const planned = [];
  for (const item of document.nodes) {
    const node = world.nodes.get(item.id);
    if (node === undefined || node.removing) continue;
    const pose = {
      x: helpers.finite(item.x, "x"),
      y: helpers.finite(item.y, "y"),
      z: helpers.finite(item.z, "z"),
      rotation: helpers.finite(item.rotation, "rotation"),
      rotationX: helpers.finite(item.rotationX, "rotationX"),
      rotationY: helpers.finite(item.rotationY, "rotationY"),
      rotationZ: helpers.finite(item.rotationZ, "rotationZ"),
    };
    const components = [];
    for (const entry of item.components || []) {
      const component = node.components[entry.index];
      if (component === undefined) continue;
      const fields = entry.fields || {};
      if (component.type === "script" && fields.fields !== undefined) helpers.readFields(fields.fields);
      components.push({
        index: entry.index,
        fields: helpers.normalizeComponent({ ...fields, type: component.type }),
      });
    }
    planned.push({ node, pose, components });
  }
  for (const change of planned) {
    for (const name of Object.keys(change.pose)) change.node.pose[name] = change.pose[name];
    for (const entry of change.components) {
      const component = change.node.components[entry.index];
      for (const key of Object.keys(component)) {
        if (key !== "type") delete component[key];
      }
      Object.assign(component, entry.fields);
    }
  }
};

snapshotSim.stats = (world) => {
  const visuals = world.visuals();
  const meshes = visuals.filter((item) => item.kind === "mesh");
  const sprites = visuals.filter((item) => item.kind === "sprite");
  const spriteCalls = spriteBatches(sprites);
  return {
    frameMs: world.lastFrameMs || 0,
    scriptMs: world.lastScriptMs || 0,
    fixedSteps: world.lastFixedSteps || 0,
    nodes: world.order.filter((id) => !world.nodes.get(id).removing).length,
    drawCalls: groupMeshCalls(meshes).length + spriteCalls.length,
    batches: spriteCalls.length,
  };
};

function spawnPooled(world, template) {
  function copyPlacement(source, root) {
    return {
      id: world.uniqueId(),
      enabled: root ? false : source.enabled !== false,
      tag: source.tag,
      layer: source.layer,
      pose: source.pose || {},
      components: (source.components || []).map((item) => ({ ...item })),
      children: (source.children || []).map((child) => copyPlacement(child, false)),
    };
  }
  const placement = copyPlacement(template, true);
  world.place(placement);
  return placement.id;
}

snapshotSim.pool = (world, path, count) => {
  if (!Number.isInteger(count) || count < 1 || count > 200) {
    throw new Error("count must be from 1 through 200.");
  }
  const template = world.templates.get(path);
  if (template === undefined) throw new Error(`Embedded resource '${path}' was not found.`);
  world.poolSerial += 1;
  const id = `pool-${world.poolSerial}`;
  const members = [];
  for (let index = 0; index < count; index += 1) members.push(spawnPooled(world, template));
  world.pools.set(id, { path, count, members, limit: count * 2 });
  return id;
};

snapshotSim.acquire = (world, poolId, x, y, z) => {
  const pool = world.pools.get(poolId);
  if (pool === undefined) throw new Error(`Pool '${poolId}' is exhausted.`);
  const pose = { x: helpers.finite(x, "x"), y: helpers.finite(y, "y"), z: helpers.finite(z, "z") };
  let id = pool.members.find((member) => {
    const node = world.nodes.get(member);
    return node !== undefined && node.enabled === false && !node.removing;
  });
  if (id === undefined) {
    if (pool.members.length >= pool.limit) throw new Error(`Pool '${poolId}' is exhausted.`);
    const template = world.templates.get(pool.path);
    id = spawnPooled(world, template);
    pool.members.push(id);
  }
  world.set(id, { x: pose.x, y: pose.y, z: pose.z, enabled: true });
  if (world.replication.replicated.has(pool.path)) {
    world.replication.spawn(id, pool.path, pose, "host");
  }
  return id;
};

snapshotSim.release = (world, nodeId) => {
  if (!world.nodes.has(nodeId)) return;
  world.set(nodeId, { enabled: false });
  if (world.replication.nodes.has(nodeId)) world.replication.remove(nodeId);
};
