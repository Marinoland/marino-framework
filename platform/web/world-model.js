/* A graphics control owns one world. The control can fill the window or sit
 * in a panel. JSON placements and component files describe the nodes.
 * JavaScript actions use the same { function } shape as a button action.
 * Later component types register with registerComponent. */

import { normalizeResourcePath, resolveResourcePath } from "./resource-codec.js";

export const MAX_FRAME_DT = 0.1;
const CALL_LIMIT = 10000;

const poseKeys = [
  "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
  "scaleX", "scaleY", "scaleZ",
];
const scaleKeys = ["scaleX", "scaleY", "scaleZ"];
const lookKeys = [
  "width", "height", "depth", "anchorX", "anchorY", "color", "circle", "image", "shape",
];
const lifecycleNames = ["awake", "start", "update", "lateUpdate", "onDestroy"];
const spriteKeys = ["width", "height", "anchorX", "anchorY", "circle", "color", "image"];
const meshKeys = ["shape", "width", "height", "depth", "color"];
const cameraKeys = ["targetX", "targetY", "targetZ", "fov"];

const registry = new Map();

export function registerComponent(type, normalize) {
  if (typeof type !== "string" || type.trim() === "") {
    throw new Error("registerComponent requires a component type.");
  }
  if (typeof normalize !== "function") {
    throw new Error("registerComponent requires a function.");
  }
  registry.set(type, normalize);
}

function finite(value, name) {
  if (typeof value !== "number" || !Number.isFinite(value)) {
    throw new Error(`${name} must be a finite number.`);
  }
  return value;
}

function positive(value, name) {
  if (!(value > 0)) throw new Error(`${name} must be greater than 0.`);
  return value;
}

function hexColor(value) {
  if (typeof value !== "string" || !/^#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$/.test(value)) {
    throw new Error("color must be #RRGGBB or #RRGGBBAA.");
  }
  return value.toLowerCase();
}

function copyKnown(source, names, read) {
  const stored = {};
  if (source === null || typeof source !== "object" || Array.isArray(source)) return stored;
  for (const name of names) {
    if (Object.prototype.hasOwnProperty.call(source, name)) stored[name] = read(name, source[name]);
  }
  return stored;
}

function readPoseValue(name, value) {
  const number = finite(value, name);
  if (scaleKeys.includes(name)) positive(number, name);
  return number;
}

function readLookValue(name, value) {
  if (name === "color") return hexColor(value);
  if (name === "circle") {
    if (typeof value !== "boolean") throw new Error("circle must be a boolean.");
    return value;
  }
  if (name === "image" || name === "shape") {
    if (typeof value !== "string") throw new Error(`${name} must be a string.`);
    if (name === "shape" && value !== "box") throw new Error("shape must be \"box\".");
    return value;
  }
  const number = finite(value, name);
  if (name === "width" || name === "height" || name === "depth") positive(number, name);
  return number;
}

function identityPose() {
  return {
    x: 0, y: 0, z: 0, rotation: 0, rotationX: 0, rotationY: 0, rotationZ: 0,
    scaleX: 1, scaleY: 1, scaleZ: 1,
  };
}

function actionSource(value, name) {
  if (value === null || typeof value !== "object" || Array.isArray(value)) {
    throw new Error(`${name} must specify a function.`);
  }
  const source = value.function;
  if (typeof source !== "string" || source.trim() === "") {
    throw new Error(`${name}.function must be a non-empty string.`);
  }
  return source;
}

function rejectUnknown(source, allowed, type) {
  for (const key of Object.keys(source)) {
    if (key === "type" || allowed.includes(key)) continue;
    throw new Error(`${type} does not support '${key}'.`);
  }
}

function normalizeSprite(source) {
  rejectUnknown(source, spriteKeys, "sprite");
  const stored = {
    type: "sprite",
    width: 32,
    height: 32,
    anchorX: 0.5,
    anchorY: 0.5,
    circle: false,
    color: "#ffffff",
    image: "",
  };
  Object.assign(stored, copyKnown(source, spriteKeys, readLookValue));
  return stored;
}

