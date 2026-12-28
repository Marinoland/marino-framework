/* A graphics control owns one world. The control can fill the window or sit
 * in a panel. JSON placements and component files describe the nodes.
 * JavaScript actions use the same { function } shape as a button action.
 * Later component types register with registerComponent.
 *
 * Renderers walk world.drawList(). Meshes draw first with depth on, then
 * sprites with depth off. Sprites sort by sortingLayer, then order, then
 * scene order. A lower value draws first. */

import { normalizeResourcePath, resolveResourcePath } from "./resource-codec.js";
import {
  collectLights,
  decodeMesh,
  emitParticles,
  fogFactor,
  followAxes,
  gridPath,
  groupMeshCalls,
  insetCanvas,
  layerVisible,
  layoutRect,
  lightDirection,
  loadMaterial,
  logLine,
  moveCharacter,
  navQuery,
  overlap2d,
  parallaxShift,
  planShadowPasses,
  pushTrail,
  raycast2d,
  shapeMessage,
  sortMeshDraws,
  spriteBatches,
  stepBodies,
  stepEmitter,
  tileBoxes,
  tileCoord,
  tileSprites,
  timelineCrossings,
  bakeNav,
} from "./world-sim.js";
import {
  createReplication,
  layoutText,
  litSpriteColor,
  lodMesh,
  move3d,
  raycast3d,
  solveIk2,
  stepBodies3d,
} from "./world-late.js";
import { advanceMixer, createMixer, playVoice, setMix } from "./sound-mixer.js";
/* The web build copies graphics-components.json beside this file and rewrites
 * this specifier to ./graphics-components.json. */
import componentSchema from "../../graphics-components.json" with { type: "json" };

export const MAX_FRAME_DT = 0.1;
const CALL_LIMIT = 10000;
const FIELD_KINDS = new Set([
  "number", "integer", "positive", "angle", "boolean", "color", "string", "enum", "action", "fields",
  "object", "list",
]);
const BUILTIN_TYPES = ["sprite", "mesh", "camera", "script"];

function schemaError(message) {
  throw new Error(`graphics-components.json: ${message}`);
}

function indexComponentSchema(schema) {
  if (schema === null || typeof schema !== "object" || !Array.isArray(schema.types)) {
    schemaError("types must be an array.");
  }
  const fieldsByType = new Map();
  const namesByType = new Map();
  const defaultsByType = new Map();
  const kindByName = new Map();
  const enumValues = new Map();
  for (const entry of schema.types) {
    if (entry === null || typeof entry !== "object" || typeof entry.type !== "string" || entry.type === "") {
      schemaError("each type needs a name.");
    }
    if (fieldsByType.has(entry.type)) schemaError(`type '${entry.type}' is listed twice.`);
    if (!Array.isArray(entry.fields)) schemaError(`type '${entry.type}' fields must be an array.`);
    const names = [];
    const defaults = {};
    for (const field of entry.fields) {
      if (field === null || typeof field !== "object" || typeof field.name !== "string" || field.name === "") {
        schemaError(`type '${entry.type}' has a field without a name.`);
      }
      if (!FIELD_KINDS.has(field.kind)) {
        schemaError(`field '${field.name}' kind '${field.kind}' is not a component kind.`);
      }
      if (names.includes(field.name)) schemaError(`type '${entry.type}' lists '${field.name}' twice.`);
      names.push(field.name);
      if (Object.prototype.hasOwnProperty.call(field, "default")) defaults[field.name] = field.default;
      /* Script order stays a number. Sprite order is an integer look field.
       * Camera depth is draw order. Mesh depth is a size. Canvas size is a
       * resolution object. Camera size stays a positive half-extent. */
      const skippedKind = (entry.type === "script" && field.name !== "enabled") ||
        (entry.type === "camera" && field.name === "depth") ||
        (entry.type === "canvas" && field.name === "size") ||
        (entry.type === "particles" && (field.name === "angle" || field.name === "max")) ||
        (entry.type === "ik2" && (field.name === "upper" || field.name === "lower" || field.name === "target"));
      if (!skippedKind) {
        const previous = kindByName.get(field.name);
        if (previous !== undefined && previous !== field.kind) {
          schemaError(`field '${field.name}' has two kinds.`);
        }
        kindByName.set(field.name, field.kind);
      }
      if (field.kind === "enum") {
        if (!Array.isArray(field.values) || field.values.length === 0 ||
            field.values.some((value) => typeof value !== "string")) {
          schemaError(`field '${field.name}' enum needs values.`);
        }
        const prior = enumValues.get(field.name);
        if (prior !== undefined && prior.join("\0") !== field.values.join("\0")) {
          schemaError(`field '${field.name}' enum values differ.`);
        }
        enumValues.set(field.name, field.values.slice());
      }
    }
    fieldsByType.set(entry.type, entry.fields);
    namesByType.set(entry.type, names);
    defaultsByType.set(entry.type, defaults);
  }
  if (BUILTIN_TYPES.some((type) => !fieldsByType.has(type))) {
    schemaError("types must include sprite, mesh, camera, and script.");
  }
  for (const field of fieldsByType.get("script")) {
    if (field.name === "enabled") {
      if (field.kind !== "boolean") schemaError("script field 'enabled' must be a boolean.");
      continue;
    }
    if (field.name === "fields") {
      if (field.kind !== "fields") schemaError("script field 'fields' must be fields.");
      continue;
    }
    if (field.name === "order") {
      if (field.kind !== "number") schemaError("script field 'order' must be a number.");
      continue;
    }
    if (field.kind !== "action") schemaError(`script field '${field.name}' must be an action.`);
  }
  const fov = fieldsByType.get("camera").find((field) => field.name === "fov");
  if (fov === undefined || fov.kind !== "angle") schemaError("camera fov must be an angle.");
  return { fieldsByType, namesByType, defaultsByType, kindByName, enumValues };
}

const componentFields = indexComponentSchema(componentSchema);

function namesFor(type) {
  return componentFields.namesByType.get(type);
}

const poseKeys = [
  "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
  "scaleX", "scaleY", "scaleZ",
];
const scaleKeys = ["scaleX", "scaleY", "scaleZ"];
const spriteKeys = namesFor("sprite");
const meshKeys = namesFor("mesh");
const lookKeyOrder = [
  "width", "height", "depth", "anchorX", "anchorY", "color", "circle", "image", "shape",
];
const lookKeySet = new Set(spriteKeys.concat(meshKeys));
lookKeySet.delete("enabled");
const lookKeys = lookKeyOrder.filter((name) => lookKeySet.has(name));
for (const name of lookKeySet) {
  if (!lookKeys.includes(name)) lookKeys.push(name);
}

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

function parseRgb(hex) {
  const body = String(hex).slice(1);
  return [
    parseInt(body.slice(0, 2), 16) / 255,
    parseInt(body.slice(2, 4), 16) / 255,
    parseInt(body.slice(4, 6), 16) / 255,
  ];
}