function normalizeMesh(source) {
  rejectUnknown(source, meshKeys, "mesh");
  const stored = {
    type: "mesh",
    shape: "box",
    width: 1,
    height: 1,
    depth: 1,
    color: "#ffffff",
  };
  Object.assign(stored, copyKnown(source, meshKeys, readLookValue));
  return stored;
}

function normalizeCamera(source) {
  rejectUnknown(source, cameraKeys, "camera");
  const stored = { type: "camera", targetX: 0, targetY: 0, targetZ: 0, fov: 45 };
  const values = copyKnown(source, cameraKeys, (name, value) => finite(value, name));
  Object.assign(stored, values);
  if (!(stored.fov > 0 && stored.fov < 180)) {
    throw new Error("fov must be between 0 and 180 degrees.");
  }
  return stored;
}

function normalizeScript(source) {
  const stored = { type: "script" };
  let found = false;
  for (const name of lifecycleNames) {
    if (!Object.prototype.hasOwnProperty.call(source, name)) continue;
    stored[name] = actionSource(source[name], `script ${name}`);
    found = true;
  }
  for (const key of Object.keys(source)) {
    if (key === "type" || lifecycleNames.includes(key)) continue;
    throw new Error(`script does not support '${key}'.`);
  }
  if (!found) throw new Error("script requires a lifecycle function.");
  return stored;
}

registerComponent("sprite", normalizeSprite);
registerComponent("mesh", normalizeMesh);
registerComponent("camera", normalizeCamera);
registerComponent("script", normalizeScript);

function requireObject(value, message) {
  if (value === null || typeof value !== "object" || Array.isArray(value)) {
    throw new Error(message);
  }
  return value;
}

function parseDocument(text, label, path) {
  let doc;
  try {
    doc = JSON.parse(text);
  } catch (error) {
    if (error instanceof SyntaxError) {
      throw new Error(`${label} file '${path}' is not valid JSON.`);
    }
    throw error;
  }
  return requireObject(doc, `${label} file '${path}' must be an object.`);
}

export function compileComponent(source) {
  return normalizeComponent(source);
}

function normalizeComponent(source) {
  requireObject(source, "A component must be an object.");
  const type = source.type;
  if (typeof type !== "string" || type.trim() === "") {
    throw new Error("component.type must be a non-empty string.");
  }
  const normalize = registry.get(type);
  if (normalize === undefined) throw new Error(`Unknown component type '${type}'.`);
  return normalize(source);
}

function placementFrom(source, nested) {
  requireObject(source, nested ? "A child object must be an object." : "A scene object must be an object.");
  const id = source.id;
  if (typeof id !== "string" || id === "") {
    throw new Error(nested
      ? "A child object requires a non-empty id."
      : "A scene object requires a non-empty id.");
  }
  const hasPath = Object.prototype.hasOwnProperty.call(source, "component");
  const hasInline = Object.prototype.hasOwnProperty.call(source, "components");
  if (hasPath && hasInline) {
    throw new Error(`Scene object '${id}' cannot set component and components.`);
  }
  if (!hasPath && !hasInline) {
    throw new Error(`Scene object '${id}' requires a component.`);
  }
  let component = null;
  if (hasPath) {
    if (typeof source.component !== "string" || source.component === "") {
      throw new Error(`Scene object '${id}' requires a component.`);
    }
    component = source.component;
  }
  const inline = hasInline ? source.components : null;
  if (hasInline && !Array.isArray(inline)) throw new Error("components must be an array.");
  let parent = "";
  if (Object.prototype.hasOwnProperty.call(source, "parent")) {
    if (typeof source.parent !== "string") {
      throw new Error("parent must be a string.");
    }
    parent = source.parent;
  }
  return {
    id,
    component,
    inline,
    parent,
    pose: copyKnown(source, poseKeys, readPoseValue),
    look: copyKnown(source, lookKeys, readLookValue),
    children: readChildren(source),
  };
}

function readChildren(source) {
  if (!Object.prototype.hasOwnProperty.call(source, "children")) return [];
  if (!Array.isArray(source.children)) throw new Error("children must be an array.");
  return source.children.map((child) => placementFrom(child, true));
}

export function defineScene(document) {
  requireObject(document, "Scene file must be an object.");
  let camera = null;
  if (document.camera !== undefined) {
    camera = copyKnown(
      requireObject(document.camera, "Scene camera must be an object."),
      ["x", "y", "z", "targetX", "targetY", "targetZ", "fov"],
      (name, value) => finite(value, name),
    );
    if (camera.fov !== undefined && !(camera.fov > 0 && camera.fov < 180)) {
      throw new Error("fov must be between 0 and 180 degrees.");
    }
  }
  const objects = document.objects === undefined ? [] : document.objects;
  if (!Array.isArray(objects)) throw new Error("Scene objects must be an array.");
  return { camera, objects: objects.map((item) => placementFrom(item, false)) };
}

function defineComponent(document, path) {
  requireObject(document, `Component file '${path}' must be an object.`);
  const hasKind = Object.prototype.hasOwnProperty.call(document, "kind");
  const hasList = Object.prototype.hasOwnProperty.call(document, "components");
  if (hasKind && hasList) throw new Error("A component file cannot set kind and components.");
  if (!hasKind && !hasList) {
    throw new Error(`Component '${path}' kind must be "sprite" or "mesh".`);
  }
  if (hasKind) {
    const kind = document.kind;
    if (kind !== "sprite" && kind !== "mesh") {
      throw new Error(`Component '${path}' kind must be "sprite" or "mesh".`);
    }
    const fields = { type: kind };
    for (const name of (kind === "sprite" ? spriteKeys : meshKeys)) {
      if (Object.prototype.hasOwnProperty.call(document, name)) fields[name] = document[name];
    }
    return {
      pose: copyKnown(document, poseKeys, readPoseValue),
      components: [normalizeComponent(fields)],
      children: readChildren(document),
    };
  }
  if (!Array.isArray(document.components)) throw new Error("components must be an array.");
  return {
    pose: copyKnown(document, poseKeys, readPoseValue),
    components: document.components.map((item) => normalizeComponent(item)),
    children: readChildren(document),
  };
}

function applyLook(components, look, strict) {
  const names = Object.keys(look);
  if (names.length === 0) return;
  const sprite = components.find((item) => item.type === "sprite");
  const mesh = components.find((item) => item.type === "mesh");
  for (const name of names) {
    const spriteField = sprite !== undefined && spriteKeys.includes(name);
    const meshField = mesh !== undefined && meshKeys.includes(name);
    if (!spriteField && !meshField) {
      if (!strict) continue;
      let target = "sprite or mesh";
      if (spriteKeys.includes(name) && meshKeys.includes(name)) target = "sprite or mesh";
      else if (spriteKeys.includes(name)) target = "sprite";
      else target = "mesh";
      throw new Error(`Component has no ${target} to receive '${name}'.`);
    }
    if (spriteField) sprite[name] = look[name];
    if (meshField) mesh[name] = look[name];
  }
}

function mergePose(base, extra) {
  return Object.assign(identityPose(), base, extra);
}

export function loadScene(document, scenePath, readText) {
  const scene = defineScene(document);
  const seen = new Set();
  const placements = scene.objects.map((placement) => realize(placement, scenePath, readText, [], seen));
  return { camera: scene.camera, placements };
}