function formatRgb(rgb, hex) {
  const channel = (value) => {
    const byte = Math.round(Math.min(1, Math.max(0, value)) * 255);
    return byte.toString(16).padStart(2, "0");
  };
  const color = `#${channel(rgb[0])}${channel(rgb[1])}${channel(rgb[2])}`;
  if (typeof hex === "string" && hex.length === 9) return color + hex.slice(7).toLowerCase();
  return color;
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

function readTag(value) {
  if (typeof value !== "string") throw new Error("tag must be a string.");
  return value;
}

function readLayer(value) {
  if (typeof value !== "number" || !Number.isInteger(value) || value < 0 || value > 31) {
    throw new Error("layer must be an integer from 0 through 31.");
  }
  return value;
}

export function normalizeLayerNames(layers) {
  if (layers === undefined) {
    return Array.from({ length: 32 }, (_, index) => `Layer${index}`);
  }
  if (!Array.isArray(layers)) throw new Error("layers must be an array.");
  if (layers.length > 32) throw new Error("layers accepts at most 32 names.");
  const names = [];
  for (let index = 0; index < 32; index += 1) {
    if (index < layers.length) {
      const name = layers[index];
      if (typeof name !== "string") throw new Error(`layers[${index}] must be a string.`);
      names.push(name);
    } else {
      names.push(`Layer${index}`);
    }
  }
  return names;
}

function readLookValue(name, value) {
  if (name === "shape") {
    const message = shapeMessage(value);
    if (message !== "") throw new Error(message);
    return value;
  }
  const kind = componentFields.kindByName.get(name);
  if (kind === "color") return hexColor(value);
  if (kind === "boolean") {
    if (typeof value !== "boolean") throw new Error(`${name} must be a boolean.`);
    return value;
  }
  if (kind === "string" || kind === "enum") {
    if (typeof value !== "string") throw new Error(`${name} must be a string.`);
    if (kind === "enum") {
      const allowed = componentFields.enumValues.get(name);
      if (!allowed.includes(value)) {
        throw new Error(`${name} must be ${allowed.map((item) => `"${item}"`).join(" or ")}.`);
      }
    }
    return value;
  }
  if (kind === "action") return actionSource(value, name);
  if (kind === "object") return readObjectField(name, value);
  if (kind === "list") return readListField(name, value);
  if (kind === "integer") {
    const whole = finite(value, name);
    if (!Number.isInteger(whole)) throw new Error(`${name} must be an integer.`);
    return whole;
  }
  const number = finite(value, name);
  if (kind === "positive") positive(number, name);
  if (kind === "angle" && !(number > 0 && number < 180)) {
    throw new Error(`${name} must be between 0 and 180 degrees.`);
  }
  return number;
}

function identityPose() {
  return {
    x: 0, y: 0, z: 0, rotation: 0, rotationX: 0, rotationY: 0, rotationZ: 0,
    scaleX: 1, scaleY: 1, scaleZ: 1,
  };
}

function actionSource(value, name) {
  if (typeof value === "string") {
    if (value.trim() === "") throw new Error(`${name}.function must be a non-empty string.`);
    return value;
  }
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

function fieldMessage(name) {
  return `script field '${name}' must be a number, string, boolean, or an array of those.`;
}

function readFieldValue(value, name) {
  if (typeof value === "number") {
    if (!Number.isFinite(value)) throw new Error(fieldMessage(name));
    return value;
  }
  if (typeof value === "string" || typeof value === "boolean") return value;
  if (Array.isArray(value)) {
    return value.map((item) => {
      if (typeof item === "number") {
        if (!Number.isFinite(item)) throw new Error(fieldMessage(name));
        return item;
      }
      if (typeof item === "string" || typeof item === "boolean") return item;
      throw new Error(fieldMessage(name));
    });
  }
  throw new Error(fieldMessage(name));
}

function readFields(source) {
  if (source === null || typeof source !== "object" || Array.isArray(source)) {
    throw new Error("fields must be an object.");
  }
  const stored = {};
  for (const key of Object.keys(source)) {
    if (key === "") throw new Error("script field name must be a non-empty string.");
    stored[key] = readFieldValue(source[key], key);
  }
  return stored;
}

function copyFieldValue(value) {
  return Array.isArray(value) ? value.slice() : value;
}

function copyFields(fields) {
  const copy = {};
  if (fields === undefined || fields === null) return copy;
  for (const key of Object.keys(fields)) copy[key] = copyFieldValue(fields[key]);
  return copy;
}

function cloneData(value) {
  if (Array.isArray(value)) return value.map((item) => cloneData(item));
  if (value !== null && typeof value === "object") {
    const copy = {};
    for (const key of Object.keys(value)) copy[key] = cloneData(value[key]);
    return copy;
  }
  return value;
}

function readSlice(value) {
  requireObject(value, "slice must be an object.");
  const stored = {};
  for (const name of ["left", "right", "top", "bottom"]) {
    if (!Object.prototype.hasOwnProperty.call(value, name)) throw new Error(`slice needs ${name}.`);
    const number = finite(value[name], `slice.${name}`);
    if (number < 0) throw new Error(`slice.${name} must be 0 or more.`);
    stored[name] = number;
  }
  return stored;
}

function readClips(value) {
  requireObject(value, "clips must be an object.");
  const stored = {};
  for (const key of Object.keys(value)) {
    if (typeof value[key] !== "string" || value[key] === "") throw new Error("a clip path must be a string.");
    stored[key] = value[key];
  }
  return stored;
}

function readParameters(value) {
  requireObject(value, "parameters must be an object.");
  const stored = {};
  for (const key of Object.keys(value)) {
    const item = requireObject(value[key], "a parameter must be an object.");
    if (item.kind !== "boolean" && item.kind !== "number" && item.kind !== "trigger") {
      throw new Error("a parameter kind must be boolean, number, or trigger.");
    }
    let storedValue = false;
    if (item.kind === "number") storedValue = finite(item.value === undefined ? 0 : item.value, key);
    else if (typeof item.value === "boolean") storedValue = item.value;
    stored[key] = { kind: item.kind, value: storedValue };
  }
  return stored;
}

function readBlend(value) {
  const blend = requireObject(value, "blend must be an object.");
  if (typeof blend.parameter !== "string" || blend.parameter === "") {
    throw new Error("blend needs a parameter.");
  }
  if (!Array.isArray(blend.clips) || blend.clips.length === 0) throw new Error("blend needs clips.");
  const clips = blend.clips.map((clip) => {
    requireObject(clip, "a blend clip must be an object.");
    if (typeof clip.clip !== "string" || clip.clip === "") throw new Error("a blend clip needs a clip.");
    return { clip: clip.clip, at: finite(clip.at, "at") };
  });
  clips.sort((left, right) => left.at - right.at);
  for (let index = 1; index < clips.length; index += 1) {
    if (clips[index].at === clips[index - 1].at) throw new Error("blend thresholds must be unique.");
  }
  return { parameter: blend.parameter, clips };
}

function readStates(value) {
  if (!Array.isArray(value)) throw new Error("states must be an array.");
  return value.map((item) => {
    requireObject(item, "a state must be an object.");
    if (typeof item.name !== "string" || item.name === "") throw new Error("a state needs a name.");
    const hasClip = typeof item.clip === "string" && item.clip !== "";
    const hasBlend = item.blend !== undefined && item.blend !== null;
    if (hasClip && hasBlend) throw new Error("a state cannot set clip and blend together.");
    if (!hasClip && !hasBlend) throw new Error("a state needs a clip.");
    const speed = item.speed === undefined ? 1 : finite(item.speed, "speed");
    const loop = item.loop === undefined ? true : item.loop;
    if (typeof loop !== "boolean") throw new Error("loop must be a boolean.");
    return {
      name: item.name,
      clip: hasClip ? item.clip : "",
      blend: hasBlend ? readBlend(item.blend) : null,
      speed,
      loop,
    };
  });
}

function readTransitions(value) {
  if (!Array.isArray(value)) throw new Error("transitions must be an array.");
  return value.map((item) => {
    requireObject(item, "a transition must be an object.");
    for (const name of ["from", "to", "parameter"]) {
      if (typeof item[name] !== "string" || item[name] === "") throw new Error(`a transition needs ${name}.`);
    }
    if (item.op !== "true" && item.op !== "false" && item.op !== "greater" && item.op !== "less") {
      throw new Error('a transition op must be "true", "false", "greater", or "less".');
    }
    const duration = item.duration === undefined ? 0 : finite(item.duration, "duration");
    if (duration < 0) throw new Error("duration must be 0 or more.");
    let compared = item.value === undefined ? false : item.value;
    if (item.op === "greater" || item.op === "less") compared = finite(compared, "value");
    return {
      from: item.from,
      to: item.to,
      parameter: item.parameter,
      op: item.op,
      value: compared,
      duration,
    };
  });
}

function readUnitPoint(value, name) {
  requireObject(value, `${name} must be an object.`);
  const x = finite(value.x === undefined ? 0 : value.x, `${name}.x`);
  const y = finite(value.y === undefined ? 0 : value.y, `${name}.y`);
  if (name !== "pivot" && (x < 0 || x > 1 || y < 0 || y > 1)) {
    throw new Error(`${name} must be from 0 through 1.`);
  }
  return { x, y };
}

function readFractionRect(value) {
  requireObject(value, "rect must be an object.");
  return {
    x: value.x === undefined ? 0 : finite(value.x, "rect.x"),
    y: value.y === undefined ? 0 : finite(value.y, "rect.y"),
    width: value.width === undefined ? 1 : finite(value.width, "rect.width"),
    height: value.height === undefined ? 1 : finite(value.height, "rect.height"),
  };
}

function readSizeObject(value) {
  requireObject(value, "size must be an object.");
  return {
    width: positive(finite(value.width, "size.width"), "size.width"),
    height: positive(finite(value.height, "size.height"), "size.height"),
  };
}

function readObjectField(name, value) {
  if (name === "slice") return readSlice(value);
  if (name === "clips") return readClips(value);
  if (name === "parameters") return readParameters(value);
  if (name === "anchorMin" || name === "anchorMax" || name === "pivot") return readUnitPoint(value, name);
  if (name === "rect") return readFractionRect(value);
  if (name === "size") return readSizeObject(value);
  return requireObject(value, `${name} must be an object.`);
}

function readIkTarget(value) {
  if (value === undefined || value === null || value === "") return "";
  if (typeof value === "string") return value;
  requireObject(value, "target must be an id or a point.");
  return {
    x: finite(value.x === undefined ? 0 : value.x, "x"),
    y: finite(value.y === undefined ? 0 : value.y, "y"),
    z: finite(value.z === undefined ? 0 : value.z, "z"),
  };
}

function readListField(name, value) {
  if (name === "states") return readStates(value);
  if (name === "transitions") return readTransitions(value);
  if (!Array.isArray(value)) throw new Error(`${name} must be an array.`);
  return value;
}

function rejectTileSlice(component) {
  if (component.tile === true && component.slice) {
    throw new Error("sprite does not support tile and slice together.");
  }
}

function normalizeBuiltin(source) {
  const type = source.type;
  const names = namesFor(type);
  if (type === "script") {
    const stored = { type: "script", enabled: true, order: 0 };
    let found = false;
    for (const name of names) {
      if (name === "enabled") continue;
      if (!Object.prototype.hasOwnProperty.call(source, name)) continue;
      if (name === "fields") {
        stored.fields = readFields(source.fields);
        continue;
      }
      if (name === "order") {
        stored.order = finite(source.order, "order");
        continue;
      }
      stored[name] = actionSource(source[name], `script ${name}`);
      found = true;
    }
    for (const key of Object.keys(source)) {
      if (key === "type" || names.includes(key)) continue;
      if (/^on[A-Za-z][A-Za-z0-9]*$/.test(key)) {
        stored[key] = actionSource(source[key], `script ${key}`);
        found = true;
        continue;
      }
      throw new Error(`script does not support '${key}'.`);
    }
    if (Object.prototype.hasOwnProperty.call(source, "enabled")) {
      stored.enabled = readLookValue("enabled", source.enabled);
    }
    if (!found) throw new Error("script requires a lifecycle function.");
    return stored;
  }
  rejectUnknown(source, names, type);
  const stored = { type };
  const defaults = componentFields.defaultsByType.get(type);
  for (const name of Object.keys(defaults)) stored[name] = cloneData(defaults[name]);
  const readable = names.filter((name) => {
    if (type === "canvas" && name === "size") return false;
    if (type === "camera" && (name === "depth" || name === "near" || name === "far")) return false;
    if (type === "particles" && (name === "angle" || name === "max")) return false;
    if (type === "ik2" && (name === "upper" || name === "lower" || name === "target")) return false;
    if (type === "text" && (name === "anchorX" || name === "anchorY" || name === "size")) return false;
    return true;
  });
  Object.assign(stored, copyKnown(source, readable, readLookValue));
  if (type === "canvas" && Object.prototype.hasOwnProperty.call(source, "size")) {
    stored.size = readSizeObject(source.size);
  }
  if (type === "camera") {
    if (Object.prototype.hasOwnProperty.call(source, "near")) stored.near = finite(source.near, "near");
    if (Object.prototype.hasOwnProperty.call(source, "far")) stored.far = finite(source.far, "far");
    if (Object.prototype.hasOwnProperty.call(source, "depth")) {
      const depth = finite(source.depth, "depth");
      if (!Number.isInteger(depth)) throw new Error("depth must be an integer.");
      stored.depth = depth;
    }
    if (Object.prototype.hasOwnProperty.call(source, "rect")) stored.rect = readFractionRect(source.rect);
    else stored.rect = { x: 0, y: 0, width: 1, height: 1 };
    if (!(stored.near > 0) || !(stored.near < stored.far)) {
      throw new Error("near must be greater than 0 and less than far.");
    }
  }
  if (type === "audio") {
    if (stored.volume < 0 || stored.volume > 1) throw new Error("volume must be from 0 through 1.");
    if (stored.spatial < 0 || stored.spatial > 1) throw new Error("spatial must be from 0 through 1.");
  }
  if (type === "material2d" || type === "material3d") {
    if (stored.friction < 0 || stored.friction > 1) throw new Error("friction must be from 0 through 1.");
    if (stored.bounce < 0 || stored.bounce > 1) throw new Error("bounce must be from 0 through 1.");
  }
  if (type === "text") {
    if (Object.prototype.hasOwnProperty.call(source, "size") && source.size !== null) {
      stored.size = positive(finite(source.size, "size"), "size");
    } else stored.size = null;
    if (Object.prototype.hasOwnProperty.call(source, "anchorX")) stored.anchorX = finite(source.anchorX, "anchorX");
    if (Object.prototype.hasOwnProperty.call(source, "anchorY")) stored.anchorY = finite(source.anchorY, "anchorY");
  }
  if (type === "ik2") {
    const upper = source.upper === undefined ? "" : source.upper;
    const lower = source.lower === undefined ? "" : source.lower;
    if (typeof upper !== "string") throw new Error("upper must be a string.");
    if (typeof lower !== "string") throw new Error("lower must be a string.");
    stored.upper = upper;
    stored.lower = lower;
    stored.target = readIkTarget(source.target);
  }
  if (type === "lod") {
    if (!Array.isArray(stored.levels) || stored.levels.length === 0) throw new Error("lod needs levels.");
    stored.levels = stored.levels.map((level) => {
      requireObject(level, "a lod level must be an object.");
      if (typeof level.mesh !== "string" || level.mesh === "") throw new Error("a lod level needs a mesh.");
      return { mesh: level.mesh, distance: finite(level.distance, "distance") };
    });
    stored.levels.sort((left, right) => left.distance - right.distance);
  }
  if (type === "skin" && Array.isArray(stored.bones) && stored.bones.length > 64) {
    throw new Error(`Skin '${stored.mesh || ""}' exceeds 64 bones.`);
  }
  if (type === "sprite") rejectTileSlice(stored);
  if (type === "particles") {
    if (Object.prototype.hasOwnProperty.call(source, "angle")) stored.angle = finite(source.angle, "angle");
    else stored.angle = 0;
    if (Object.prototype.hasOwnProperty.call(source, "max")) {
      const max = finite(source.max, "max");
      if (!Number.isInteger(max)) throw new Error("max must be an integer.");
      stored.max = max;
    }
    if (!Number.isInteger(stored.max) || stored.max < 1 || stored.max > 1024) {
      throw new Error("max must be from 1 through 1024.");
    }
  }
  if (type === "tilemap") {
    positive(stored.columns, "columns");
    positive(stored.rows, "rows");
    if (!Number.isInteger(stored.columns) || !Number.isInteger(stored.rows)) {
      throw new Error("columns must be an integer.");
    }
    stored.data = (stored.data || []).map((item) => {
      const number = finite(item, "data");
      if (!Number.isInteger(number)) throw new Error("data must be integers.");
      return number;
    });
  }
  if (type === "line") {
    if (!Array.isArray(stored.points) || stored.points.length < 2) {
      throw new Error("line needs at least two points.");
    }
    stored.points = stored.points.map((point) => {
      requireObject(point, "a line point must be an object.");
      return {
        x: finite(point.x === undefined ? 0 : point.x, "x"),
        y: finite(point.y === undefined ? 0 : point.y, "y"),
        z: finite(point.z === undefined ? 0 : point.z, "z"),
      };
    });
  }
  if (type === "trail") positive(stored.length, "length");
  for (const field of componentFields.fieldsByType.get(type)) {
    if (field.kind !== "angle") continue;
    if (!(stored[field.name] > 0 && stored[field.name] < 180)) {
      throw new Error(`${field.name} must be between 0 and 180 degrees.`);
    }
  }
  return stored;
}

for (const type of componentFields.namesByType.keys()) registerComponent(type, normalizeBuiltin);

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
  let enabled = true;
  if (Object.prototype.hasOwnProperty.call(source, "enabled")) {
    if (typeof source.enabled !== "boolean") throw new Error("enabled must be a boolean.");
    enabled = source.enabled;
  }
  let tag = "";
  if (Object.prototype.hasOwnProperty.call(source, "tag")) tag = readTag(source.tag);
  let layer = 0;
  if (Object.prototype.hasOwnProperty.call(source, "layer")) layer = readLayer(source.layer);
  let persist = false;
  if (Object.prototype.hasOwnProperty.call(source, "persist")) {
    if (typeof source.persist !== "boolean") throw new Error("persist must be a boolean.");
    persist = source.persist;
  }
  let removed = [];
  if (Object.prototype.hasOwnProperty.call(source, "removed")) {
    if (!Array.isArray(source.removed) || source.removed.some((item) => typeof item !== "string")) {
      throw new Error("removed must be an array of ids.");
    }
    removed = source.removed.slice();
  }
  return {
    id,
    component,
    inline,
    parent,
    enabled,
    tag,
    layer,
    persist,
    removed,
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

function readCameraField(name, value) {
  if (name === "projection") {
    if (value !== "perspective" && value !== "orthographic") {
      throw new Error('projection must be "perspective" or "orthographic".');
    }
    return value;
  }
  const number = finite(value, name);
  if (name === "size") positive(number, name);
  if (name === "fov" && !(number > 0 && number < 180)) {
    throw new Error("fov must be between 0 and 180 degrees.");
  }
  return number;
}

function readFog(value) {
  const fog = requireObject(value, "fog must be an object.");
  const mode = fog.mode === undefined ? "linear" : fog.mode;
  if (mode !== "linear" && mode !== "exp") throw new Error('fog mode must be "linear" or "exp".');
  return {
    color: fog.color === undefined ? "#101418" : hexColor(fog.color),
    mode,
    start: fog.start === undefined ? 0 : finite(fog.start, "start"),
    end: fog.end === undefined ? 0 : finite(fog.end, "end"),
    density: fog.density === undefined ? 0 : finite(fog.density, "density"),
  };
}

function readSky(value) {
  if (typeof value === "string") return hexColor(value);
  const sky = requireObject(value, "sky must be a color or an object.");
  if (!Array.isArray(sky.faces) || sky.faces.length !== 6) {
    throw new Error("sky faces need six paths.");
  }
  return {
    faces: sky.faces.map((face) => {
      if (typeof face !== "string" || face === "") throw new Error("sky faces need six paths.");
      return face;
    }),
  };
}

export function defineScene(document) {
  requireObject(document, "Scene file must be an object.");
  let camera = null;
  if (document.camera !== undefined) {
    camera = copyKnown(
      requireObject(document.camera, "Scene camera must be an object."),
      ["x", "y", "z", "targetX", "targetY", "targetZ", "fov", "projection", "size"],
      readCameraField,
    );
  }
  const objects = document.objects === undefined ? [] : document.objects;
  if (!Array.isArray(objects)) throw new Error("Scene objects must be an array.");
  const fog = document.fog === undefined ? null : readFog(document.fog);
  const sky = document.sky === undefined ? null : readSky(document.sky);
  return { camera, objects: objects.map((item) => placementFrom(item, false)), fog, sky };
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
  if (sprite) rejectTileSlice(sprite);
}

function mergePose(base, extra) {
  return Object.assign(identityPose(), base, extra);
}

export function loadScene(document, scenePath, readText) {
  const scene = defineScene(document);
  const seen = new Set();
  const placements = scene.objects.map((placement) => realize(placement, scenePath, readText, [], seen, scenePath));
  return { camera: scene.camera, placements, fog: scene.fog, sky: scene.sky };
}

function realize(placement, basePath, readText, stack, seen, scenePath) {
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
  const hidden = new Set(placement.removed || []);
  const children = defined.children
    .filter((child) => !hidden.has(child.id))
    .map((child) => realize(child, childBase, readText, nestedStack, seen, scenePath))
    .concat(placement.children.map((child) => realize(child, basePath, readText, stack, seen, scenePath)));
  return {
    id: placement.id,
    parent: placement.parent,
    enabled: placement.enabled,
    tag: placement.tag,
    layer: placement.layer,
    persist: placement.persist === true,
    scene: typeof scenePath === "string" ? scenePath : "",
    base: true,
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
  return { x: x * c - y * s, y: x * s + y * c };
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

function readBroadcastExtra(extra) {
  if (extra === undefined || extra === null) return {};
  requireObject(extra, "broadcast extra must be an object.");
  const order = ["text", "value", "checked", "from", "index", "place"];
  const stored = {};
  for (const key of Object.keys(extra)) {
    if (!order.includes(key)) throw new Error(`broadcast field '${key}' is not an event field.`);
    stored[key] = readBroadcastValue(key, extra[key]);
  }
  const payload = {};
  for (const key of order) {
    if (Object.prototype.hasOwnProperty.call(stored, key)) payload[key] = stored[key];
  }
  return payload;
}

function readBroadcastValue(key, value) {
  if (key === "text" || key === "place") {
    if (typeof value !== "string") throw new Error(`${key} must be a string.`);
    return value;
  }
  if (key === "checked") {
    if (value !== null && typeof value !== "boolean") throw new Error("checked must be a boolean.");
    return value;
  }
  if (key === "from" || key === "index") {
    if (typeof value !== "number" || !Number.isInteger(value)) throw new Error(`${key} must be an integer.`);
    return value;
  }
  if (value === null || typeof value === "string" || typeof value === "boolean") return value;
  if (typeof value === "number" && Number.isFinite(value)) return value;
  throw new Error("value must be a number, string, boolean, or null.");
}

function eventFor(world, type, targetId) {
  return {
    type,
    targetId,
    view: world.viewId,
    time: world.time,
    dt: type === "fixedUpdate"
      ? world.fixedStep * world.timeScale
      : type === "update" || type === "lateUpdate" ? world.frameDt : 0,
    text: "",
    value: null,
    checked: null,
    from: -1,
    index: -1,
    place: "",
  };
}

function colorChannels(value) {
  if (typeof value !== "string") return null;
  const match = /^#([0-9a-fA-F]{6})([0-9a-fA-F]{2})?$/.exec(value);
  if (match === null) return null;
  const hex = match[1];
  return [
    Number.parseInt(hex.slice(0, 2), 16),
    Number.parseInt(hex.slice(2, 4), 16),
    Number.parseInt(hex.slice(4, 6), 16),
    match[2] === undefined ? 255 : Number.parseInt(match[2], 16),
  ];
}

function formatChannels(channels) {
  const parts = channels.map((channel) => {
    const byte = Math.round(Math.min(255, Math.max(0, channel)));
    return byte.toString(16).padStart(2, "0");
  });
  if (parts[3] === "ff") return `#${parts[0]}${parts[1]}${parts[2]}`;
  return `#${parts.join("")}`;
}

function sampleTrack(track, time) {
  const keys = track.keys;
  if (keys.length === 0) return undefined;
  if (time <= keys[0].time) return keys[0].value;
  let index = 0;
  while (index + 1 < keys.length && keys[index + 1].time <= time) index += 1;
  const left = keys[index];
  const right = keys[index + 1];
  if (right === undefined) return left.value;
  const stepped = typeof left.value === "boolean" ||
    (typeof left.value === "string" && colorChannels(left.value) === null);
  if (stepped) return time < right.time ? left.value : right.value;
  const span = right.time - left.time;
  const t = span === 0 ? 1 : (time - left.time) / span;
  const from = colorChannels(left.value);
  const to = colorChannels(right.value);
  if (from !== null && to !== null) {
    return formatChannels(from.map((channel, index) => channel + (to[index] - channel) * t));
  }
  if (typeof left.value === "number" && typeof right.value === "number") {
    return left.value + (right.value - left.value) * t;
  }
  return time < right.time ? left.value : right.value;
}

export function loadClip(document) {
  requireObject(document, "a clip must be an object.");
  const length = finite(document.length, "length");
  if (!(length > 0)) throw new Error("clip length must be greater than 0.");
  if (!Array.isArray(document.tracks)) throw new Error("clip tracks must be an array.");
  const tracks = document.tracks.map((track) => {
    requireObject(track, "a clip track must be an object.");
    if (typeof track.path !== "string" || track.path === "") throw new Error("a clip track needs a path.");
    if (!Array.isArray(track.keys)) throw new Error("clip keys must be an array.");
    const keys = track.keys.map((key) => {
      requireObject(key, "a clip key must be an object.");
      const time = finite(key.time, "time");
      if (time < 0 || time > length) throw new Error("a clip key is outside 0 through the length.");
      if (!Object.prototype.hasOwnProperty.call(key, "value")) throw new Error("a clip key needs a value.");
      return { time, value: key.value };
    });
    keys.sort((left, right) => left.time - right.time);
    return { path: track.path, keys };
  });
  const events = [];
  if (document.events !== undefined) {
    if (!Array.isArray(document.events)) throw new Error("clip events must be an array.");
    for (const event of document.events) {
      requireObject(event, "a clip event must be an object.");
      const time = finite(event.time, "time");
      if (time < 0 || time > length) throw new Error("a clip key is outside 0 through the length.");
      if (typeof event.function !== "string" || event.function.trim() === "") {
        throw new Error("a clip event needs a function.");
      }
      events.push({ time, function: event.function });
    }
  }
  events.sort((left, right) => left.time - right.time);
  return { length, tracks, events };
}

export function sampleClip(clip, time) {
  const loaded = loadClip(clip);
  const at = Math.min(loaded.length, Math.max(0, finite(time, "time")));
  const writes = [];
  for (const track of loaded.tracks) {
    const value = sampleTrack(track, at);
    if (value !== undefined) writes.push({ path: track.path, value });
  }
  return writes;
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
    fixedStep: 0.02,
    accumulator: 0,
    alphaValue: 0,
    cameraOverride: null,
    serial: 0,
    timers: [],
    timerSerial: 0,
    spriteRects: new Map(),
    fonts: new Map(),
    replication: createReplication(),
    clips: new Map(),
    pointers: new Map(),
    clipReader: null,
    mixer: createMixer(44100),
    gravity: null,
    physicsMatrix: null,
    contacts: new Set(),
    contacts3d: new Set(),
    logs: [],
    safeInsets: { left: 0, top: 0, right: 0, bottom: 0 },
    quality: { shadows: true },
    fog: null,
    sky: null,
    viewSize: { width: 0, height: 0 },
    meshes: new Map(),
    materials: new Map(),
    audioClips: new Map(),
    lightNote: false,
    tilesets: new Map(),
    timelines: new Map(),
    templates: new Map(),
    pools: new Map(),
    poolSerial: 0,
    navs: new Map(),
    lastFrameMs: 0,
    lastScriptMs: 0,
    lastFixedSteps: 0,
    fixedSteps: 0,
  };

  function texturePixels(image) {
    const raw = typeof image === "string" ? image : "";
    const hash = raw.indexOf("#");
    const path = hash >= 0 ? raw.slice(0, hash) : raw;
    const direct = world.spriteRects.get(path);
    if (direct && direct.texWidth > 0 && direct.texHeight > 0) return direct;
    const named = world.spriteRects.get(raw);
    if (named && named.texWidth > 0 && named.texHeight > 0) return named;
    return null;
  }

  function spriteWindow(image, frame) {
    const raw = typeof image === "string" ? image : "";
    const hash = raw.indexOf("#");
    const path = hash >= 0 ? raw.slice(0, hash) : raw;
    const named = typeof frame === "string" && frame !== "" ? frame : (hash >= 0 ? raw.slice(hash + 1) : "");
    if (named === "") return { u0: 0, v0: 0, u1: 1, v1: 1 };
    const rect = world.spriteRects.get(`${path}#${named}`) || world.spriteRects.get(raw);
    if (rect === undefined) throw new Error(`Sprite '${named}' was not found in '${path}'.`);
    return { u0: rect.u0, v0: rect.v0, u1: rect.u1, v1: rect.v1 };
  }

  function flipWindow(window, flipX, flipY) {
    const next = { u0: window.u0, v0: window.v0, u1: window.u1, v1: window.v1 };
    if (flipX) {
      const u0 = next.u0;
      next.u0 = next.u1;
      next.u1 = u0;
    }
    if (flipY) {
      const v0 = next.v0;
      next.v0 = next.v1;
      next.v1 = v0;
    }
    return next;
  }

  function tileWindow(window, width, height, pixels) {
    if (!pixels) return window;
    const spanU = Math.abs(window.u1 - window.u0);
    const spanV = Math.abs(window.v1 - window.v0);
    const frameW = spanU * pixels.texWidth;
    const frameH = spanV * pixels.texHeight;
    if (!(frameW > 0) || !(frameH > 0)) return window;
    const u0 = Math.min(window.u0, window.u1);
    const v0 = Math.min(window.v0, window.v1);
    return {
      u0,
      v0,
      u1: u0 + spanU * (width / frameW),
      v1: v0 + spanV * (height / frameH),
    };
  }

  function spriteRecord(pose, component, window, box) {
    return {
      kind: "sprite",
      x: box.x,
      y: box.y,
      z: pose.z,
      width: box.width,
      height: box.height,
      rotation: box.rotation,
      anchorX: box.anchorX,
      anchorY: box.anchorY,
      circle: component.circle === true,
      color: component.color,
      image: component.image,
      space: component.space === "world" ? "world" : "screen",
      tile: component.tile === true,
      u0: window.u0,
      v0: window.v0,
      u1: window.u1,
      v1: window.v1,
    };
  }

  function sliceRecords(pose, component) {
    const pixels = texturePixels(component.image);
    if (pixels === null) throw new Error("sprite slice needs a texture size.");
    const raw = spriteWindow(component.image, component.frame);
    const width = component.width * pose.scaleX;
    const height = component.height * pose.scaleY;
    const worldSpace = component.space === "world";
    let left = component.slice.left;
    let right = component.slice.right;
    let top = component.slice.top;
    let bottom = component.slice.bottom;
    if (left + right > width && left + right > 0) {
      const fit = width / (left + right);
      left *= fit;
      right *= fit;
    }
    if (top + bottom > height && top + bottom > 0) {
      const fit = height / (top + bottom);
      top *= fit;
      bottom *= fit;
    }
    const midW = Math.max(0, width - left - right);
    const midH = Math.max(0, height - top - bottom);
    const edgeX = pose.x - component.anchorX * width;
    const edgeY = worldSpace ? pose.y + component.anchorY * height : pose.y - component.anchorY * height;
    const columns = [left / 2, left + midW / 2, left + midW + right / 2];
    const rows = [top / 2, top + midH / 2, top + midH + bottom / 2];
    const columnWidth = [left, midW, right];
    const rowHeight = [top, midH, bottom];
    const uSpan = raw.u1 - raw.u0;
    const vSpan = raw.v1 - raw.v0;
    const uLeft = raw.u0 + (component.slice.left / pixels.texWidth) * uSpan;
    const uRight = raw.u1 - (component.slice.right / pixels.texWidth) * uSpan;
    const vTop = raw.v0 + (component.slice.top / pixels.texHeight) * vSpan;
    const vBottom = raw.v1 - (component.slice.bottom / pixels.texHeight) * vSpan;
    const uCols = [[raw.u0, uLeft], [uLeft, uRight], [uRight, raw.u1]];
    const vRows = [[raw.v0, vTop], [vTop, vBottom], [vBottom, raw.v1]];
    const spin = worldSpace ? pose.rotationZ : pose.rotation;
    const records = [];
    for (let row = 0; row < 3; row += 1) {
      for (let column = 0; column < 3; column += 1) {
        const localX = edgeX + columns[column];
        const localY = worldSpace ? edgeY - rows[row] : edgeY + rows[row];
        const turned = rotate2(localX - pose.x, localY - pose.y, spin);
        let uv = { u0: uCols[column][0], v0: vRows[row][0], u1: uCols[column][1], v1: vRows[row][1] };
        uv = flipWindow(uv, component.flipX === true, component.flipY === true);
        const record = spriteRecord(pose, component, uv, {
          x: pose.x + turned.x,
          y: pose.y + turned.y,
          width: columnWidth[column],
          height: rowHeight[row],
          rotation: spin,
          anchorX: 0.5,
          anchorY: 0.5,
        });
        record.part = row * 3 + column;
        record.tile = false;
        record.sliced = true;
        records.push(record);
      }
    }
    return records;
  }

  function spriteVisual(pose, component) {
    rejectTileSlice(component);
    const width = component.width * pose.scaleX;
    const height = component.height * pose.scaleY;
    let window = spriteWindow(component.image, component.frame);
    if (component.tile === true) window = tileWindow(window, width, height, texturePixels(component.image));
    window = flipWindow(window, component.flipX === true, component.flipY === true);
    const worldSpace = component.space === "world";
    return spriteRecord(pose, component, window, {
      x: pose.x,
      y: pose.y,
      width,
      height,
      rotation: worldSpace ? pose.rotationZ : pose.rotation,
      anchorX: component.anchorX,
      anchorY: component.anchorY,
    });
  }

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
      if (current.components.some((item) => item.type === "mesh" || item.type === "skin")) return true;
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

  function scriptEnabled(script) {
    return script.enabled !== false;
  }

  function active(node) {
    let current = node;
    while (current !== null) {
      if (current.enabled === false) return false;
      current = current.parentId === "" ? null : world.nodes.get(current.parentId) ?? null;
    }
    return true;
  }

  function scriptOrder(node) {
    const scripts = [];
    node.components.forEach((script, index) => {
      if (script.type === "script") scripts.push({ script, index });
    });
    scripts.sort((left, right) => {
      const delta = (left.script.order ?? 0) - (right.script.order ?? 0);
      return delta !== 0 ? delta : left.index - right.index;
    });
    return scripts;
  }

  function queue(node, type) {
    for (const { script } of scriptOrder(node)) {
      if (!scriptEnabled(script) || script[type] === undefined) continue;
      if (type === "start" && script.started) continue;
      if ((type === "update" || type === "lateUpdate" || type === "fixedUpdate") && !script.started) continue;
      pushCall(script, script[type], type, node.id, false);
    }
  }

  function subtreeIds(id) {
    return [id].concat(descendantIds(id)).filter((item) => {
      const current = world.nodes.get(item);
      return current !== undefined && !current.removing;
    });
  }

  function prepareComponent(item) {
    const copy = { ...normalizeComponent(item) };
    if (copy.type === "script") copy.started = false;
    if (copy.type === "animator") {
      copy.state = "";
      copy.time = 0;
      copy.playing = false;
    }
    return copy;
  }

  function componentCopy(item, index) {
    const copy = { ...item };
    delete copy.started;
    delete copy.playing;
    delete copy.drive;
    delete copy.vx;
    delete copy.vy;
    delete copy.av;
    delete copy.fx;
    delete copy.fy;
    delete copy.torque;
    delete copy.previous;
    delete copy.alive;
    delete copy.credit;
    delete copy.samples;
    delete copy.clock;
    delete copy.timelinePlaying;
    delete copy.followVelocity;
    delete copy.vz;
    delete copy.fall;
    if (copy.fields !== undefined) copy.fields = copyFields(copy.fields);
    if (index !== undefined) copy.index = index;
    return copy;
  }

  function pushCall(script, source, type, id, drops) {
    const event = eventFor(world, type, id);
    event.fields = copyFields(script === undefined ? undefined : script.fields);
    world.calls.push({ source, drops, event });
  }

  function scriptAt(node, index, label) {
    if (typeof index !== "number" || !Number.isInteger(index)) {
      throw new Error(`${label} requires a component index.`);
    }
    if (index < 0 || index >= node.components.length) {
      throw new Error(`Component index ${index} is out of range.`);
    }
    const component = node.components[index];
    if (component.type !== "script") throw new Error("component is not a script.");
    return component;
  }

  function requireFieldName(name) {
    if (typeof name !== "string" || name === "") {
      throw new Error("script field name must be a non-empty string.");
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
      enabled: spec.enabled !== false,
      tag: spec.tag === undefined ? "" : readTag(spec.tag),
      layer: spec.layer === undefined ? 0 : readLayer(spec.layer),
      scene: typeof spec.scene === "string" ? spec.scene : "",
      persist: spec.persist === true,
      base: spec.base !== false,
      pose: mergePose(spec.pose, {}),
      components: spec.components.map((item) => prepareComponent(item)),
      awake: false,
      started: false,
      removing: false,
    };
    world.nodes.set(node.id, node);
    try {
      link(node, parentId || spec.parent || "");
      fillShapes(node);
    } catch (error) {
      world.nodes.delete(node.id);
      throw error;
    }
    insertOrder(node.id, node.parentId);
    queue(node, "awake");
    if (active(node)) queue(node, "onEnable");
    node.awake = true;
    playAwakeAudio(node);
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
      const scripts = scriptOrder(node).map((item) => item.script).filter(scriptEnabled);
      if (active(node)) {
        for (const entry of scripts) {
          if (entry.onDisable !== undefined) {
            pushCall(entry, entry.onDisable, "onDisable", node.id, false);
          }
        }
      }
      const destroying = scripts.filter((entry) => entry.onDestroy !== undefined);
      if (destroying.length === 0) pushCall(undefined, "", "onDestroy", node.id, true);
      destroying.forEach((entry, index) => {
        pushCall(entry, entry.onDestroy, "onDestroy", node.id, index === destroying.length - 1);
      });
    }
  };

  world.discard = (id) => {
    if (!world.nodes.has(id)) return;
    const ids = new Set(postorder(id));
    world.calls = world.calls.filter((call) => !ids.has(call.event.targetId));
    for (const item of ids) forget(item);
  };

  function inverseRotate2(x, y, degrees) {
    const angle = radians(degrees);
    const c = Math.cos(angle);
    const s = Math.sin(angle);
    return { x: c * x + s * y, y: -s * x + c * y };
  }

  function inverseEuler(x, y, z, rx, ry, rz) {
    let point = { x, y, z };
    if (rx) {
      const angle = radians(-rx);
      const c = Math.cos(angle);
      const s = Math.sin(angle);
      const nextY = point.y * c - point.z * s;
      const nextZ = point.y * s + point.z * c;
      point = { x: point.x, y: nextY, z: nextZ };
    }
    if (ry) {
      const angle = radians(-ry);
      const c = Math.cos(angle);
      const s = Math.sin(angle);
      const nextX = point.x * c + point.z * s;
      const nextZ = -point.x * s + point.z * c;
      point = { x: nextX, y: point.y, z: nextZ };
    }
    if (rz) {
      const angle = radians(-rz);
      const c = Math.cos(angle);
      const s = Math.sin(angle);
      const nextX = point.x * c - point.y * s;
      const nextY = point.x * s + point.y * c;
      point = { x: nextX, y: nextY, z: point.z };
    }
    return point;
  }

  function solveLocal(held, parent, space3d) {
    const scaleX = held.scaleX / parent.scaleX;
    const scaleY = held.scaleY / parent.scaleY;
    const scaleZ = held.scaleZ / parent.scaleZ;
    positive(scaleX, "scaleX");
    positive(scaleY, "scaleY");
    positive(scaleZ, "scaleZ");
    const undone = space3d
      ? inverseEuler(held.x - parent.x, held.y - parent.y, held.z - parent.z, parent.rotationX, parent.rotationY, parent.rotationZ)
      : { ...inverseRotate2(held.x - parent.x, held.y - parent.y, parent.rotation), z: held.z - parent.z };
    return {
      x: undone.x / parent.scaleX,
      y: undone.y / parent.scaleY,
      z: undone.z / parent.scaleZ,
      rotation: held.rotation - parent.rotation,
      rotationX: held.rotationX - parent.rotationX,
      rotationY: held.rotationY - parent.rotationY,
      rotationZ: held.rotationZ - parent.rotationZ,
      scaleX,
      scaleY,
      scaleZ,
    };
  }

  world.set = (id, fields) => {
    const node = nodeOrThrow(id, "set");
    requireObject(fields, "set requires an object.");
    const keepWorld = Object.prototype.hasOwnProperty.call(fields, "keepWorld") && fields.keepWorld === true;
    if (Object.prototype.hasOwnProperty.call(fields, "keepWorld") && typeof fields.keepWorld !== "boolean") {
      throw new Error("keepWorld must be a boolean.");
    }
    if (keepWorld && !Object.prototype.hasOwnProperty.call(fields, "parent")) {
      throw new Error("keepWorld requires parent.");
    }
    const held = keepWorld ? worldPose(node) : null;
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
    if (keepWorld) {
      const parent = node.parentId === "" ? undefined : world.nodes.get(node.parentId);
      const local = parent === undefined ? held : solveLocal(held, worldPose(parent), isSpace3d(parent));
      for (const name of poseKeys) node.pose[name] = local[name];
    }
    for (const name of poseKeys) {
      if (Object.prototype.hasOwnProperty.call(fields, name)) {
        node.pose[name] = readPoseValue(name, fields[name]);
      }
    }
    if (Object.prototype.hasOwnProperty.call(fields, "enabled")) {
      if (typeof fields.enabled !== "boolean") throw new Error("enabled must be a boolean.");
      const was = node.enabled !== false;
      const next = fields.enabled;
      if (was && !next) {
        const ids = subtreeIds(node.id).filter((item) => active(world.nodes.get(item)));
        node.enabled = false;
        for (const item of ids) queue(world.nodes.get(item), "onDisable");
      } else if (!was && next) {
        node.enabled = true;
        for (const item of subtreeIds(node.id)) {
          const current = world.nodes.get(item);
          if (active(current)) queue(current, "onEnable");
        }
      } else {
        node.enabled = next;
      }
    }
    if (Object.prototype.hasOwnProperty.call(fields, "text")) {
      const text = node.components.find((item) => item.type === "text");
      if (text !== undefined) {
        if (typeof fields.text !== "string") throw new Error("text must be a string.");
        text.text = fields.text;
      }
    }
    if (Object.prototype.hasOwnProperty.call(fields, "tag")) node.tag = readTag(fields.tag);
    if (Object.prototype.hasOwnProperty.call(fields, "layer")) node.layer = readLayer(fields.layer);
    const look = copyKnown(fields, lookKeys, readLookValue);
    if (Object.keys(look).length > 0) applyLook(node.components, look, false);
  };

  world.setComponentEnabled = (id, index, enabled) => {
    const node = nodeOrThrow(id, "setComponentEnabled");
    if (typeof enabled !== "boolean") throw new Error("setComponentEnabled requires a boolean.");
    if (typeof index !== "number" || !Number.isInteger(index)) {
      throw new Error("setComponentEnabled requires a component index.");
    }
    if (index < 0 || index >= node.components.length) {
      throw new Error(`Component index ${index} is out of range.`);
    }
    const component = node.components[index];
    const was = component.enabled !== false;
    component.enabled = enabled;
    if (was === enabled || component.type !== "script" || !active(node)) return;
    if (was && component.onDisable !== undefined) {
      pushCall(component, component.onDisable, "onDisable", node.id, false);
    }
    if (!was && component.onEnable !== undefined) {
      pushCall(component, component.onEnable, "onEnable", node.id, false);
    }
  };

  world.addComponent = (id, source) => {
    const node = nodeOrThrow(id, "addComponent");
    const component = prepareComponent(normalizeComponent(source));
    node.components.push(component);
    try {
      fillShapes(node);
    } catch (error) {
      node.components.pop();
      throw error;
    }
    if (component.type === "audio" && component.playOnAwake === true && active(node)) {
      startAudio(node, component);
    }
    if (component.type === "script" && scriptEnabled(component) && component.awake !== undefined) {
      pushCall(component, component.awake, "awake", node.id, false);
    }
    if (component.type === "script" && scriptEnabled(component) && active(node) && component.onEnable !== undefined) {
      pushCall(component, component.onEnable, "onEnable", node.id, false);
    }
    return node.components.length - 1;
  };

  world.removeComponent = (id, index) => {
    const node = nodeOrThrow(id, "removeComponent");
    if (typeof index !== "number" || !Number.isInteger(index)) {
      throw new Error("removeComponent requires a component index.");
    }
    if (index < 0 || index >= node.components.length) {
      throw new Error(`Component index ${index} is out of range.`);
    }
    const component = node.components[index];
    if (component.type === "script" && scriptEnabled(component) && active(node) && component.onDisable !== undefined) {
      pushCall(component, component.onDisable, "onDisable", node.id, false);
    }
    if (component.type === "script" && scriptEnabled(component) && component.onDestroy !== undefined) {
      pushCall(component, component.onDestroy, "onDestroy", node.id, false);
    }
    node.components.splice(index, 1);
  };

  world.components = (id, type) => {
    const node = nodeOrThrow(id, "components");
    if (typeof type !== "string") throw new Error("components requires a string.");
    if (registry.get(type) === undefined) throw new Error(`Unknown component type '${type}'.`);
    const found = [];
    node.components.forEach((item, index) => {
      if (item.type === type) found.push(componentCopy(item, index));
    });
    return found;
  };

  world.field = (id, index, name) => {
    const node = nodeOrThrow(id, "field");
    const script = scriptAt(node, index, "field");
    requireFieldName(name);
    if (script.fields === undefined || !Object.prototype.hasOwnProperty.call(script.fields, name)) {
      throw new Error(`script has no field '${name}'.`);
    }
    return copyFieldValue(script.fields[name]);
  };

  world.setField = (id, index, name, value) => {
    const node = nodeOrThrow(id, "setField");
    const script = scriptAt(node, index, "setField");
    requireFieldName(name);
    if (script.fields === undefined || !Object.prototype.hasOwnProperty.call(script.fields, name)) {
      throw new Error(`script has no field '${name}'.`);
    }
    script.fields[name] = readFieldValue(value, name);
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
      enabled: node.enabled !== false,
      active: active(node),
      tag: node.tag,
      layer: node.layer,
      scene: node.scene || "",
      components: node.components.map((item) => componentCopy(item)),
    };
  };

  world.defineFont = (path, document) => {
    requireObject(document, "a font must be an object.");
    world.fonts.set(path, document);
  };

  world.defineSprites = (table) => {
    world.spriteRects = new Map();
    if (table === undefined || table === null) return;
    requireObject(table, "sprites must be an object.");
    for (const key of Object.keys(table)) {
      const rect = table[key];
      requireObject(rect, "a sprite rect must be an object.");
      for (const name of ["u0", "v0", "u1", "v1"]) {
        if (typeof rect[name] !== "number" || !Number.isFinite(rect[name])) {
          throw new Error("a sprite rect needs u0, v0, u1, and v1.");
        }
      }
      const stored = {
        u0: rect.u0,
        v0: rect.v0,
        u1: rect.u1,
        v1: rect.v1,
      };
      if (typeof rect.texWidth === "number" && Number.isFinite(rect.texWidth)) stored.texWidth = rect.texWidth;
      if (typeof rect.texHeight === "number" && Number.isFinite(rect.texHeight)) stored.texHeight = rect.texHeight;
      world.spriteRects.set(key, stored);
    }
  };

  world.find = (id) => {
    if (typeof id !== "string" || id === "") return "";
    const node = world.nodes.get(id);
    if (node === undefined || node.removing) return "";
    return id;
  };

  world.findTag = (tag) => {
    const name = readTag(tag);
    const found = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || node.tag !== name) continue;
      found.push(id);
    }
    return found;
  };

  world.findLayer = (layer) => {
    const number = readLayer(layer);
    const found = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || node.layer !== number) continue;
      found.push(id);
    }
    return found;
  };

  world.broadcast = (name, extra) => {
    if (name !== "update" && name !== "lateUpdate" && name !== "fixedUpdate" &&
        !(typeof name === "string" && /^on[A-Za-z][A-Za-z0-9]*$/.test(name))) {
      throw new Error(`Unknown broadcast '${name}'.`);
    }
    const payload = readBroadcastExtra(extra);
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      for (const { script } of scriptOrder(node)) {
        if (!scriptEnabled(script) || script[name] === undefined) continue;
        if ((name === "update" || name === "lateUpdate" || name === "fixedUpdate") && !script.started) continue;
        if (world.calls.length >= CALL_LIMIT) throw new Error("Too many script calls.");
        pushCall(script, script[name], name, node.id, false);
        Object.assign(world.calls[world.calls.length - 1].event, payload);
      }
    }
  };

  world.visual = (id) => {
    const node = nodeOrThrow(id, "get");
    const component = node.components.find((item) => item.type === "sprite" || item.type === "mesh");
    if (component === undefined) {
      throw new Error(`Graphics object '${id}' has no sprite or mesh.`);
    }
    const pose = worldPose(node);
    if (component.type === "sprite") return spriteVisual(pose, component);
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

  function controlVisual(pose, component, color, box, part) {
    return {
      kind: "sprite",
      id: pose.id,
      part,
      x: box.x,
      y: box.y,
      z: pose.z,
      width: box.width,
      height: box.height,
      rotation: component.space === "world" ? pose.rotationZ : pose.rotation,
      anchorX: 0.5,
      anchorY: 0.5,
      circle: true,
      color,
      image: "",
      control: true,
      space: component.space === "world" ? "world" : "screen",
      tile: false,
      u0: 0,
      v0: 0,
      u1: 1,
      v1: 1,
    };
  }

  function controlDraws(node, pose) {
    const draws = [];
    node.components.forEach((component) => {
      if (component.enabled === false) return;
      if (component.type !== "stick" && component.type !== "touchButton") return;
      const radius = component.radius;
      const drive = component.drive;
      const knobX = component.type === "stick" && drive ? pose.x + drive.x * radius : pose.x;
      const knobY = component.type === "stick" && drive ? pose.y - drive.y * radius : pose.y;
      const base = controlVisual({ ...pose, id: node.id }, component, component.base, {
        x: pose.x,
        y: pose.y,
        width: radius * 2,
        height: radius * 2,
      }, 0);
      const knob = controlVisual({ ...pose, id: node.id }, component, component.knob, {
        x: knobX,
        y: knobY,
        width: radius,
        height: radius,
      }, 1);
      draws.push(base, knob);
    });
    return draws;
  }

  world.visuals = () => {
    const meshes = [];
    const sprites = [];
    const controls = [];
    let sceneIndex = 0;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const pose = worldPose(node);
      const pictures = node.components.filter((item) => item.type === "sprite" || item.type === "mesh");
      pictures.forEach((component, index) => {
        if (component.enabled === false) return;
        const visualId = pictures.length === 1 ? id : `${id}#${index}`;
        if (component.type === "sprite" && component.slice) {
          for (const part of sliceRecords(pose, component)) {
            part.id = visualId;
            sprites.push({
              visual: part,
              layer: component.sortingLayer,
              order: component.order,
              sceneIndex,
            });
            sceneIndex += 1;
          }
          return;
        }
        const laid = component.type === "sprite" ? layoutNode(node) : null;
        const drawPose = laid === null ? pose : { ...pose, x: laid.x, y: laid.y };
        const drawSprite = laid === null ? component : {
          ...component,
          width: laid.width,
          height: laid.height,
          anchorX: 0,
          anchorY: 0,
        };
        const visual = component.type === "sprite"
          ? spriteVisual(drawPose, drawSprite)
          : meshVisual(pose, component);
        visual.id = visualId;
        if (component.type === "sprite" && component.lit === true && component.space !== "screen") {
          visual.color = formatRgb(litSpriteColor(parseRgb(visual.color), litLights(), drawPose, "world"), visual.color);
        }
        if (component.type === "sprite") {
          sprites.push({
            visual,
            layer: component.sortingLayer,
            order: component.order,
            sceneIndex,
          });
        } else {
          meshes.push(visual);
        }
        sceneIndex += 1;
      });
      const text = node.components.find((item) => item.type === "text" && item.enabled !== false);
      if (text !== undefined) {
        const font = world.fonts.get(text.font);
        if (font !== undefined) {
          const glyphs = layoutText(text.text, font, text.size, text.align, text.anchorX, text.anchorY);
          glyphs.forEach((glyph, index) => {
            sprites.push({
              visual: {
                kind: "sprite",
                id: `${id}#glyph${index}`,
                x: pose.x + glyph.x,
                y: pose.y + glyph.y,
                z: pose.z,
                width: glyph.width,
                height: glyph.height,
                rotation: 0,
                anchorX: 0,
                anchorY: 0,
                circle: false,
                color: text.color,
                image: text.font,
                space: text.space === "world" ? "world" : "screen",
                tile: false,
                u0: glyph.u0,
                v0: glyph.v0,
                u1: glyph.u1,
                v1: glyph.v1,
              },
              layer: text.sortingLayer || 0,
              order: text.order || 0,
              sceneIndex,
            });
            sceneIndex += 1;
          });
        }
      }
      const lod = node.components.find((item) => item.type === "lod" && item.enabled !== false);
      if (lod !== undefined && Array.isArray(lod.levels) && lod.levels.length > 0) {
        const cam = cameraPoint();
        const distance = Math.hypot(pose.x - cam.x, pose.y - cam.y, pose.z - cam.z);
        const chosen = lodMesh(lod.levels, distance);
        const visual = meshVisual(pose, {
          type: "mesh",
          shape: "box",
          width: 1,
          height: 1,
          depth: 1,
          color: "#ffffff",
          mesh: chosen,
          material: "",
          enabled: true,
        });
        visual.id = `${id}#lod`;
        visual.mesh = chosen;
        meshes.push(visual);
      }
      const tilemap = node.components.find((item) => item.type === "tilemap" && item.enabled !== false);
      if (tilemap !== undefined) {
        for (const cell of tileSprites(tilemap)) {
          sprites.push({
            visual: {
              kind: "sprite",
              id: `${id}#${cell.column},${cell.row}`,
              x: pose.x + cell.x,
              y: pose.y + cell.y,
              z: pose.z,
              width: cell.width,
              height: cell.height,
              anchorX: 0,
              anchorY: 0,
              color: "#ffffff",
              image: "",
              frame: "",
              space: "world",
              tile: cell.tile,
            },
            layer: tilemap.sortingLayer || 0,
            order: tilemap.order || 0,
            sceneIndex,
          });
          sceneIndex += 1;
        }
      }
      const particles = node.components.find((item) => item.type === "particles" && item.enabled !== false);
      if (particles !== undefined) {
        for (const particle of particles.alive || []) {
          sprites.push({
            visual: {
              kind: "sprite",
              id,
              x: particle.x,
              y: particle.y,
              z: particle.z,
              width: particle.size,
              height: particle.size,
              anchorX: 0.5,
              anchorY: 0.5,
              color: particles.color,
              image: particles.image,
              frame: particles.frame,
              space: particles.space,
              billboard: particles.space === "world",
            },
            layer: particles.sortingLayer || 0,
            order: particles.order || 0,
            sceneIndex,
          });
          sceneIndex += 1;
        }
      }
      const trail = node.components.find((item) => item.type === "trail" && item.enabled !== false);
      if (trail !== undefined && Array.isArray(trail.samples) && trail.samples.length > 0) {
        controls.push({
          kind: "ribbon",
          id,
          width: trail.width,
          color: trail.color,
          points: trail.samples.map((sample) => ({ x: sample.x, y: sample.y, z: sample.z })),
        });
      }
      const line = node.components.find((item) => item.type === "line" && item.enabled !== false);
      if (line !== undefined) {
        controls.push({
          kind: "ribbon",
          id,
          width: line.width,
          color: line.color,
          points: line.points.map((point) => {
            const rotated = rotateEuler(
              { x: point.x * pose.scaleX, y: point.y * pose.scaleY, z: point.z * pose.scaleZ },
              pose.rotationX,
              pose.rotationY,
              pose.rotationZ,
            );
            return { x: pose.x + rotated.x, y: pose.y + rotated.y, z: pose.z + rotated.z };
          }),
        });
      }
      controls.push(...controlDraws(node, pose));
    }
    sprites.sort((left, right) => {
      if (left.layer !== right.layer) return left.layer - right.layer;
      if (left.order !== right.order) return left.order - right.order;
      return left.sceneIndex - right.sceneIndex;
    });
    noteLights();
    const camera = cameraPoint();
    return sortMeshDraws(meshes, camera).concat(sprites.map((item) => item.visual), controls);
  };

  world.drawList = () => world.visuals();

  function cameraRecord(pose, camera) {
    return {
      x: pose.x,
      y: pose.y,
      z: pose.z,
      targetX: camera.targetX,
      targetY: camera.targetY,
      targetZ: camera.targetZ,
      fov: camera.fov,
      projection: camera.projection === "orthographic" ? "orthographic" : "perspective",
      size: camera.size > 0 ? camera.size : 5,
    };
  }

  world.cameras = () => {
    if (world.cameraOverride !== null) {
      const camera = world.cameraOverride;
      return [cameraRecord(camera, {
        targetX: camera.targetX,
        targetY: camera.targetY,
        targetZ: camera.targetZ,
        fov: camera.fov,
        projection: camera.projection,
        size: camera.size,
      })];
    }
    const found = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const camera = node.components.find((item) => item.type === "camera" && item.enabled !== false);
      if (camera === undefined) continue;
      found.push(cameraRecord(worldPose(node), camera));
      break;
    }
    return found;
  };

  world.setCamera = (fields, replace) => {
    requireObject(fields, "camera requires an object.");
    const found = firstCameraNode();
    if (found !== null) {
      for (const name of ["x", "y", "z"]) {
        if (Object.prototype.hasOwnProperty.call(fields, name)) {
          found.node.pose[name] = readCameraField(name, fields[name]);
        }
      }
      for (const name of ["targetX", "targetY", "targetZ", "fov", "projection", "size"]) {
        if (Object.prototype.hasOwnProperty.call(fields, name)) found.camera[name] = readCameraField(name, fields[name]);
      }
      return;
    }
    const next = replace || world.cameraOverride === null
      ? {
        x: 0, y: 1.2, z: 3.4, targetX: 0, targetY: 0, targetZ: 0, fov: 45,
        projection: "perspective", size: 5,
      }
      : { ...world.cameraOverride };
    if (next.projection === undefined) next.projection = "perspective";
    if (!(next.size > 0)) next.size = 5;
    for (const name of ["x", "y", "z", "targetX", "targetY", "targetZ", "fov", "projection", "size"]) {
      if (Object.prototype.hasOwnProperty.call(fields, name)) next[name] = readCameraField(name, fields[name]);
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

  world.setFixedStep = (seconds) => {
    const number = finite(seconds, "fixed step");
    if (!(number > 0) || number > 0.1) {
      throw new Error("fixed step must be greater than 0 and at most 0.1.");
    }
    world.fixedStep = number;
  };

  world.alpha = () => world.alphaValue;

  function readDelay(seconds) {
    const number = finite(seconds, "seconds");
    if (!(number > 0)) throw new Error("seconds must be greater than 0.");
    return number;
  }

  function readTimerSource(source) {
    if (typeof source !== "string" || source.trim() === "") {
      throw new Error("source must be a non-empty string.");
    }
    return source;
  }

  function scheduleTimer(kind, seconds, source) {
    const delay = readDelay(seconds);
    const body = readTimerSource(source);
    world.timerSerial += 1;
    world.timers.push({
      id: world.timerSerial,
      kind,
      source: body,
      remaining: delay,
      interval: kind === "every" ? delay : 0,
    });
    return world.timerSerial;
  }

  world.after = (seconds, source) => scheduleTimer("after", seconds, source);
  world.every = (seconds, source) => scheduleTimer("every", seconds, source);

  world.cancel = (id) => {
    if (typeof id !== "number" || !Number.isInteger(id)) return;
    world.timers = world.timers.filter((timer) => timer.id !== id);
  };

  world.cancelTimers = () => {
    world.timers = [];
  };

  world.stepTimers = (invoke) => {
    if (world.paused) return;
    const fired = [];
    for (const timer of world.timers) {
      timer.remaining -= world.frameDt;
      let fires = 0;
      while (timer.remaining <= 1e-12 && fires < 4) {
        fires += 1;
        if (world.calls.length >= CALL_LIMIT) throw new Error("Too many script calls.");
        const event = eventFor(world, timer.kind, "");
        event.dt = world.frameDt;
        event.fields = {};
        world.calls.push({ source: timer.source, drops: false, timerId: timer.id, event });
        if (timer.kind === "after") {
          fired.push(timer.id);
          break;
        }
        timer.remaining += timer.interval;
      }
    }
    if (fired.length > 0) {
      world.timers = world.timers.filter((timer) => !fired.includes(timer.id));
    }
    if (typeof invoke === "function") world.drain(invoke);
  };

  world.stepFixed = (invoke) => {
    if (world.paused || world.timeScale === 0) return;
    const slice = world.fixedStep * world.timeScale;
    if (!(slice > 0)) return;
    world.accumulator += world.frameDt;
    const savedTime = world.time;
    const savedDt = world.frameDt;
    const base = savedTime - savedDt;
    let count = 0;
    while (world.accumulator + 1e-12 >= slice && count < 4) {
      world.accumulator -= slice;
      if (world.accumulator < 1e-12) world.accumulator = 0;
      count += 1;
      world.time = base + count * slice;
      world.queuePhase("fixedUpdate");
      if (typeof invoke === "function") world.drain(invoke);
      stepPhysics(slice);
      stepCharacters3d(slice);
      stepPhysics3d(slice);
      stepParticles(slice);
      if (world.replication.peers.length > 0) world.replication.publish();
      if (typeof invoke === "function") world.drain(invoke);
    }
    world.time = savedTime;
    world.frameDt = savedDt;
    world.alphaValue = world.accumulator / slice;
    world.fixedSteps += count;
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
      if (node.removing || !active(node)) continue;
      queue(node, "start");
      for (const script of node.components) {
        if (script.type === "script") script.started = true;
      }
      node.started = true;
    }
    advanceMixer(world.mixer, world.frameDt);
    placeVoices();
    world.lastFrameMs = world.frameDt * 1000;
    world.lastFixedSteps = world.fixedSteps;
    world.fixedSteps = 0;
  };

  world.queuePhase = (type) => {
    if (world.paused) return;
    if (type !== "update" && type !== "lateUpdate" && type !== "fixedUpdate") {
      throw new Error(`Unknown world phase '${type}'.`);
    }
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (!node.removing && node.started && active(node)) queue(node, type);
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

  function stampScene(spec, scene, base) {
    spec.scene = scene;
    spec.base = base;
    for (const child of spec.children ?? []) stampScene(child, scene, base);
  }

  function addedIds(before) {
    const fresh = [];
    for (const id of world.order) {
      if (!before.has(id)) fresh.push(id);
    }
    return fresh;
  }

  function rollbackAdded(before) {
    for (const id of addedIds(before)) world.discard(id);
  }

  function liveIds() {
    return world.order.filter((id) => {
      const node = world.nodes.get(id);
      return node !== undefined && !node.removing;
    });
  }

  function hasCamera() {
    if (world.cameraOverride !== null) return true;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      if (node.components.some((item) => item.type === "camera" && item.enabled !== false)) return true;
    }
    return false;
  }

  function placeLoaded(loaded, path, base) {
    const before = new Set(liveIds());
    const cameraBefore = hasCamera();
    try {
      for (const placement of loaded.placements) {
        stampScene(placement, path, base);
        world.place(placement);
      }
      if (loaded.camera !== null && loaded.camera !== undefined && (base || !cameraBefore)) {
        world.setCamera(loaded.camera, true);
      }
      if (base || world.fog === null) world.fog = loaded.fog === undefined ? world.fog : loaded.fog;
      if (base || world.sky === null) world.sky = loaded.sky === undefined ? world.sky : loaded.sky;
    } catch (error) {
      rollbackAdded(before);
      throw error;
    }
  }

  world.loadScene = (loaded, path, invoke) => {
    if (typeof path !== "string" || path === "") throw new Error("load requires a scene path.");
    requireObject(loaded, "load requires a scene.");
    const staying = new Set();
    for (const id of liveIds()) {
      if (world.nodes.get(id).persist) staying.add(id);
    }
    for (const id of staying) {
      const node = world.nodes.get(id);
      if (node.parentId !== "" && !staying.has(node.parentId)) world.set(id, { parent: "" });
    }
    const doomed = liveIds().filter((id) => !world.nodes.get(id).persist);
    for (const id of doomed) {
      const node = world.nodes.get(id);
      if (node !== undefined && !node.removing && node.parentId === "") world.remove(id);
    }
    for (const id of liveIds()) {
      if (!world.nodes.get(id).persist) world.remove(id);
    }
    if (typeof invoke === "function") world.drain(invoke);
    world.cancelTimers();
    world.pools = new Map();
    placeLoaded(loaded, path, true);
    if (typeof invoke === "function") world.drain(invoke);
  };

  world.addScene = (loaded, path) => {
    if (typeof path !== "string" || path === "") throw new Error("loadAdditive requires a scene path.");
    requireObject(loaded, "loadAdditive requires a scene.");
    placeLoaded(loaded, path, false);
  };

  world.unload = (path) => {
    if (typeof path !== "string" || path === "") throw new Error("unload requires a scene path.");
    const victims = liveIds().filter((id) => {
      const node = world.nodes.get(id);
      if (node.scene !== path) return false;
      if (node.persist && node.base) return false;
      return true;
    });
    const victimSet = new Set(victims);
    for (const id of victims) {
      const node = world.nodes.get(id);
      if (node === undefined || node.removing) continue;
      if (node.parentId !== "" && victimSet.has(node.parentId)) continue;
      world.remove(id);
    }
  };

  world.hasMotion = () => world.timers.length > 0 || world.order.some((id) => {
    const node = world.nodes.get(id);
    if (node.removing) return false;
    const scripts = node.components.filter((item) => item.type === "script");
    return scripts.some((script) => (
      !script.started || script.update !== undefined || script.lateUpdate !== undefined ||
      script.fixedUpdate !== undefined
    ));
  });

  world.liveIds = () => live("");

  world.defineClip = (path, document) => {
    if (typeof path !== "string" || path === "") throw new Error("Clip '' was not found.");
    const clip = loadClip(document);
    world.clips.set(path, clip);
    return clip;
  };

  function ensureClip(path) {
    if (world.clips.has(path)) return world.clips.get(path);
    if (typeof world.clipReader !== "function") throw new Error(`Clip '${path}' was not found.`);
    let text;
    try {
      text = world.clipReader(path);
    } catch (error) {
      throw new Error(`Clip '${path}' was not found.`);
    }
    let document = text;
    if (typeof text === "string") {
      try {
        document = JSON.parse(text);
      } catch (error) {
        throw new Error(`Clip '${path}' is not valid JSON.`);
      }
    }
    return world.defineClip(path, document);
  }

  function applyWrite(node, path, value) {
    if (path.startsWith("bone:")) {
      const rest = path.slice("bone:".length);
      const dot = rest.lastIndexOf(".");
      if (dot <= 0) throw new Error(`clip path '${path}' is not a pose or component field.`);
      const name = rest.slice(0, dot);
      const field = rest.slice(dot + 1);
      const bone = world.nodes.get(name);
      if (bone === undefined || !poseKeys.includes(field)) {
        throw new Error(`clip path '${path}' is not a pose or component field.`);
      }
      bone.pose[field] = readPoseValue(field, value);
      return;
    }
    if (poseKeys.includes(path)) {
      node.pose[path] = readPoseValue(path, value);
      return;
    }
    const dot = path.indexOf(".");
    if (dot <= 0) throw new Error(`clip path '${path}' is not a pose or component field.`);
    const head = path.slice(0, dot);
    const index = Number(head);
    if (!Number.isInteger(index) || String(index) !== head) {
      throw new Error(`clip path '${path}' is not a pose or component field.`);
    }
    const component = node.components[index];
    if (component === undefined) throw new Error(`clip path '${path}' is not a component.`);
    const rest = path.slice(dot + 1);
    if (rest.startsWith("fields.")) {
      const name = rest.slice("fields.".length);
      if (name === "" || component.type !== "script" || component.fields === undefined ||
          !Object.prototype.hasOwnProperty.call(component.fields, name)) {
        throw new Error(`script has no field '${name}'.`);
      }
      component.fields[name] = readFieldValue(value, name);
      return;
    }
    component[rest] = value;
  }

  world.applyWrites = (id, writes) => {
    const node = nodeOrThrow(id, "sample");
    for (const write of writes) applyWrite(node, write.path, write.value);
  };

  function pushClip(node, source, time) {
    if (world.calls.length >= CALL_LIMIT) throw new Error("Too many script calls.");
    pushCall({ fields: {} }, source, "clip", node.id, false);
    world.calls[world.calls.length - 1].event.value = time;
  }

  function animatorAt(node, index, label) {
    if (typeof index !== "number" || !Number.isInteger(index)) {
      throw new Error(`${label} requires a component index.`);
    }
    if (index < 0 || index >= node.components.length) {
      throw new Error(`Component index ${index} is out of range.`);
    }
    const component = node.components[index];
    if (component.type !== "animator") throw new Error("component is not an animator.");
    return component;
  }

  function parameterOf(animator, name) {
    if (typeof name !== "string" || name === "") throw new Error("Unknown parameter ''.");
    const parameter = animator.parameters[name];
    if (parameter === undefined) throw new Error(`Unknown parameter '${name}'.`);
    return parameter;
  }

  world.setParameter = (id, index, name, value) => {
    const animator = animatorAt(nodeOrThrow(id, "setParameter"), index, "setParameter");
    const parameter = parameterOf(animator, name);
    if (parameter.kind === "trigger") throw new Error(`trigger '${name}' is set with setTrigger.`);
    if (parameter.kind === "boolean") {
      if (typeof value !== "boolean") throw new Error(`${name} must be a boolean.`);
      parameter.value = value;
      return;
    }
    parameter.value = finite(value, name);
  };

  world.setTrigger = (id, index, name) => {
    const animator = animatorAt(nodeOrThrow(id, "setTrigger"), index, "setTrigger");
    const parameter = parameterOf(animator, name);
    if (parameter.kind !== "trigger") throw new Error(`parameter '${name}' is not a trigger.`);
    parameter.value = true;
  };

  world.animator = (id) => {
    const node = nodeOrThrow(id, "animator");
    const animator = node.components.find((item) => item.type === "animator");
    if (animator === undefined) throw new Error(`Graphics object '${id}' has no animator.`);
    return { state: animator.state || "", time: animator.time || 0 };
  };

  function transitionMatches(animator, transition) {
    if (transition.from !== animator.state) return false;
    const parameter = animator.parameters[transition.parameter];
    if (parameter === undefined) return false;
    if (transition.op === "true") return parameter.value === true;
    if (transition.op === "false") return parameter.value === false;
    if (transition.op === "greater") return typeof parameter.value === "number" && parameter.value > transition.value;
    if (transition.op === "less") return typeof parameter.value === "number" && parameter.value < transition.value;
    return false;
  }

  function enterState(animator, name) {
    if (!animator.states.some((state) => state.name === name)) {
      throw new Error(`Unknown animator state '${name}'.`);
    }
    animator.state = name;
    animator.time = 0;
    animator.playing = true;
  }

  function clipEvents(clip, from, to, forward) {
    const found = [];
    for (const event of clip.events) {
      if (forward) {
        if (event.time > from && event.time <= to) found.push(event);
      } else if (event.time >= to && event.time < from) {
        found.push(event);
      }
    }
    found.sort((left, right) => forward ? left.time - right.time : right.time - left.time);
    return found;
  }

  function playClip(node, animator, state, dt) {
    const clipName = timingClip(animator, state);
    const path = animator.clips[clipName];
    if (typeof path !== "string" || path === "") throw new Error(`Unknown clip '${clipName}'.`);
    const clip = ensureClip(path);
    const speed = state.speed;
    const loop = state.loop !== false;
    let time = animator.time || 0;
    let left = dt * speed;
    const forward = left >= 0;
    left = Math.abs(left);
    let guard = 0;
    while (left > 1e-12 && guard < 8) {
      guard += 1;
      if (forward) {
        const end = time + left;
        if (!loop || end < clip.length) {
          for (const event of clipEvents(clip, time, Math.min(end, clip.length), true)) {
            pushClip(node, event.function, event.time);
          }
          time = loop ? end : Math.min(end, clip.length);
          if (loop && time >= clip.length) {
            time -= clip.length;
            for (const event of clip.events) {
              if (event.time === 0) pushClip(node, event.function, 0);
            }
          }
          left = 0;
        } else {
          for (const event of clipEvents(clip, time, clip.length, true)) {
            pushClip(node, event.function, event.time);
          }
          left -= clip.length - time;
          time = 0;
          for (const event of clip.events) {
            if (event.time === 0) pushClip(node, event.function, 0);
          }
        }
      } else {
        const end = time - left;
        if (!loop || end > 0) {
          const stop = Math.max(end, 0);
          for (const event of clipEvents(clip, time, stop, false)) {
            pushClip(node, event.function, event.time);
          }
          time = loop ? end : stop;
          if (loop && time <= 0) {
            time += clip.length;
            for (const event of clip.events) {
              if (event.time === 0) pushClip(node, event.function, 0);
            }
          }
          left = 0;
        } else {
          for (const event of clipEvents(clip, time, 0, false)) {
            pushClip(node, event.function, event.time);
          }
          left -= time;
          time = clip.length;
        }
      }
    }
    if (loop) {
      if (time < 0) time = 0;
      if (time >= clip.length) time -= clip.length;
    }
    animator.time = time;
    if (state.blend) applyBlend(node, animator, state, time);
    else for (const write of sampleClip(clip, time)) applyWrite(node, write.path, write.value);
  }

  world.sampleAnimation = () => {
    if (world.paused) return;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      for (const animator of node.components) {
        if (animator.type !== "animator" || animator.enabled === false) continue;
        if (animator.playing !== true) {
          const start = animator.default || (animator.states[0] ? animator.states[0].name : "");
          if (start === "") continue;
          enterState(animator, start);
        }
        const transition = (animator.transitions || []).find((item) => transitionMatches(animator, item));
        if (transition !== undefined) {
          const parameter = animator.parameters[transition.parameter];
          enterState(animator, transition.to);
          if (parameter && parameter.kind === "trigger") parameter.value = false;
        }
        const state = animator.states.find((item) => item.name === animator.state);
        if (state === undefined) continue;
        playClip(node, animator, state, world.frameDt);
      }
    }
    solveWorldIk();
    applyParallax();
    stepTimelines();
  };

  function hitControl(x, y) {
    let found = null;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      node.components.forEach((component, index) => {
        if (component.enabled === false) return;
        if (component.type !== "stick" && component.type !== "touchButton") return;
        if (component.type === "stick" && component.space === "world") return;
        const pose = worldPose(node);
        const dx = x - pose.x;
        const dy = y - pose.y;
        if (dx * dx + dy * dy <= component.radius * component.radius) {
          found = { node, component, index, pose };
        }
      });
    }
    return found;
  }

  function driveControl(hit, x, y) {
    const component = hit.component;
    if (component.type === "touchButton") {
      component.drive = { value: 1 };
      return;
    }
    let axisX = (x - hit.pose.x) / component.radius;
    let axisY = (hit.pose.y - y) / component.radius;
    const length = Math.hypot(axisX, axisY);
    if (length > 1) {
      axisX /= length;
      axisY /= length;
    }
    component.drive = { x: axisX, y: axisY };
  }

  world.offerPointer = (event) => {
    if (event === null || typeof event !== "object") return false;
    const pointerId = event.pointerId;
    if (typeof pointerId !== "number" || !Number.isInteger(pointerId)) return false;
    const x = typeof event.x === "number" ? event.x : 0;
    const y = typeof event.y === "number" ? event.y : 0;
    if (event.type === "down") {
      const widget = frontWidget(x, y);
      if (widget !== null) {
        pressWidget(widget, x);
        if (widget.widget.blocks !== false) {
          world.pointers.set(pointerId, { nodeId: widget.node.id, kind: "hud" });
          return true;
        }
      }
      const hit = hitControl(x, y);
      if (hit === null) return false;
      world.pointers.set(pointerId, { nodeId: hit.node.id, index: hit.index });
      driveControl(hit, x, y);
      return true;
    }
    const tracked = world.pointers.get(pointerId);
    if (tracked === undefined) return false;
    if (tracked.kind === "hud") {
      const hudNode = world.nodes.get(tracked.nodeId);
      if (hudNode === undefined) {
        world.pointers.delete(pointerId);
        return true;
      }
      const widget = widgetOn(hudNode);
      const rect = layoutNode(hudNode);
      if (widget !== undefined && rect !== null && event.type === "move" && widget.type === "slider") {
        writeSlider(hudNode, widget, rect, x);
      }
      if (widget !== undefined && rect !== null && event.type === "up" && widget.type === "toggle" &&
          pointInRect(rect, x, y)) {
        widget.checked = widget.checked !== true;
        if (typeof widget.change === "string") {
          pushCall({ fields: {} }, widget.change, "change", hudNode.id, false);
          world.calls[world.calls.length - 1].event.value = widget.checked;
        }
      }
      if (event.type === "up" || event.type === "cancel") world.pointers.delete(pointerId);
      return true;
    }
    const node = world.nodes.get(tracked.nodeId);
    const component = node === undefined ? undefined : node.components[tracked.index];
    if (node === undefined || component === undefined) {
      world.pointers.delete(pointerId);
      return true;
    }
    if (event.type === "up" || event.type === "cancel") {
      delete component.drive;
      world.pointers.delete(pointerId);
      return true;
    }
    driveControl({ node, component, pose: worldPose(node) }, x, y);
    return true;
  };

  world.actionContribution = (name) => {
    let idle = null;
    let driven = null;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      for (const component of node.components) {
        if (component.enabled === false) continue;
        if (component.type !== "stick" && component.type !== "touchButton") continue;
        if (component.action !== name) continue;
        idle = component;
        if (component.drive) driven = component;
      }
    }
    const payload = (component, live) => {
      if (component.type === "stick") {
        return {
          active: live,
          kind: "axis2",
          x: live ? component.drive.x : 0,
          y: live ? component.drive.y : 0,
        };
      }
      return { active: live, kind: "button", value: live ? component.drive.value : 0 };
    };
    if (driven) return payload(driven, true);
    if (idle) return payload(idle, false);
    return null;
  };

  world.actionNames = () => {
    const names = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing) continue;
      for (const component of node.components) {
        if ((component.type === "stick" || component.type === "touchButton") &&
            typeof component.action === "string" && component.action !== "" && !names.includes(component.action)) {
          names.push(component.action);
        }
      }
    }
    return names;
  };

  function fillShapes(node) {
    const body = node.components.find((item) => item.type === "body2d");
    const body3 = node.components.find((item) => item.type === "body3d");
    if (body !== undefined && body3 !== undefined) {
      throw new Error(`Node '${node.id}' has both body2d and body3d.`);
    }
    const mesh3 = node.components.find((item) => item.type === "mesh3d");
    if (mesh3 !== undefined && (body3 === undefined || body3.motion !== "static")) {
      throw new Error("mesh3d requires a static body.");
    }
    if (body === undefined) return;
    const box = node.components.find((item) => item.type === "box2d");
    const circle = node.components.find((item) => item.type === "circle2d");
    if (box === undefined && circle === undefined) {
      throw new Error(`body2d '${node.id}' requires a box2d or circle2d.`);
    }
    const sprite = node.components.find((item) => item.type === "sprite");
    if (box !== undefined) {
      if (box.width === undefined) box.width = sprite === undefined ? 1 : sprite.width;
      if (box.height === undefined) box.height = sprite === undefined ? 1 : sprite.height;
    }
    if (circle !== undefined && circle.radius === undefined) {
      circle.radius = sprite === undefined ? 0.5 : Math.max(sprite.width, sprite.height) / 2;
    }
  }

  function audioBuffer(component, nodeId) {
    const named = world.audioClips.get(component.clip);
    if (named !== undefined) return { samples: named.samples, rate: named.rate, id: nodeId };
    return { samples: new Float32Array(100), rate: 100, id: nodeId };
  }

  function startAudio(node, component) {
    stopAudio(node.id);
    playVoice(world.mixer, audioBuffer(component, node.id), {
      volume: component.volume,
      pitch: component.pitch > 0 ? component.pitch : 1,
      loop: component.loop === true,
      group: component.group || "sfx",
      spatial: component.spatial || 0,
      reference: component.reference > 0 ? component.reference : 5,
    });
  }

  function stopAudio(nodeId) {
    for (const voice of world.mixer.voices) {
      if (voice.id !== nodeId) continue;
      voice.active = false;
      voice.samples = null;
      voice.cursor = 0;
      voice.id = "";
    }
  }

  function playAwakeAudio(node) {
    if (!active(node)) return;
    for (const component of node.components) {
      if (component.type === "audio" && component.enabled !== false && component.playOnAwake === true) {
        startAudio(node, component);
      }
    }
  }

  function listenerPoint() {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      if (node.components.some((item) => item.type === "listener" && item.enabled !== false)) {
        const pose = worldPose(node);
        return { x: pose.x, y: pose.y, z: pose.z };
      }
    }
    return cameraPoint();
  }

  function placeVoices() {
    const listener = listenerPoint();
    for (const voice of world.mixer.voices) {
      if (!voice.active || voice.id === "") continue;
      const node = world.nodes.get(voice.id);
      if (node === undefined) continue;
      const pose = worldPose(node);
      voice.distance = Math.hypot(pose.x - listener.x, pose.y - listener.y, (pose.z || 0) - (listener.z || 0));
      voice.pan = pose.x - listener.x;
      const audio = node.components.find((item) => item.type === "audio");
      if (audio !== undefined) {
        voice.spatial = audio.spatial || 0;
        voice.reference = audio.reference > 0 ? audio.reference : 5;
        voice.volume = audio.volume;
        voice.group = audio.group || "sfx";
      }
    }
  }

  world.audio = (id, action) => {
    const node = nodeOrThrow(id, "audio");
    const component = node.components.find((item) => item.type === "audio");
    if (component === undefined) throw new Error(`Graphics object '${id}' has no audio.`);
    if (action === "play") {
      startAudio(node, component);
      return;
    }
    if (action === "stop") {
      stopAudio(id);
      return;
    }
    throw new Error(`Unknown audio action '${action}'.`);
  };

  world.mix = (group, volume) => setMix(world.mixer, group, volume);

  world.defineAudio = (path, samples, rate) => {
    if (typeof path !== "string" || path === "") throw new Error("audio clip path must be a string.");
    world.audioClips.set(path, { samples, rate: rate > 0 ? rate : 44100 });
  };

  function collectBodies() {
    const bodies = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const body = node.components.find((item) => item.type === "body2d" && item.enabled !== false);
      if (body === undefined) continue;
      const box = node.components.find((item) => item.type === "box2d" && item.enabled !== false);
      const circle = node.components.find((item) => item.type === "circle2d" && item.enabled !== false);
      if (box === undefined && circle === undefined) continue;
      const sprite = node.components.find((item) => item.type === "sprite");
      const material = node.components.find((item) => item.type === "material2d" && item.enabled !== false);
      const character = node.components.find((item) => item.type === "character2d" && item.enabled !== false);
      const pose = worldPose(node);
      bodies.push({
        id: node.id,
        motion: character ? "kinematic" : body.motion,
        mass: body.mass > 0 ? body.mass : 1,
        gravityScale: body.gravityScale === undefined ? 1 : body.gravityScale,
        freezeRotation: body.freezeRotation === true,
        layer: node.layer || 0,
        space: sprite !== undefined && sprite.space === "screen" ? "screen" : "world",
        shape: circle !== undefined ? "circle" : "box",
        x: pose.x,
        y: pose.y,
        rotation: node.pose.rotation || 0,
        vx: body.vx || 0,
        vy: body.vy || 0,
        av: body.av || 0,
        fx: body.fx || 0,
        fy: body.fy || 0,
        torque: body.torque || 0,
        radius: circle !== undefined ? circle.radius : 0,
        width: box !== undefined ? box.width : 0,
        height: box !== undefined ? box.height : 0,
        trigger: (circle !== undefined && circle.trigger === true) || (box !== undefined && box.trigger === true),
        friction: material === undefined ? 0.2 : material.friction,
        bounce: material === undefined ? 0 : material.bounce,
      });
    }
    return bodies;
  }

  function writeBodies(bodies) {
    for (const body of bodies) {
      const node = world.nodes.get(body.id);
      if (node === undefined || node.parentId !== "") continue;
      node.pose.x = body.x;
      node.pose.y = body.y;
      node.pose.rotation = body.rotation;
      const component = node.components.find((item) => item.type === "body2d");
      if (component === undefined) continue;
      component.vx = body.vx;
      component.vy = body.vy;
      component.av = body.av;
    }
  }

  function pushContact(node, type, otherId, dt) {
    for (const script of node.components) {
      if (script.type !== "script" || !scriptEnabled(script)) continue;
      const source = script[type];
      if (typeof source !== "string" || source === "") continue;
      pushCall(script, source, type, node.id, false);
      const event = world.calls[world.calls.length - 1].event;
      event.value = otherId;
      event.dt = dt;
    }
  }

  function solidTiles(component) {
    const tileset = world.tilesets.get(component.tileset);
    const ids = [];
    if (tileset !== undefined) {
      for (const tile of tileset.tiles) {
        if (tile.solid) ids.push(tile.id);
      }
    }
    return ids;
  }

  function collectJoints() {
    const joints = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      for (const component of node.components) {
        if (component.enabled === false) continue;
        if (component.type !== "distance2d" && component.type !== "hinge2d") continue;
        const other = world.nodes.get(component.other);
        if (other === undefined || other.removing) {
          throw new Error(`Joint '${id}' is missing '${component.other}'.`);
        }
        joints.push({
          kind: component.type === "distance2d" ? "distance" : "hinge",
          id,
          other: component.other,
          min: component.min,
          max: component.max,
          anchorX: component.anchorX || 0,
          anchorY: component.anchorY || 0,
          lower: component.lower,
          upper: component.upper,
        });
      }
    }
    return joints;
  }

  function stepParticles(dt) {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const emitter = node.components.find((item) => item.type === "particles" && item.enabled !== false);
      if (emitter === undefined) continue;
      const pose = worldPose(node);
      stepEmitter(emitter, { x: pose.x, y: pose.y, z: pose.z }, dt);
    }
  }

  function collectTileBoxes() {
    const boxes = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const tilemap = node.components.find((item) => item.type === "tilemap" && item.enabled !== false && item.collision === true);
      if (tilemap === undefined) continue;
      const pose = worldPose(node);
      for (const box of tileBoxes(tilemap, solidTiles(tilemap))) {
        boxes.push({ ...box, x: box.x + pose.x, y: box.y + pose.y });
      }
    }
    return boxes;
  }

  function stepPhysics(dt) {
    const bodies = collectBodies().concat(collectTileBoxes());
    if (bodies.length === 0) return;
    const gravity = world.gravity || { x: 0, y: 980 };
    const contacts = stepBodies(bodies, dt, gravity, world.physicsMatrix, collectJoints());
    writeBodies(bodies);
    const next = new Set();
    for (const contact of contacts) {
      const key = `${contact.a}\0${contact.b}\0${contact.trigger ? "t" : "c"}`;
      next.add(key);
      if (world.contacts.has(key)) continue;
      const type = contact.trigger ? "onTriggerEnter" : "onCollisionEnter";
      const left = world.nodes.get(contact.a);
      const right = world.nodes.get(contact.b);
      if (left !== undefined) pushContact(left, type, contact.b, dt);
      if (right !== undefined) pushContact(right, type, contact.a, dt);
    }
    for (const key of world.contacts) {
      if (next.has(key)) continue;
      const parts = key.split("\0");
      const type = parts[2] === "t" ? "onTriggerExit" : "onCollisionExit";
      const left = world.nodes.get(parts[0]);
      const right = world.nodes.get(parts[1]);
      if (left !== undefined) pushContact(left, type, parts[1], dt);
      if (right !== undefined) pushContact(right, type, parts[0], dt);
    }
    world.contacts = next;
  }

  world.setGravity = (gravity) => {
    requireObject(gravity, "gravity must be an object.");
    world.gravity = { x: finite(gravity.x, "gravity.x"), y: finite(gravity.y, "gravity.y") };
  };

  world.setPhysicsMatrix = (matrix) => {
    if (!Array.isArray(matrix) || matrix.length !== 32) throw new Error("physics matrix must be 32 strings.");
    for (const row of matrix) {
      if (typeof row !== "string" || row.length !== 32) throw new Error("physics matrix must be 32 strings.");
    }
    world.physicsMatrix = matrix;
  };

  world.setVelocity = (id, vx, vy) => {
    const node = nodeOrThrow(id, "velocity");
    const body = node.components.find((item) => item.type === "body2d");
    if (body === undefined) throw new Error(`Graphics object '${id}' has no body2d.`);
    body.vx = finite(vx, "vx");
    body.vy = finite(vy, "vy");
  };

  world.bodyState = (id) => {
    const node = nodeOrThrow(id, "body");
    const body = node.components.find((item) => item.type === "body2d");
    if (body === undefined) throw new Error(`Graphics object '${id}' has no body2d.`);
    return {
      x: node.pose.x,
      y: node.pose.y,
      vx: body.vx || 0,
      vy: body.vy || 0,
      rotation: node.pose.rotation || 0,
    };
  };

  world.raycast2d = (x, y, dx, dy, mask) => {
    return raycast2d(collectBodies(), finite(x, "x"), finite(y, "y"), finite(dx, "dx"), finite(dy, "dy"),
      mask === undefined ? 0xffffffff : mask);
  };

  world.overlap2d = (x, y, radius, mask) => {
    return overlap2d(collectBodies(), finite(x, "x"), finite(y, "y"), finite(radius, "radius"),
      mask === undefined ? 0xffffffff : mask);
  };

  world.move2d = (id, dx, dy) => {
    const node = nodeOrThrow(id, "move2d");
    const character = node.components.find((item) => item.type === "character2d" && item.enabled !== false);
    if (character === undefined) throw new Error(`Graphics object '${id}' has no character2d.`);
    const pose = worldPose(node);
    const solids = collectBodies().concat(collectTileBoxes()).filter((body) => body.id !== id && body.motion !== "dynamic" && body.trigger !== true);
    const result = moveCharacter({
      x: pose.x,
      y: pose.y,
      radius: character.radius,
      height: character.height,
      step: character.step,
      slope: character.slope,
    }, finite(dx, "dx"), finite(dy, "dy"), solids);
    if (node.parentId === "") {
      node.pose.x = result.x;
      node.pose.y = result.y;
    }
    return result;
  };

  function collectBodies3d() {
    const bodies = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const body = node.components.find((item) => item.type === "body3d" && item.enabled !== false);
      if (body === undefined) continue;
      const box = node.components.find((item) => item.type === "box3d" && item.enabled !== false);
      const sphere = node.components.find((item) => item.type === "sphere3d" && item.enabled !== false);
      const capsule = node.components.find((item) => item.type === "capsule3d" && item.enabled !== false);
      const mesh = node.components.find((item) => item.type === "mesh3d" && item.enabled !== false);
      const terrain = node.components.find((item) => item.type === "terrain" && item.enabled !== false);
      if (box === undefined && sphere === undefined && capsule === undefined && mesh === undefined && terrain === undefined) continue;
      const material = node.components.find((item) => item.type === "material3d" && item.enabled !== false);
      const pose = worldPose(node);
      const record = {
        id: node.id,
        motion: body.motion,
        mass: body.mass > 0 ? body.mass : 1,
        gravityScale: body.gravityScale === undefined ? 1 : body.gravityScale,
        layer: node.layer || 0,
        shape: sphere !== undefined ? "sphere" : "box",
        x: pose.x,
        y: pose.y,
        z: pose.z,
        vx: body.vx || 0,
        vy: body.vy || 0,
        vz: body.vz || 0,
        radius: sphere !== undefined ? sphere.radius : capsule !== undefined ? capsule.radius : 0,
        width: box !== undefined ? box.width : capsule !== undefined ? capsule.radius * 2 : 1,
        height: box !== undefined ? box.height : capsule !== undefined ? capsule.height : sphere !== undefined ? sphere.radius * 2 : 1,
        depth: box !== undefined ? box.depth : capsule !== undefined ? capsule.radius * 2 : 1,
        trigger: (box !== undefined && box.trigger === true) || (sphere !== undefined && sphere.trigger === true) || (capsule !== undefined && capsule.trigger === true),
        friction: material === undefined ? 0.2 : material.friction,
        bounce: material === undefined ? 0 : material.bounce,
      };
      if (mesh !== undefined || terrain !== undefined) {
        const path = (mesh || terrain).mesh;
        const cooked = world.meshes.get(path);
        record.shape = "mesh";
        record.positions = cooked !== undefined && cooked.positions ? cooked.positions : [];
        record.indices = cooked !== undefined && cooked.indices ? cooked.indices : [];
        record.bounds = cooked !== undefined ? cooked.bounds : undefined;
      }
      bodies.push(record);
    }
    return bodies;
  }

  function stepPhysics3d(dt) {
    const bodies = collectBodies3d();
    if (bodies.length === 0) return;
    const contacts = stepBodies3d(bodies, dt, { x: 0, y: -9.81, z: 0 });
    for (const body of bodies) {
      const node = world.nodes.get(body.id);
      if (node === undefined || node.parentId !== "") continue;
      node.pose.x = body.x;
      node.pose.y = body.y;
      node.pose.z = body.z;
      const component = node.components.find((item) => item.type === "body3d");
      if (component === undefined) continue;
      component.vx = body.vx;
      component.vy = body.vy;
      component.vz = body.vz;
    }
    const next = new Set();
    for (const contact of contacts) {
      const key = `${contact.a}\0${contact.b}\0${contact.trigger ? "t" : "c"}`;
      next.add(key);
      if (world.contacts3d.has(key)) continue;
      const type = contact.trigger ? "onTriggerEnter" : "onCollisionEnter";
      const left = world.nodes.get(contact.a);
      const right = world.nodes.get(contact.b);
      if (left !== undefined) pushContact(left, type, contact.b, dt);
      if (right !== undefined) pushContact(right, type, contact.a, dt);
    }
    for (const key of world.contacts3d) {
      if (next.has(key)) continue;
      const parts = key.split("\0");
      const type = parts[2] === "t" ? "onTriggerExit" : "onCollisionExit";
      const left = world.nodes.get(parts[0]);
      const right = world.nodes.get(parts[1]);
      if (left !== undefined) pushContact(left, type, parts[1], dt);
      if (right !== undefined) pushContact(right, type, parts[0], dt);
    }
    world.contacts3d = next;
  }

  function stepCharacters3d(dt) {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node) || node.parentId !== "") continue;
      const character = node.components.find((item) => item.type === "character3d" && item.enabled !== false);
      if (character === undefined || character.gravity !== true) continue;
      character.fall = (character.fall || 0) - 9.81 * dt;
      const pose = worldPose(node);
      const moved = move3d({
        x: pose.x,
        y: pose.y,
        z: pose.z,
        radius: character.radius,
        height: character.height,
      }, 0, character.fall * dt, 0, collectBodies3d().filter((body) => body.id !== id && body.motion !== "dynamic" && body.trigger !== true));
      node.pose.x = moved.x;
      node.pose.y = moved.y;
      node.pose.z = moved.z;
      if (moved.grounded) character.fall = 0;
    }
  }

  world.move3d = (id, dx, dy, dz) => {
    const node = nodeOrThrow(id, "move3d");
    const character = node.components.find((item) => item.type === "character3d" && item.enabled !== false);
    if (character === undefined) throw new Error(`Graphics object '${id}' has no character3d.`);
    const pose = worldPose(node);
    const solids = collectBodies3d().filter((body) => body.id !== id && body.motion !== "dynamic" && body.trigger !== true);
    const result = move3d({
      x: pose.x,
      y: pose.y,
      z: pose.z,
      radius: character.radius,
      height: character.height,
      step: character.step,
      slope: character.slope,
    }, finite(dx, "dx"), finite(dy, "dy"), finite(dz, "dz"), solids);
    if (node.parentId === "") {
      node.pose.x = result.x;
      node.pose.y = result.y;
      node.pose.z = result.z;
    }
    return { grounded: result.grounded };
  };

  world.raycast3d = (origin, direction, mask) => {
    requireObject(origin, "origin must be an object.");
    requireObject(direction, "direction must be an object.");
    return raycast3d(collectBodies3d(), {
      x: finite(origin.x, "origin.x"),
      y: finite(origin.y, "origin.y"),
      z: finite(origin.z, "origin.z"),
    }, {
      x: finite(direction.x, "direction.x"),
      y: finite(direction.y, "direction.y"),
      z: finite(direction.z, "direction.z"),
    }, mask);
  };

  world.replicate = (path) => {
    if (typeof path !== "string" || path === "") throw new Error("replicate requires a path.");
    world.replication.replicate(path);
  };

  world.remote = (id, name, value) => {
    if (typeof id !== "string" || id === "") throw new Error("remote requires a graphics object id.");
    if (typeof name !== "string" || name === "") throw new Error("remote requires a name.");
    if (value !== null && typeof value !== "number" && typeof value !== "string" && typeof value !== "boolean") {
      throw new Error("remote value must be a number, string, boolean, or null.");
    }
    return world.replication.remote("host", id, name, value);
  };

  world.interest = (id, radius) => {
    if (typeof id !== "string" || id === "") throw new Error("interest requires a graphics object id.");
    world.replication.interest(id, finite(radius, "radius"));
  };

  function solveWorldIk() {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const ik = node.components.find((item) => item.type === "ik2" && item.enabled !== false);
      if (ik === undefined) continue;
      const upper = typeof ik.upper === "string" ? world.nodes.get(ik.upper) : undefined;
      const lower = typeof ik.lower === "string" ? world.nodes.get(ik.lower) : undefined;
      const end = typeof ik.end === "string" ? world.nodes.get(ik.end) : undefined;
      if (upper === undefined || lower === undefined || end === undefined) continue;
      const upperLength = Math.hypot(lower.pose.x, lower.pose.y, lower.pose.z);
      const lowerLength = Math.hypot(end.pose.x, end.pose.y, end.pose.z);
      if (!(upperLength > 0) || !(lowerLength > 0)) continue;
      let target = ik.target;
      if (typeof target === "string") {
        if (target === "") continue;
        const goal = world.nodes.get(target);
        if (goal === undefined) continue;
        const pose = worldPose(goal);
        const origin = worldPose(upper);
        target = { x: pose.x - origin.x, y: pose.y - origin.y, z: pose.z - origin.z };
      }
      if (target === null || typeof target !== "object") continue;
      const solved = solveIk2(upperLength, lowerLength, target, {
        x: lower.pose.x,
        y: lower.pose.y,
        z: lower.pose.z,
      });
      if (lower.parentId === upper.id) {
        lower.pose.x = solved.elbow.x;
        lower.pose.y = solved.elbow.y;
        lower.pose.z = solved.elbow.z;
      }
      if (end.parentId === lower.id) {
        end.pose.x = solved.end.x - solved.elbow.x;
        end.pose.y = solved.end.y - solved.elbow.y;
        end.pose.z = solved.end.z - solved.elbow.z;
      }
    }
  }

  function timingClip(animator, state) {
    if (state.blend && Array.isArray(state.blend.clips) && state.blend.clips.length > 0) {
      const parameter = animator.parameters[state.blend.parameter];
      const value = parameter && typeof parameter.value === "number" ? parameter.value : 0;
      let chosen = state.blend.clips[0];
      for (const clip of state.blend.clips) {
        if (clip.at <= value) chosen = clip;
      }
      return chosen.clip;
    }
    return state.clip;
  }

  function applyBlend(node, animator, state, time) {
    const parameter = animator.parameters[state.blend.parameter];
    const value = parameter && typeof parameter.value === "number" ? parameter.value : 0;
    const clips = state.blend.clips;
    let left = clips[0];
    let right = clips[clips.length - 1];
    if (value <= clips[0].at) {
      left = clips[0];
      right = clips[0];
    } else if (value >= clips[clips.length - 1].at) {
      left = clips[clips.length - 1];
      right = clips[clips.length - 1];
    } else {
      for (let index = 0; index < clips.length - 1; index += 1) {
        if (value >= clips[index].at && value <= clips[index + 1].at) {
          left = clips[index];
          right = clips[index + 1];
          break;
        }
      }
    }
    const span = right.at - left.at;
    const weight = span === 0 ? 0 : (value - left.at) / span;
    const leftWrites = sampleClip(ensureClip(animator.clips[left.clip]), time);
    const rightWrites = sampleClip(ensureClip(animator.clips[right.clip]), time);
    const rightByPath = new Map(rightWrites.map((item) => [item.path, item.value]));
    for (const write of leftWrites) {
      const other = rightByPath.get(write.path);
      const next = typeof write.value === "number" && typeof other === "number"
        ? write.value + (other - write.value) * weight
        : write.value;
      applyWrite(node, write.path, next);
    }
  }

  function cameraPoint() {
    const found = firstCameraNode();
    if (found !== null) {
      const pose = worldPose(found.node);
      return { x: pose.x, y: pose.y, z: pose.z };
    }
    if (world.cameraOverride !== null) {
      return { x: world.cameraOverride.x, y: world.cameraOverride.y, z: world.cameraOverride.z };
    }
    return { x: 0, y: 1.2, z: 3.4 };
  }

  function firstCameraNode() {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const camera = node.components.find((item) => item.type === "camera" && item.enabled !== false);
      if (camera !== undefined) return { node, camera };
    }
    return null;
  }

  function applyParallax() {
    const current = cameraPoint();
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const component = node.components.find((item) => item.type === "parallax" && item.enabled !== false);
      if (component === undefined) continue;
      const shift = parallaxShift(component.previous, current, {
        x: component.factorX,
        y: component.factorY,
        z: component.factorZ,
      });
      node.pose.x += shift.x;
      node.pose.y += shift.y;
      node.pose.z += shift.z;
      component.previous = { x: current.x, y: current.y, z: current.z };
    }
  }

  function canvasOwner(node) {
    let current = node;
    while (current !== null && current !== undefined) {
      const canvas = current.components.find((item) => item.type === "canvas" && item.enabled !== false);
      if (canvas !== undefined) return { node: current, canvas };
      current = current.parentId === "" ? null : world.nodes.get(current.parentId) ?? null;
    }
    return null;
  }

  function canvasFrame(canvas) {
    const size = canvas.size || world.viewSize;
    const width = size && size.width > 0 ? size.width : world.viewSize.width || 0;
    const height = size && size.height > 0 ? size.height : world.viewSize.height || 0;
    return insetCanvas(
      { x: 0, y: 0, width, height },
      world.safeInsets,
      canvas.mode || "overlay",
      canvas.safe === true,
    );
  }

  function layoutNode(node) {
    const owner = canvasOwner(node);
    if (owner === null) return null;
    const chain = [];
    let current = node;
    while (current !== null && current !== undefined) {
      chain.push(current);
      if (current.id === owner.node.id) break;
      current = current.parentId === "" ? null : world.nodes.get(current.parentId);
    }
    chain.reverse();
    const yDown = owner.canvas.mode !== "world";
    let parent = canvasFrame(owner.canvas);
    parent.yDown = yDown;
    let result = null;
    for (const item of chain) {
      const rect = item.components.find((entry) => entry.type === "rect" && entry.enabled !== false);
      if (rect === undefined) continue;
      result = layoutRect(parent, rect);
      parent = { ...result, yDown };
    }
    return result;
  }

  function meshVisual(pose, component) {
    const visual = {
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
      space: "world",
    };
    if (typeof component.mesh === "string" && component.mesh !== "") {
      const cooked = world.meshes.get(component.mesh);
      if (cooked !== undefined) {
        visual.mesh = component.mesh;
        visual.indices = cooked.indices;
        visual.indexCount = cooked.indices.length;
      }
    }
    const material = typeof component.material === "string" && component.material !== ""
      ? world.materials.get(component.material)
      : undefined;
    if (material !== undefined) {
      visual.material = material;
      visual.blend = material.blend;
      visual.cutoff = material.cutoff;
    } else {
      visual.blend = "opaque";
      visual.cutoff = 0;
    }
    visual.depthWrite = !(visual.blend === "alpha" && !(visual.cutoff > 0));
    visual.depthTest = true;
    return visual;
  }

  function litLights() {
    const lights = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      for (const component of node.components) {
        if (component.type !== "light" || component.enabled === false) continue;
        const pose = worldPose(node);
        const direction = lightDirection(pose.rotationX, pose.rotationY, pose.rotationZ);
        lights.push({
          kind: component.kind,
          color: parseRgb(component.color || "#ffffff"),
          intensity: component.intensity,
          range: component.range,
          angle: component.angle,
          x: pose.x,
          y: pose.y,
          z: pose.z,
          dx: direction.x,
          dy: direction.y,
          dz: direction.z,
        });
      }
    }
    return lights;
  }

  function noteLights() {
    const nodes = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      for (const component of node.components) {
        if (component.type !== "light" || component.enabled === false) continue;
        const pose = worldPose(node);
        nodes.push({
          type: "light",
          kind: component.kind,
          enabled: true,
          shadow: component.shadow === true,
          intensity: component.intensity,
          range: component.range,
          angle: component.angle,
          direction: lightDirection(pose.rotationX, pose.rotationY, pose.rotationZ),
        });
      }
    }
    const collected = collectLights(nodes);
    world.lit = collected.lights;
    if (collected.dropped && world.lightNote !== true) {
      world.lightNote = true;
      world.logs.push("Light limit is 4.");
    }
  }

  function cameraStack() {
    const found = [];
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const camera = node.components.find((item) => item.type === "camera" && item.enabled !== false);
      if (camera === undefined) continue;
      found.push({
        id: node.id,
        depth: camera.depth || 0,
        mask: camera.mask === undefined ? 0xffffffff : camera.mask,
        rect: camera.rect || { x: 0, y: 0, width: 1, height: 1 },
        clear: camera.clear || "sky",
        near: camera.near,
        far: camera.far,
        node,
        camera,
      });
    }
    found.sort((left, right) => left.depth - right.depth || world.order.indexOf(left.id) - world.order.indexOf(right.id));
    return found;
  }

  world.cameraDraw = (index) => {
    const camera = cameraStack()[index];
    if (camera === undefined) return [];
    const draws = [];
    for (const visual of world.visuals()) {
      if (visual.kind !== "mesh" && visual.kind !== "sprite") continue;
      const id = String(visual.id || "").split("#")[0];
      const node = world.nodes.get(id);
      if (node === undefined) continue;
      const screen = visual.kind === "sprite" && visual.space !== "world";
      if (!screen && !layerVisible(camera.mask, node.layer || 0)) continue;
      draws.push(visual);
    }
    return draws;
  };

  world.shadowPasses = () => planShadowPasses(world.lit || [], world.quality);

  world.fogFactor = (distance) => fogFactor(distance, world.fog);

  world.spriteBatches = () => spriteBatches(world.visuals().filter((item) => item.kind === "sprite"));

  world.defineMesh = (path, bytes) => {
    const decoded = decodeMesh(bytes, path);
    world.meshes.set(path, decoded);
    return decoded;
  };

  world.defineMaterial = (path, document) => {
    const material = loadMaterial(document);
    world.materials.set(path, material);
    return material;
  };

  world.layoutOf = (id) => layoutNode(nodeOrThrow(id, "layout"));

  world.safeArea = () => ({
    left: world.safeInsets.left,
    top: world.safeInsets.top,
    right: world.safeInsets.right,
    bottom: world.safeInsets.bottom,
  });

  world.setSafeInsets = (insets) => {
    requireObject(insets, "safe area must be an object.");
    world.safeInsets = {
      left: insets.left || 0,
      top: insets.top || 0,
      right: insets.right || 0,
      bottom: insets.bottom || 0,
    };
  };

  world.setQuality = (quality) => {
    requireObject(quality, "quality must be an object.");
    if (quality.shadows !== undefined && typeof quality.shadows !== "boolean") {
      throw new Error("quality.shadows must be a boolean.");
    }
    if (quality.shadows !== undefined) world.quality.shadows = quality.shadows;
  };

  function pointInRect(rect, x, y) {
    return x >= rect.x && x <= rect.x + rect.width && y >= rect.y && y <= rect.y + rect.height;
  }

  function widgetOn(node) {
    return node.components.find((item) =>
      (item.type === "button" || item.type === "slider" || item.type === "toggle") && item.enabled !== false);
  }

  function frontWidget(x, y) {
    let found = null;
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const widget = widgetOn(node);
      if (widget === undefined) continue;
      const rect = layoutNode(node);
      if (rect === null || !pointInRect(rect, x, y)) continue;
      found = { node, widget, rect };
    }
    return found;
  }

  function writeSlider(node, widget, rect, x) {
    const span = rect.width;
    const ratio = span === 0 ? 0 : (x - rect.x) / span;
    const clamped = ratio < 0 ? 0 : ratio > 1 ? 1 : ratio;
    widget.value = widget.min + (widget.max - widget.min) * clamped;
    if (typeof widget.change === "string") {
      pushCall({ fields: {} }, widget.change, "change", node.id, false);
      world.calls[world.calls.length - 1].event.value = widget.value;
    }
  }

  function pressWidget(hit, x) {
    const widget = hit.widget;
    if (widget.type === "button" && typeof widget.click === "string") {
      pushCall({ fields: {} }, widget.click, "click", hit.node.id, false);
    }
    if (widget.type === "slider") writeSlider(hit.node, widget, hit.rect, x);
  }

  function tilemapOf(id, label) {
    const node = nodeOrThrow(id, label);
    const tilemap = node.components.find((item) => item.type === "tilemap");
    if (tilemap === undefined) throw new Error(`Graphics object '${id}' has no tilemap.`);
    return tilemap;
  }

  world.defineTileset = (path, document) => {
    requireObject(document, "a tileset must be an object.");
    const tiles = Array.isArray(document.tiles) ? document.tiles : [];
    const stored = {
      atlas: typeof document.atlas === "string" ? document.atlas : "",
      tiles: tiles.map((tile) => {
        requireObject(tile, "a tile must be an object.");
        return {
          id: finite(tile.id, "id"),
          frame: typeof tile.frame === "string" ? tile.frame : "",
          solid: tile.solid === true,
        };
      }),
    };
    world.tilesets.set(path, stored);
    return stored;
  };

  world.defineTimeline = (path, document) => {
    requireObject(document, "a timeline must be an object.");
    const tracks = Array.isArray(document.tracks) ? document.tracks : [];
    const stored = {
      length: document.length === undefined ? 0 : finite(document.length, "length"),
      tracks: tracks.map((track) => {
        requireObject(track, "a timeline track must be an object.");
        return {
          kind: track.kind,
          id: typeof track.id === "string" ? track.id : "",
          state: typeof track.state === "string" ? track.state : "",
          path: typeof track.path === "string" ? track.path : "",
          scene: typeof track.scene === "string" ? track.scene : "",
          time: finite(track.time, "time"),
        };
      }),
    };
    world.timelines.set(path, stored);
    return stored;
  };

  world.tile = (id, column, row) => {
    const tilemap = tilemapOf(id, "tile");
    const index = tileCoord(tilemap.columns, tilemap.rows, column, row);
    return tilemap.data[index] || 0;
  };

  world.setTile = (id, column, row, tile) => {
    const tilemap = tilemapOf(id, "setTile");
    const index = tileCoord(tilemap.columns, tilemap.rows, column, row);
    const value = finite(tile, "tile");
    if (!Number.isInteger(value)) throw new Error("tile must be an integer.");
    while (tilemap.data.length <= index) tilemap.data.push(0);
    tilemap.data[index] = value;
  };

  world.emit = (id, count) => {
    const node = nodeOrThrow(id, "emit");
    const emitter = node.components.find((item) => item.type === "particles");
    if (emitter === undefined) throw new Error(`Graphics object '${id}' has no particles.`);
    const pose = worldPose(node);
    emitParticles(emitter, { x: pose.x, y: pose.y, z: pose.z }, count);
  };

  function stepTimelines() {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const timeline = node.components.find((item) => item.type === "timeline" && item.enabled !== false);
      if (timeline === undefined) continue;
      if (timeline.timelinePlaying === undefined) timeline.timelinePlaying = timeline.playOnAwake !== false;
      if (timeline.timelinePlaying !== true) continue;
      const document = world.timelines.get(timeline.source);
      if (document === undefined) {
        world.logs.push("Timeline track 'animator' is unavailable.");
        continue;
      }
      const previous = timeline.clock || 0;
      const next = previous + world.frameDt;
      timeline.clock = next;
      for (const track of timelineCrossings(previous, next, document.tracks)) {
        if (track.kind === "animator") {
          const actor = world.nodes.get(track.id);
          const animator = actor === undefined ? undefined : actor.components.find((item) => item.type === "animator");
          if (animator === undefined || !animator.states.some((state) => state.name === track.state)) {
            world.logs.push("Timeline track 'animator' is unavailable.");
            continue;
          }
          enterState(animator, track.state);
        } else if (track.kind === "audio") {
          if (typeof world.playSound === "function") world.playSound(track.path);
          else world.logs.push("Timeline track 'audio' is unavailable.");
        } else if (track.kind === "load") {
          if (typeof world.loadTimelineScene === "function") world.loadTimelineScene(track.scene);
          else world.logs.push("Timeline track 'load' is unavailable.");
        } else {
          world.logs.push(`Timeline track '${track.kind}' is unavailable.`);
        }
      }
    }
  }

  world.timeline = (id, action) => {
    const node = nodeOrThrow(id, "timeline");
    const timeline = node.components.find((item) => item.type === "timeline");
    if (timeline === undefined) throw new Error(`Graphics object '${id}' has no timeline.`);
    if (action === "play") timeline.timelinePlaying = true;
    else if (action === "pause") timeline.timelinePlaying = false;
    else if (action === "stop") {
      timeline.timelinePlaying = false;
      timeline.clock = 0;
    } else throw new Error(`Unknown timeline action '${action}'.`);
  };

  world.path = (id, fromColumn, fromRow, toColumn, toRow) => {
    const tilemap = tilemapOf(id, "path");
    const solids = new Set(solidTiles(tilemap));
    const blocked = new Set();
    for (let row = 0; row < tilemap.rows; row += 1) {
      for (let column = 0; column < tilemap.columns; column += 1) {
        const tile = tilemap.data[row * tilemap.columns + column] || 0;
        if (solids.has(tile)) blocked.add(`${column},${row}`);
      }
    }
    return gridPath(
      tilemap.columns,
      tilemap.rows,
      blocked,
      fromColumn,
      fromRow,
      toColumn,
      toRow,
    );
  };

  world.defineNav = (path, triangles, settings) => {
    const nav = bakeNav(triangles, settings || {});
    world.navs.set(path, nav);
    return nav;
  };

  world.navPath = (path, from, to) => {
    const nav = world.navs.get(path);
    if (nav === undefined) return null;
    return navQuery(nav, from, to);
  };

  world.navBlock = (path, x, z, radius) => {
    const nav = world.navs.get(path);
    if (nav === undefined) return;
    for (const polygon of nav.polygons) {
      if (Math.hypot(polygon.center.x - x, polygon.center.z - z) <= radius) polygon.blocked = true;
    }
  };

  world.navClear = (path) => {
    const nav = world.navs.get(path);
    if (nav === undefined) return;
    for (const polygon of nav.polygons) polygon.blocked = false;
  };

  function capturedFields(component) {
    const copy = componentCopy(component);
    delete copy.type;
    delete copy.index;
    return copy;
  }

  world.capture = () => {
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

  world.apply = (json) => {
    let document = json;
    if (typeof json === "string") document = JSON.parse(json);
    requireObject(document, "capture must be an object.");
    if (!Array.isArray(document.nodes)) throw new Error("capture must be an object.");
    const planned = [];
    for (const item of document.nodes) {
      const node = world.nodes.get(item.id);
      if (node === undefined || node.removing) continue;
      const pose = {
        x: finite(item.x, "x"),
        y: finite(item.y, "y"),
        z: finite(item.z, "z"),
        rotation: finite(item.rotation, "rotation"),
        rotationX: finite(item.rotationX, "rotationX"),
        rotationY: finite(item.rotationY, "rotationY"),
        rotationZ: finite(item.rotationZ, "rotationZ"),
      };
      const components = [];
      for (const entry of item.components || []) {
        const component = node.components[entry.index];
        if (component === undefined) continue;
        const fields = entry.fields || {};
        if (component.type === "script" && fields.fields !== undefined) readFields(fields.fields);
        components.push({
          index: entry.index,
          fields: normalizeComponent({ ...fields, type: component.type }),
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

  world.stats = () => {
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

  world.log = (message) => {
    world.logs.push(logLine(message));
  };

  world.defineTemplate = (path, document) => {
    requireObject(document, "a template must be an object.");
    world.templates.set(path, document);
  };

  function spawnPooled(template) {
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

  world.pool = (path, count) => {
    if (!Number.isInteger(count) || count < 1 || count > 200) {
      throw new Error("count must be from 1 through 200.");
    }
    const template = world.templates.get(path);
    if (template === undefined) throw new Error(`Embedded resource '${path}' was not found.`);
    world.poolSerial += 1;
    const id = `pool-${world.poolSerial}`;
    const members = [];
    for (let index = 0; index < count; index += 1) members.push(spawnPooled(template));
    world.pools.set(id, { path, count, members, limit: count * 2 });
    return id;
  };

  world.acquire = (poolId, x, y, z) => {
    const pool = world.pools.get(poolId);
    if (pool === undefined) throw new Error(`Pool '${poolId}' is exhausted.`);
    const pose = { x: finite(x, "x"), y: finite(y, "y"), z: finite(z, "z") };
    let id = pool.members.find((member) => {
      const node = world.nodes.get(member);
      return node !== undefined && node.enabled === false && !node.removing;
    });
    if (id === undefined) {
      if (pool.members.length >= pool.limit) throw new Error(`Pool '${poolId}' is exhausted.`);
      const template = world.templates.get(pool.path);
      id = spawnPooled(template);
      pool.members.push(id);
    }
    world.set(id, { x: pose.x, y: pose.y, z: pose.z, enabled: true });
    if (world.replication.replicated.has(pool.path)) {
      world.replication.spawn(id, pool.path, pose, "host");
    }
    return id;
  };

  world.release = (nodeId) => {
    if (!world.nodes.has(nodeId)) return;
    world.set(nodeId, { enabled: false });
    if (world.replication.nodes.has(nodeId)) world.replication.remove(nodeId);
  };

  world.finishFrame = () => {
    for (const id of world.order) {
      const node = world.nodes.get(id);
      if (node.removing || !active(node)) continue;
      const pose = worldPose(node);
      const trail = node.components.find((item) => item.type === "trail" && item.enabled !== false);
      if (trail !== undefined) {
        trail.samples = pushTrail(trail.samples, pose, trail.length, trail.time, world.frameDt);
      }
      const follow = node.components.find((item) => item.type === "follow" && item.enabled !== false);
      if (follow === undefined) continue;
      const target = world.nodes.get(follow.target);
      if (target === undefined || target.removing) continue;
      const goal = worldPose(target);
      const step = followAxes(pose, goal, follow, follow.followVelocity || { x: 0, y: 0, z: 0 }, world.frameDt);
      if (node.parentId === "") {
        node.pose.x = step.x;
        node.pose.y = step.y;
        node.pose.z = step.z;
      }
      follow.followVelocity = step.velocity;
    }
  };

  world.meshCalls = () => groupMeshCalls(world.visuals().filter((item) => item.kind === "mesh"));

  return world;
}

export function resolveComponentPath(basePath, relativePath) {
  return resolveResourcePath(basePath, relativePath);
}

export function projectPath(relativePath) {
  return normalizeResourcePath(relativePath);
}