function realize(placement, basePath, readText, stack, seen) {
  if (seen.has(placement.id)) {
    throw new Error(`A graphics object with id '${placement.id}' already exists.`);
  }
  seen.add(placement.id);
  let defined;
  let childBase = basePath;
  if (placement.inline) {
    defined = defineComponent({ components: placement.inline, children: [] }, placement.id);
  } else {
    const componentPath = resolveResourcePath(basePath, placement.component);
    if (stack.includes(componentPath)) {
      throw new Error(`Component '${componentPath}' includes itself.`);
    }
    const text = readText(componentPath);
    defined = defineComponent(parseDocument(text, "Component", componentPath), componentPath);
    childBase = componentPath;
  }
  const components = defined.components.map((item) => ({ ...item }));
  applyLook(components, placement.look, true);
  const nestedStack = placement.inline ? stack : stack.concat(childBase);
  const children = defined.children
    .map((child) => realize(child, childBase, readText, nestedStack, seen))
    .concat(placement.children.map((child) => realize(child, basePath, readText, stack, seen)));
  return {
    id: placement.id,
    parent: placement.parent,
    pose: mergePose(defined.pose, placement.pose),
    components,
    children: children.map((child) => ({ ...child, parent: "" })),
  };
}

function radians(degrees) {
  return degrees * Math.PI / 180;
}

function rotate2(x, y, degrees) {
  const angle = radians(degrees);
  const c = Math.cos(angle);
  const s = Math.sin(angle);
  return { x: x * c + y * s, y: x * s + y * c };
}

function rotateEuler(point, rx, ry, rz) {
  let { x, y, z } = point;
  if (rz) {
    const angle = radians(rz);
    const c = Math.cos(angle);
    const s = Math.sin(angle);
    const nextX = x * c - y * s;
    const nextY = x * s + y * c;
    x = nextX;
    y = nextY;
  }
  if (ry) {
    const angle = radians(ry);
    const c = Math.cos(angle);
    const s = Math.sin(angle);
    const nextX = x * c + z * s;
    const nextZ = -x * s + z * c;
    x = nextX;
    z = nextZ;
  }
  if (rx) {
    const angle = radians(rx);
    const c = Math.cos(angle);
    const s = Math.sin(angle);
    const nextY = y * c - z * s;
    const nextZ = y * s + z * c;
    y = nextY;
    z = nextZ;
  }
  return { x, y, z };
}

function eventFor(world, type, targetId) {
  return {
    type,
    targetId,
    view: world.viewId,
    time: world.time,
    dt: type === "update" || type === "lateUpdate" ? world.frameDt : 0,
    text: "",
    value: null,
    checked: null,
    from: -1,
    index: -1,
    place: "",
  };
}

export function createWorld(viewId) {
  const world = {
    viewId: typeof viewId === "string" ? viewId : "",
    nodes: new Map(),
    order: [],
    calls: [],
    draining: false,
    time: 0,
    frameDt: 0,
    paused: false,
    timeScale: 1,
    cameraOverride: null,
    serial: 0,
  };

  function nodeOrThrow(id, label) {
    if (typeof id !== "string" || id === "") throw new Error(`${label} requires a graphics object id.`);
    const node = world.nodes.get(id);
    if (node === undefined || node.removing) {
      throw new Error(`No graphics object with id '${id}'.`);
    }
    return node;
  }

  function isSpace3d(node) {
    let current = node;
    while (current !== null) {
      if (current.components.some((item) => item.type === "mesh")) return true;
      current = current.parentId === "" ? null : world.nodes.get(current.parentId) ?? null;
    }
    return false;
  }

  function worldPose(node) {
    const local = node.pose;
    const parent = node.parentId === "" ? undefined : world.nodes.get(node.parentId);
    if (parent === undefined) {
      return {
        x: local.x, y: local.y, z: local.z,
        rotation: local.rotation,
        rotationX: local.rotationX, rotationY: local.rotationY, rotationZ: local.rotationZ,
        scaleX: local.scaleX, scaleY: local.scaleY, scaleZ: local.scaleZ,
      };
    }
    const pose = worldPose(parent);
    const scaled = {
      x: local.x * pose.scaleX,
      y: local.y * pose.scaleY,
      z: local.z * pose.scaleZ,
    };
    const turned = isSpace3d(parent)
      ? rotateEuler(scaled, pose.rotationX, pose.rotationY, pose.rotationZ)
      : { ...rotate2(scaled.x, scaled.y, pose.rotation), z: scaled.z };
    return {
      x: pose.x + turned.x,
      y: pose.y + turned.y,
      z: pose.z + turned.z,
      rotation: pose.rotation + local.rotation,
      rotationX: pose.rotationX + local.rotationX,
      rotationY: pose.rotationY + local.rotationY,
      rotationZ: pose.rotationZ + local.rotationZ,
      scaleX: pose.scaleX * local.scaleX,
      scaleY: pose.scaleY * local.scaleY,
      scaleZ: pose.scaleZ * local.scaleZ,
    };
  }

  function descendantIds(id) {
    const found = [];
    for (const candidate of world.order) {
      let parent = world.nodes.get(candidate).parentId;
      while (parent !== "") {
        if (parent === id) {
          found.push(candidate);
          break;
        }
        parent = world.nodes.get(parent).parentId;
      }
    }
    return found;
  }

  function insertOrder(id, parentId) {
    if (parentId === "") {
      world.order.push(id);
      return;
    }
    const descendants = descendantIds(parentId);
    const after = descendants.length > 0 ? descendants[descendants.length - 1] : parentId;
    world.order.splice(world.order.indexOf(after) + 1, 0, id);
  }

  function link(node, parentId) {
    if (parentId === "") {
      node.parentId = "";
      return;
    }
    const parent = nodeOrThrow(parentId, "parent");
    if (parent.id === node.id || descendantIds(node.id).includes(parent.id)) {
      throw new Error(parent.id === node.id
        ? "A graphics object cannot parent itself."
        : "A graphics object cannot parent one of its descendants.");
    }
    node.parentId = parent.id;
  }

  function queue(node, type) {
    for (const script of node.components) {
      if (script.type !== "script" || script[type] === undefined) continue;
      world.calls.push({
        source: script[type],
        drops: false,
        event: eventFor(world, type, node.id),
      });
    }
  }

  function attach(spec, parentId) {
    if (typeof spec.id !== "string" || spec.id === "") {
      throw new Error("A graphics object requires a non-empty id.");
    }
    if (world.nodes.has(spec.id)) {
      throw new Error(`A graphics object with id '${spec.id}' already exists.`);
    }
    const node = {
      id: spec.id,
      parentId: "",
      pose: mergePose(spec.pose, {}),
      components: spec.components.map((item) => ({ ...item })),
      awake: false,
      started: false,
      removing: false,
    };
    world.nodes.set(node.id, node);
    try {
      link(node, parentId || spec.parent || "");
    } catch (error) {
      world.nodes.delete(node.id);
      throw error;
    }
    insertOrder(node.id, node.parentId);
    queue(node, "awake");
    node.awake = true;
    for (const child of spec.children ?? []) attach(child, node.id);
    return node.id;
  }

  function forget(id) {
    const node = world.nodes.get(id);
    if (node === undefined) return;
    world.order = world.order.filter((item) => item !== id);
    for (const candidate of world.nodes.values()) {
      if (candidate.parentId === id) candidate.parentId = "";
    }
    world.nodes.delete(id);
  }

  function postorder(id) {
    const children = world.order.filter((item) => world.nodes.get(item).parentId === id);
    const ids = [];
    for (const child of children) ids.push(...postorder(child));
    ids.push(id);
    return ids;
  }

  function live(id) {
    return world.order.filter((item) => {
      const node = world.nodes.get(item);
      if (node.removing) return false;
      if (id === "") return node.parentId === "";
      let parent = node.parentId;
      while (parent !== "") {
        if (parent === id) return true;
        parent = world.nodes.get(parent).parentId;
      }
      return item === id;
    });
  }

  world.place = (spec, parentId = "") => attach(spec, parentId);

  world.uniqueId = () => {
    let id = "";
    do {
      world.serial += 1;
      id = `node-${world.serial}`;
    } while (world.nodes.has(id));
    return id;
  };

  world.remove = (id) => {
    nodeOrThrow(id, "remove");
    const ids = postorder(id);
    for (const item of ids) {
      const node = world.nodes.get(item);
      if (node === undefined || node.removing) continue;
      node.removing = true;
      const sources = node.components
        .filter((entry) => entry.type === "script" && entry.onDestroy !== undefined)
        .map((entry) => entry.onDestroy);
      if (sources.length === 0) sources.push("");
      sources.forEach((source, index) => {
        world.calls.push({
          source,
          drops: index === sources.length - 1,
          event: eventFor(world, "onDestroy", node.id),
        });
      });
    }
  };

  world.discard = (id) => {
    if (!world.nodes.has(id)) return;
    const ids = new Set(postorder(id));
    world.calls = world.calls.filter((call) => !ids.has(call.event.targetId));
    for (const item of ids) forget(item);
  };

  world.set = (id, fields) => {
    const node = nodeOrThrow(id, "set");
    requireObject(fields, "set requires an object.");
    if (Object.prototype.hasOwnProperty.call(fields, "parent")) {
      if (typeof fields.parent !== "string") throw new Error("parent must be a string.");
      const next = fields.parent;
      if (next !== node.parentId) {
        const moving = [node.id].concat(descendantIds(node.id));
        link({ id: node.id }, next);
        world.order = world.order.filter((item) => !moving.includes(item));
        node.parentId = next;
        for (const item of moving) insertOrder(item, world.nodes.get(item).parentId);
      }
    }
    for (const name of poseKeys) {
      if (Object.prototype.hasOwnProperty.call(fields, name)) {
        node.pose[name] = readPoseValue(name, fields[name]);
      }
    }
    const look = copyKnown(fields, lookKeys, readLookValue);
    if (Object.keys(look).length > 0) applyLook(node.components, look, false);
  };

  world.node = (id) => {
    const node = nodeOrThrow(id, "node");
    const pose = worldPose(node);
    const children = world.order.filter((item) => world.nodes.get(item).parentId === id && !world.nodes.get(item).removing);
    return {
      id: node.id,
      parent: node.parentId,
      children,
      ...node.pose,
      worldX: pose.x,
      worldY: pose.y,
      worldZ: pose.z,
      worldRotation: pose.rotation,
      worldRotationX: pose.rotationX,
      worldRotationY: pose.rotationY,
      worldRotationZ: pose.rotationZ,
      worldScaleX: pose.scaleX,
      worldScaleY: pose.scaleY,
      worldScaleZ: pose.scaleZ,
      components: node.components.map((item) => ({ ...item })),
    };
  };

  world.visual = (id) => {
    const node = nodeOrThrow(id, "get");
    const component = node.components.find((item) => item.type === "sprite" || item.type === "mesh");
    if (component === undefined) {
      throw new Error(`Graphics object '${id}' has no sprite or mesh.`);
    }
    const pose = worldPose(node);
    if (component.type === "sprite") {
      return {
        kind: "sprite",
        x: pose.x,
        y: pose.y,
        z: pose.z,
        width: component.width * pose.scaleX,
        height: component.height * pose.scaleY,
        rotation: pose.rotation,
        anchorX: component.anchorX,
        anchorY: component.anchorY,
        circle: component.circle,
        color: component.color,
        image: component.image,
      };
    }
    return {
      kind: "mesh",
      shape: component.shape,
      x: pose.x,
      y: pose.y,
      z: pose.z,
      width: component.width * pose.scaleX,
      height: component.height * pose.scaleY,
      depth: component.depth * pose.scaleZ,
      rotationX: pose.rotationX,
      rotationY: pose.rotationY,
      rotationZ: pose.rotationZ,
      color: component.color,
    };
  };

  world.visuals = () => world.order
    .filter((id) => !world.nodes.get(id).removing)
    .flatMap((id) => {
      const node = world.nodes.get(id);
      const pose = worldPose(node);
      const pictures = node.components.filter((item) => item.type === "sprite" || item.type === "mesh");
      return pictures.map((component, index) => {
        const visual = component.type === "sprite"
          ? {
            kind: "sprite",
            x: pose.x,
            y: pose.y,
            z: pose.z,
            width: component.width * pose.scaleX,
            height: component.height * pose.scaleY,
            rotation: pose.rotation,
            anchorX: component.anchorX,
            anchorY: component.anchorY,
            circle: component.circle,
            color: component.color,
            image: component.image,
          }
          : {
            kind: "mesh",
            shape: component.shape,
            x: pose.x,
            y: pose.y,
            z: pose.z,
            width: component.width * pose.scaleX,
            height: component.height * pose.scaleY,
            depth: component.depth * pose.scaleZ,
            rotationX: pose.rotationX,
            rotationY: pose.rotationY,
            rotationZ: pose.rotationZ,
            color: component.color,
          };
        visual.id = pictures.length === 1 ? id : `${id}#${index}`;
        return visual;
      });
    });

  world.cameras = () => {
    if (world.cameraOverride !== null) return [{ ...world.cameraOverride }];
    const found = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing) continue;
      const camera = node.components.find((item) => item.type === "camera");
      if (camera === undefined) continue;
      const pose = worldPose(node);
      found.push({
        x: pose.x,
        y: pose.y,
        z: pose.z,
        targetX: camera.targetX,
        targetY: camera.targetY,
        targetZ: camera.targetZ,
        fov: camera.fov,
      });
      break;
    }
    return found;
  };

  world.setCamera = (fields) => {
    requireObject(fields, "camera requires an object.");
    const next = world.cameraOverride === null
      ? { x: 0, y: 1.2, z: 3.4, targetX: 0, targetY: 0, targetZ: 0, fov: 45 }
      : { ...world.cameraOverride };
    for (const name of ["x", "y", "z", "targetX", "targetY", "targetZ", "fov"]) {
      if (Object.prototype.hasOwnProperty.call(fields, name)) next[name] = finite(fields[name], name);
    }
    if (!(next.fov > 0 && next.fov < 180)) {
      throw new Error("fov must be between 0 and 180 degrees.");
    }
    world.cameraOverride = next;
  };

  world.setPause = (paused) => {
    if (typeof paused !== "boolean") throw new Error("setPause requires a boolean.");
    world.paused = paused;
  };

  world.setTimeScale = (scale) => {
    const number = finite(scale, "timeScale");
    if (number < 0) throw new Error("timeScale must be a finite number of 0 or more.");
    world.timeScale = number;
  };

  world.timeValue = () => world.time;
  world.isPaused = () => world.paused;

  world.beginFrame = (dt) => {
    const step = finite(dt, "dt");
    if (step < 0) throw new Error("dt must be a finite number of 0 or more.");
    if (world.paused) return;
    const scaled = Math.min(step, MAX_FRAME_DT) * world.timeScale;
    world.time += scaled;
    world.frameDt = scaled;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || node.started) continue;
      queue(node, "start");
      node.started = true;
    }
  };

  world.queuePhase = (type) => {
    if (world.paused) return;
    if (type !== "update" && type !== "lateUpdate") {
      throw new Error(`Unknown world phase '${type}'.`);
    }
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (!node.removing && node.started) queue(node, type);
    }
  };

  world.drain = (invoke) => {
    if (world.draining) return;
    if (typeof invoke !== "function") throw new Error("drain requires a function.");
    world.draining = true;
    let count = 0;
    try {
      while (world.calls.length > 0) {
        count += 1;
        if (count > CALL_LIMIT) throw new Error("A world script is still creating objects.");
        const call = world.calls.shift();
        try {
          if (call.source !== "") invoke(call);
        } finally {
          if (call.drops) forget(call.event.targetId);
        }
      }
    } finally {
      world.draining = false;
    }
  };

  world.hasMotion = () => world.order.some((id) => {
    const node = world.nodes.get(id);
    if (node.removing) return false;
    const scripts = node.components.filter((item) => item.type === "script");
    return scripts.some((script) => (
      !node.started || script.update !== undefined || script.lateUpdate !== undefined
    ));
  });

  world.liveIds = () => live("");
  return world;
}

export function resolveComponentPath(basePath, relativePath) {
  return resolveResourcePath(basePath, relativePath);
}

export function projectPath(relativePath) {
  return normalizeResourcePath(relativePath);
}
