// Retained scene drawn with WebGL 2. The script never sees the GL context.

import { normalizeResourcePath } from "./resource-codec.js";
import { compileComponent, createWorld, loadScene } from "./world-model.js";

const SPRITE_VS = `#version 300 es
layout(location = 0) in vec2 a_corner;
uniform vec2 u_resolution;
uniform vec4 u_rect;
uniform vec2 u_anchor;
uniform float u_rotation;
uniform float u_scale;
out vec2 v_uv;
void main() {
  vec2 local = (a_corner - u_anchor) * u_rect.zw;
  float c = cos(u_rotation);
  float s = sin(u_rotation);
  vec2 rotated = vec2(c * local.x - s * local.y, s * local.x + c * local.y);
  vec2 pixel = (u_rect.xy + rotated) * u_scale;
  vec2 clip = vec2(pixel.x / u_resolution.x * 2.0 - 1.0,
                   1.0 - pixel.y / u_resolution.y * 2.0);
  gl_Position = vec4(clip, 0.0, 1.0);
  v_uv = a_corner;
}`;

const SPRITE_FS = `#version 300 es
precision mediump float;
uniform sampler2D u_image;
uniform vec4 u_color;
uniform float u_circle;
in vec2 v_uv;
out vec4 fragColor;
void main() {
  if (u_circle > 0.5) {
    vec2 d = v_uv - vec2(0.5);
    if (dot(d, d) > 0.25) discard;
  }
  fragColor = u_color * texture(u_image, v_uv);
}`;

const MESH_VS = `#version 300 es
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
uniform mat4 u_mvp;
uniform mat4 u_model;
out vec3 v_normal;
void main() {
  gl_Position = u_mvp * vec4(a_position, 1.0);
  v_normal = mat3(u_model) * a_normal;
}`;

const MESH_FS = `#version 300 es
precision mediump float;
uniform vec4 u_color;
in vec3 v_normal;
out vec4 fragColor;
void main() {
  vec3 normal = normalize(v_normal);
  vec3 light = normalize(vec3(0.4, 0.8, 0.5));
  float shade = 0.25 + 0.75 * max(dot(normal, light), 0.0);
  fragColor = vec4(u_color.rgb * shade, u_color.a);
}`;

const QUAD = new Float32Array([
  0, 0, 1, 0, 1, 1,
  0, 0, 1, 1, 0, 1,
]);

function boxVertices() {
  const faces = [
    [0.5, -0.5, 0.5, 0.5, -0.5, -0.5, 0.5, 0.5, -0.5,
      0.5, -0.5, 0.5, 0.5, 0.5, -0.5, 0.5, 0.5, 0.5, 1, 0, 0],
    [-0.5, -0.5, -0.5, -0.5, -0.5, 0.5, -0.5, 0.5, 0.5,
      -0.5, -0.5, -0.5, -0.5, 0.5, 0.5, -0.5, 0.5, -0.5, -1, 0, 0],
    [-0.5, 0.5, -0.5, -0.5, 0.5, 0.5, 0.5, 0.5, 0.5,
      -0.5, 0.5, -0.5, 0.5, 0.5, 0.5, 0.5, 0.5, -0.5, 0, 1, 0],
    [-0.5, -0.5, 0.5, -0.5, -0.5, -0.5, 0.5, -0.5, -0.5,
      -0.5, -0.5, 0.5, 0.5, -0.5, -0.5, 0.5, -0.5, 0.5, 0, -1, 0],
    [-0.5, -0.5, 0.5, 0.5, -0.5, 0.5, 0.5, 0.5, 0.5,
      -0.5, -0.5, 0.5, 0.5, 0.5, 0.5, -0.5, 0.5, 0.5, 0, 0, 1],
    [0.5, -0.5, -0.5, -0.5, -0.5, -0.5, -0.5, 0.5, -0.5,
      0.5, -0.5, -0.5, -0.5, 0.5, -0.5, 0.5, 0.5, -0.5, 0, 0, -1],
  ];
  const data = [];
  for (const face of faces) {
    const normal = face.slice(18);
    for (let triangle = 0; triangle < 6; triangle += 1) {
      const offset = triangle * 3;
      data.push(face[offset], face[offset + 1], face[offset + 2], ...normal);
    }
  }
  return new Float32Array(data);
}

function identity() {
  return new Float32Array([
    1, 0, 0, 0,
    0, 1, 0, 0,
    0, 0, 1, 0,
    0, 0, 0, 1,
  ]);
}

function multiply(left, right) {
  const out = new Float32Array(16);
  for (let column = 0; column < 4; column += 1) {
    for (let row = 0; row < 4; row += 1) {
      out[column * 4 + row] =
        left[row] * right[column * 4] +
        left[4 + row] * right[column * 4 + 1] +
        left[8 + row] * right[column * 4 + 2] +
        left[12 + row] * right[column * 4 + 3];
    }
  }
  return out;
}

function translation(x, y, z) {
  const out = identity();
  out[12] = x;
  out[13] = y;
  out[14] = z;
  return out;
}

function scale(x, y, z) {
  const out = identity();
  out[0] = x;
  out[5] = y;
  out[10] = z;
  return out;
}

function rotationX(degrees) {
  const radians = degrees * Math.PI / 180;
  const c = Math.cos(radians);
  const s = Math.sin(radians);
  const out = identity();
  out[5] = c;
  out[6] = s;
  out[9] = -s;
  out[10] = c;
  return out;
}

function rotationY(degrees) {
  const radians = degrees * Math.PI / 180;
  const c = Math.cos(radians);
  const s = Math.sin(radians);
  const out = identity();
  out[0] = c;
  out[2] = -s;
  out[8] = s;
  out[10] = c;
  return out;
}

function rotationZ(degrees) {
  const radians = degrees * Math.PI / 180;
  const c = Math.cos(radians);
  const s = Math.sin(radians);
  const out = identity();
  out[0] = c;
  out[1] = s;
  out[4] = -s;
  out[5] = c;
  return out;
}

function lookAt(eye, target) {
  let fx = target[0] - eye[0];
  let fy = target[1] - eye[1];
  let fz = target[2] - eye[2];
  const length = Math.hypot(fx, fy, fz);
  if (length < 1e-8) {
    throw new Error("The camera position and target must differ.");
  }
  fx /= length;
  fy /= length;
  fz /= length;
  let sx = fy * 0 - fz * 1;
  let sy = fz * 0 - fx * 0;
  let sz = fx * 1 - fy * 0;
  const sl = Math.hypot(sx, sy, sz);
  if (sl < 1e-6) {
    throw new Error("The camera cannot look straight along the vertical axis.");
  }
  sx /= sl;
  sy /= sl;
  sz /= sl;
  const ux = sy * fz - sz * fy;
  const uy = sz * fx - sx * fz;
  const uz = sx * fy - sy * fx;
  const out = identity();
  out[0] = sx;
  out[1] = ux;
  out[2] = -fx;
  out[4] = sy;
  out[5] = uy;
  out[6] = -fy;
  out[8] = sz;
  out[9] = uz;
  out[10] = -fz;
  out[12] = -(sx * eye[0] + sy * eye[1] + sz * eye[2]);
  out[13] = -(ux * eye[0] + uy * eye[1] + uz * eye[2]);
  out[14] = fx * eye[0] + fy * eye[1] + fz * eye[2];
  return out;
}

function perspective(fov, aspect, near, far) {
  const f = 1 / Math.tan((fov * Math.PI / 180) / 2);
  const out = new Float32Array(16);
  out[0] = f / aspect;
  out[5] = f;
  out[10] = (far + near) / (near - far);
  out[11] = -1;
  out[14] = (2 * far * near) / (near - far);
  return out;
}

function compile(gl, type, source) {
  const shader = gl.createShader(type);
  gl.shaderSource(shader, source);
  gl.compileShader(shader);
  if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
    const log = gl.getShaderInfoLog(shader);
    gl.deleteShader(shader);
    throw new Error(log || "Shader compile failed.");
  }
  return shader;
}

function program(gl, vertex, fragment) {
  const compiled = gl.createProgram();
  gl.attachShader(compiled, compile(gl, gl.VERTEX_SHADER, vertex));
  gl.attachShader(compiled, compile(gl, gl.FRAGMENT_SHADER, fragment));
  gl.linkProgram(compiled);
  if (!gl.getProgramParameter(compiled, gl.LINK_STATUS)) {
    throw new Error(gl.getProgramInfoLog(compiled) || "Shader link failed.");
  }
  return compiled;
}

function parseHex(value) {
  if (typeof value !== "string" || !/^#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(value)) {
    return null;
  }
  const hex = value.slice(1);
  const r = Number.parseInt(hex.slice(0, 2), 16) / 255;
  const g = Number.parseInt(hex.slice(2, 4), 16) / 255;
  const b = Number.parseInt(hex.slice(4, 6), 16) / 255;
  const a = hex.length === 8 ? Number.parseInt(hex.slice(6, 8), 16) / 255 : 1;
  return [r, g, b, a];
}

function parseCssColor(value) {
  const hex = parseHex(value);
  if (hex) return hex;
  const match = /^rgba?\(\s*([0-9.]+)\s*,\s*([0-9.]+)\s*,\s*([0-9.]+)(?:\s*,\s*([0-9.]+))?\s*\)$/.exec(value || "");
  if (!match) return null;
  return [
    Number(match[1]) / 255,
    Number(match[2]) / 255,
    Number(match[3]) / 255,
    match[4] === undefined ? 1 : Number(match[4]),
  ];
}

function requireObject(value, name) {
  if (value === null || typeof value !== "object" || Array.isArray(value)) {
    throw new Error(`${name} requires an object.`);
  }
  return value;
}

function requireId(source) {
  if (typeof source.id !== "string" || source.id === "") {
    throw new Error("A graphics object requires a non-empty id.");
  }
  return source.id;
}

const poseNames = [
  "x", "y", "z", "rotation", "rotationX", "rotationY", "rotationZ",
  "scaleX", "scaleY", "scaleZ",
];
const spriteNames = ["width", "height", "anchorX", "anchorY", "circle", "color", "image"];
const meshNames = ["shape", "width", "height", "depth", "color"];

function readJson(text, label, path) {
  try {
    const doc = JSON.parse(text);
    if (doc === null || typeof doc !== "object" || Array.isArray(doc)) {
      throw new Error(`${label} file '${path}' must be an object.`);
    }
    return doc;
  } catch (error) {
    if (error instanceof SyntaxError) {
      throw new Error(`${label} file '${path}' is not valid JSON.`);
    }
    throw error;
  }
}

class GraphicsStage {
  constructor(api, canvas) {
    this.api = api;
    this.canvas = canvas;
    this.nodes = new Map();
    this.order = [];
    this.cameraState = { x: 0, y: 1.2, z: 3.4, targetX: 0, targetY: 0, targetZ: 0, fov: 45 };
    this.world = createWorld(canvas.dataset.graphicsId || "");
    this.scenePath = canvas.dataset.graphicsScene || "";
    this.behaviors = new Map();
    this.lastDrawn = null;
    this.frameHandler = null;
    this.pointerHandler = null;
    this.started = 0;
    this.gl = null;
    this.failed = false;
    this.reported = false;
    this.frame = 0;
    this.spriteProgram = null;
    this.meshProgram = null;
    this.textures = new Map();
    this.whiteTexture = null;
    this.onPointerEvent = (type, event) => {
      if (this.pointerHandler === null || this.failed) return;
      this.pointerHandler({
        type,
        x: event.offsetX,
        y: event.offsetY,
        pointerId: event.pointerId,
      });
    };
    const deliver = (type, event) => {
      try {
        this.onPointerEvent(type, event);
      } catch (error) {
        this.pointerHandler = null;
        this.api.report(error);
      }
    };
    canvas.addEventListener("pointerdown", (event) => {
      canvas.setPointerCapture(event.pointerId);
      deliver("down", event);
    });
    canvas.addEventListener("pointermove", (event) => deliver("move", event));
    canvas.addEventListener("pointerup", (event) => deliver("up", event));
    canvas.addEventListener("pointercancel", (event) => deliver("up", event));
  }

  ensureGl() {
    if (this.failed) throw new Error("Graphics is unavailable.");
    if (this.gl !== null) return this.gl;
    const gl = this.canvas.getContext("webgl2", {
      alpha: false,
      depth: true,
      antialias: true,
      preserveDrawingBuffer: true,
    });
    if (gl === null) {
      this.failed = true;
      throw new Error("Graphics is unavailable.");
    }
    try {
      this.spriteProgram = program(gl, SPRITE_VS, SPRITE_FS);
      this.meshProgram = program(gl, MESH_VS, MESH_FS);
      this.quad = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, this.quad);
      gl.bufferData(gl.ARRAY_BUFFER, QUAD, gl.STATIC_DRAW);
      this.box = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, this.box);
      gl.bufferData(gl.ARRAY_BUFFER, boxVertices(), gl.STATIC_DRAW);
      this.quadVao = gl.createVertexArray();
      gl.bindVertexArray(this.quadVao);
      gl.bindBuffer(gl.ARRAY_BUFFER, this.quad);
      gl.enableVertexAttribArray(0);
      gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
      this.boxVao = gl.createVertexArray();
      gl.bindVertexArray(this.boxVao);
      gl.bindBuffer(gl.ARRAY_BUFFER, this.box);
      gl.enableVertexAttribArray(0);
      gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0);
      gl.enableVertexAttribArray(1);
      gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 24, 12);
      gl.bindVertexArray(null);
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
      gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
      this.whiteTexture = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, this.whiteTexture);
      gl.texImage2D(
        gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE,
        new Uint8Array([255, 255, 255, 255]),
      );
      this.prepareTexture(gl);
    } catch (error) {
      this.failed = true;
      console.error(error);
      throw new Error("Graphics is unavailable.");
    }
    this.gl = gl;
    return gl;
  }

  prepareTexture(gl) {
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  }

  textureFor(gl, path) {
    if (!path) return this.whiteTexture;
    const cached = this.textures.get(path);
    if (cached !== undefined) return cached;
    const bitmap = this.api.bitmaps.get(path);
    if (!(bitmap instanceof ImageBitmap)) return this.whiteTexture;
    const texture = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, texture);
    // a_corner.y 0 is the top of the sprite, so the image's top row stays at v 0.
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, bitmap);
    this.prepareTexture(gl);
    this.textures.set(path, texture);
    return texture;
  }

  visualSpec(kind, source) {
    const names = kind === "sprite" ? spriteNames : meshNames;
    const fields = { type: kind };
    for (const name of names) {
      if (source[name] !== undefined) fields[name] = source[name];
    }
    if (fields.image !== undefined) fields.image = this.api.resolveImage(fields.image);
    const pose = {};
    for (const name of poseNames) {
      if (source[name] !== undefined) pose[name] = source[name];
    }
    const spec = {
      id: requireId(source),
      pose,
      components: [compileComponent(fields)],
      children: [],
    };
    if (source.parent !== undefined) {
      if (typeof source.parent !== "string") throw new Error("parent must be a string.");
      spec.parent = source.parent;
    }
    return spec;
  }

  sprite(description) {
    this.guard();
    this.world.place(this.visualSpec("sprite", requireObject(description, "sprite")));
    this.syncWorld();
  }

  mesh(description) {
    this.guard();
    this.world.place(this.visualSpec("mesh", requireObject(description, "mesh")));
    this.syncWorld();
  }

  camera(description) {
    this.guard();
    const source = requireObject(description, "camera");
    this.world.setCamera(source);
    const next = this.world.cameras()[0];
    lookAt([next.x, next.y, next.z], [next.targetX, next.targetY, next.targetZ]);
    this.cameraState = next;
  }

  set(id, description) {
    this.guard();
    if (typeof id !== "string" || id === "") {
      throw new Error("set requires a graphics object id.");
    }
    const source = requireObject(description, "set");
    const fields = {};
    for (const name of poseNames.concat(spriteNames, meshNames)) {
      if (source[name] !== undefined && fields[name] === undefined) fields[name] = source[name];
    }
    if (source.image !== undefined) fields.image = this.api.resolveImage(source.image);
    if (source.parent !== undefined) fields.parent = source.parent;
    this.world.set(id, fields);
    this.syncWorld();
  }

  get(id) {
    this.guard();
    if (typeof id !== "string" || id === "") {
      throw new Error("get requires a graphics object id.");
    }
    const visual = this.world.visual(id);
    const description = {
      kind: visual.kind,
      x: visual.x,
      y: visual.y,
      z: visual.z,
      width: visual.width,
      height: visual.height,
      color: visual.color,
    };
    if (visual.kind === "mesh") {
      description.shape = visual.shape;
      description.depth = visual.depth;
      description.rotationX = visual.rotationX;
      description.rotationY = visual.rotationY;
      description.rotationZ = visual.rotationZ;
    } else {
      description.rotation = visual.rotation;
      description.anchorX = visual.anchorX;
      description.anchorY = visual.anchorY;
      description.circle = visual.circle;
      description.image = visual.image;
    }
    return description;
  }

  node(id) {
    this.guard();
    return this.world.node(id);
  }

  instantiate(description) {
    this.guard();
    const source = requireObject(description, "instantiate");
    const placement = { ...source };
    if (placement.id === undefined || placement.id === "") placement.id = this.world.uniqueId();
    const base = this.scenePath !== "" ? this.scenePath : "app.scene";
    const loaded = loadScene({ objects: [placement] }, base, (path) => this.readResource(path));
    const before = new Set(this.world.order);
    try {
      this.world.place(loaded.placements[0]);
      this.world.drain((call) => this.invokeCall(call));
    } catch (error) {
      this.discardFresh(before);
      throw error;
    }
    this.syncWorld();
    return loaded.placements[0].id;
  }

  setPause(paused) {
    this.guard();
    this.world.setPause(paused);
  }

  setTimeScale(scale) {
    this.guard();
    this.world.setTimeScale(scale);
  }

  time() {
    this.guard();
    return this.world.timeValue();
  }

  remove(id) {
    this.guard();
    if (typeof id !== "string" || id === "") {
      throw new Error(`No graphics object with id '${id}'.`);
    }
    this.world.remove(id);
    this.world.drain((call) => this.invokeCall(call));
    this.syncWorld();
  }

  readResource(path) {
    if (this.api.resources === null || typeof this.api.resources.readText !== "function") {
      throw new Error(`Embedded resource '${path}' was not found.`);
    }
    return this.api.resources.readText(path);
  }

  invokeCall(call) {
    let handler = this.behaviors.get(call.source);
    if (handler === undefined) {
      try {
        handler = new Function("event", call.source);
      } catch (error) {
        const message = error && error.message ? error.message : String(error);
        this.api.reportScript(call.source, `JavaScript action failed: ${message}`);
        return;
      }
      this.behaviors.set(call.source, handler);
    }
    try {
      handler(call.event);
    } catch (error) {
      const message = error && error.message ? error.message : String(error);
      this.api.reportScript(call.source, `JavaScript action failed: ${message}`);
    }
  }

  discardFresh(before) {
    for (const id of [...this.world.order]) {
      if (!before.has(id)) this.world.discard(id);
    }
  }

  syncWorld() {
    const visuals = this.world.visuals();
    const listed = new Set(visuals.map((visual) => visual.id));
    for (const visual of visuals) {
      const color = parseHex(visual.color);
      const node = {
        kind: visual.kind,
        id: visual.id,
        x: visual.x,
        y: visual.y,
        z: visual.z ?? 0,
        width: visual.width,
        height: visual.height,
        color,
        image: visual.image ?? "",
      };
      if (visual.kind === "mesh") {
        node.shape = visual.shape;
        node.depth = visual.depth;
        node.rotationX = visual.rotationX;
        node.rotationY = visual.rotationY;
        node.rotationZ = visual.rotationZ;
      } else {
        node.rotation = visual.rotation;
        node.anchorX = visual.anchorX;
        node.anchorY = visual.anchorY;
        node.circle = visual.circle;
        node.image = this.api.resolveImage(visual.image || "");
      }
      this.nodes.set(visual.id, node);
    }
    for (const id of [...this.nodes.keys()]) {
      if (!listed.has(id)) this.nodes.delete(id);
    }
    this.order = visuals.map((visual) => visual.id);
    const cameras = this.world.cameras();
    if (cameras.length > 0) this.cameraState = cameras[0];
  }

  stepWorld(time) {
    if (this.world.isPaused()) return;
    const dt = this.lastDrawn === null ? 0 : Math.max(0, time - this.lastDrawn);
    this.world.beginFrame(dt);
    this.world.drain((call) => this.invokeCall(call));
    this.world.queuePhase("update");
    this.world.drain((call) => this.invokeCall(call));
    this.world.queuePhase("lateUpdate");
    this.world.drain((call) => this.invokeCall(call));
  }

  onFrame(handler) {
    this.guard();
    if (handler === null || handler === undefined) {
      this.frameHandler = null;
      return;
    }
    if (typeof handler !== "function") throw new Error("onFrame requires a function.");
    this.frameHandler = handler;
    this.api.schedule(this);
  }

  onPointer(handler) {
    this.guard();
    if (handler === null || handler === undefined) {
      this.pointerHandler = null;
      return;
    }
    if (typeof handler !== "function") throw new Error("onPointer requires a function.");
    this.pointerHandler = handler;
  }

  guard() {
    if (this.failed) throw new Error("Graphics is unavailable.");
  }

  background() {
    return parseCssColor(this.canvas.style.backgroundColor) ||
      parseHex(this.canvas.dataset.graphicsBackground || "") ||
      [16 / 255, 20 / 255, 24 / 255, 1];
  }

  draw(time) {
    if (this.failed || !this.canvas.isConnected) return;
    const width = this.canvas.clientWidth;
    const height = this.canvas.clientHeight;
    if (width < 1 || height < 1) return;
    this.stepWorld(time);
    this.lastDrawn = time;
    this.syncWorld();
    if (!this.world.isPaused() && this.frameHandler !== null) {
      try {
        this.frameHandler({ time, width, height });
      } catch (error) {
        this.frameHandler = null;
        this.api.report(error);
      }
    }
    let gl;
    try {
      gl = this.ensureGl();
    } catch (error) {
      this.api.report(error);
      return;
    }
    const pixelScale = window.devicePixelRatio || 1;
    const bufferWidth = Math.max(1, Math.round(width * pixelScale));
    const bufferHeight = Math.max(1, Math.round(height * pixelScale));
    if (this.canvas.width !== bufferWidth || this.canvas.height !== bufferHeight) {
      this.canvas.width = bufferWidth;
      this.canvas.height = bufferHeight;
    }
    const clear = this.background();
    gl.viewport(0, 0, bufferWidth, bufferHeight);
    gl.clearColor(clear[0], clear[1], clear[2], 1);
    gl.enable(gl.DEPTH_TEST);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.CULL_FACE);
    gl.cullFace(gl.BACK);
    gl.frontFace(gl.CCW);
    const aspect = bufferWidth / bufferHeight;
    let view;
    try {
      view = lookAt(
        [this.cameraState.x, this.cameraState.y, this.cameraState.z],
        [this.cameraState.targetX, this.cameraState.targetY, this.cameraState.targetZ],
      );
    } catch (error) {
      this.api.report(error);
      return;
    }
    const projection = perspective(this.cameraState.fov, aspect, 0.1, 100);
    const viewProjection = multiply(projection, view);
    const mesh = this.meshProgram;
    gl.useProgram(mesh);
    gl.bindVertexArray(this.boxVao);
    const mvpLocation = gl.getUniformLocation(mesh, "u_mvp");
    const modelLocation = gl.getUniformLocation(mesh, "u_model");
    const meshColor = gl.getUniformLocation(mesh, "u_color");
    for (const id of this.order) {
      const node = this.nodes.get(id);
      if (node === undefined || node.kind !== "mesh") continue;
      const model = multiply(
        translation(node.x, node.y, node.z),
        multiply(
          rotationZ(node.rotationZ),
          multiply(rotationY(node.rotationY), multiply(rotationX(node.rotationX), scale(node.width, node.height, node.depth))),
        ),
      );
      gl.uniformMatrix4fv(modelLocation, false, model);
      gl.uniformMatrix4fv(mvpLocation, false, multiply(viewProjection, model));
      gl.uniform4fv(meshColor, node.color);
      gl.drawArrays(gl.TRIANGLES, 0, 36);
    }
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.CULL_FACE);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    const sprite = this.spriteProgram;
    gl.useProgram(sprite);
    gl.bindVertexArray(this.quadVao);
    gl.uniform2f(gl.getUniformLocation(sprite, "u_resolution"), bufferWidth, bufferHeight);
    gl.uniform1f(gl.getUniformLocation(sprite, "u_scale"), pixelScale);
    const rect = gl.getUniformLocation(sprite, "u_rect");
    const anchor = gl.getUniformLocation(sprite, "u_anchor");
    const rotation = gl.getUniformLocation(sprite, "u_rotation");
    const circle = gl.getUniformLocation(sprite, "u_circle");
    const spriteColor = gl.getUniformLocation(sprite, "u_color");
    gl.activeTexture(gl.TEXTURE0);
    gl.uniform1i(gl.getUniformLocation(sprite, "u_image"), 0);
    for (const id of this.order) {
      const node = this.nodes.get(id);
      if (node === undefined || node.kind !== "sprite") continue;
      gl.uniform4f(rect, node.x, node.y, node.width, node.height);
      gl.uniform2f(anchor, node.anchorX, node.anchorY);
      gl.uniform1f(rotation, node.rotation * Math.PI / 180);
      gl.uniform1f(circle, node.circle ? 1 : 0);
      gl.uniform4fv(spriteColor, node.color);
      gl.bindTexture(gl.TEXTURE_2D, this.textureFor(gl, node.image));
      gl.drawArrays(gl.TRIANGLES, 0, 6);
    }
    gl.disable(gl.BLEND);
    gl.bindVertexArray(null);
  }
}

export class GraphicsApi {
  constructor(resources) {
    this.stages = new Map();
    this.looping = false;
    this.reported = false;
    this.resources = resources || null;
    this.bitmaps = new Map();
  }

  applyScene(stage, scenePath) {
    const doc = readJson(stage.readResource(scenePath), "Scene", scenePath);
    const loaded = loadScene(doc, scenePath, (path) => stage.readResource(path));
    const before = new Set(stage.world.order);
    try {
      for (const placement of loaded.placements) stage.world.place(placement);
      stage.world.drain((call) => stage.invokeCall(call));
      if (loaded.camera !== null) stage.world.setCamera(loaded.camera);
      stage.syncWorld();
    } catch (error) {
      stage.discardFresh(before);
      stage.syncWorld();
      throw error;
    }
  }

  resolveImage(raw) {
    if (raw === "") return "";
    if (typeof raw !== "string") throw new Error("image must be a string.");
    const path = normalizeResourcePath(raw);
    const extension = path.slice(path.lastIndexOf(".")).toLowerCase();
    if (extension !== ".png" && extension !== ".jpg" && extension !== ".jpeg" && extension !== ".gif") {
      throw new Error("image must be a JPEG, PNG, or GIF file.");
    }
    if (!this.bitmaps.has(path)) {
      if (this.resources === null || typeof this.resources.readBytes !== "function") {
        throw new Error(`Embedded resource '${path}' was not found.`);
      }
      const bytes = this.resources.readBytes(path);
      const mime = extension === ".png" ? "image/png" : extension === ".gif" ? "image/gif" : "image/jpeg";
      const pending = createImageBitmap(new Blob([bytes], { type: mime })).then((bitmap) => {
        this.bitmaps.set(path, bitmap);
        return bitmap;
      }).catch((error) => {
        this.bitmaps.delete(path);
        this.report(error);
      });
      this.bitmaps.set(path, pending);
    }
    return path;
  }

  view(id) {
    if (typeof id !== "string" || id === "") {
      throw new Error("view requires a graphics control id.");
    }
    const existing = this.stages.get(id);
    if (existing !== undefined) {
      existing.guard();
      return existing;
    }
    const canvas = document.querySelector(`[data-graphics-id="${CSS.escape(id)}"]`);
    if (canvas === null) {
      throw new Error(`No graphics control with id '${id}'. Call api.graphics.view from onReady.`);
    }
    const stage = new GraphicsStage(this, canvas);
    const scene = canvas.dataset.graphicsScene;
    if (typeof scene === "string" && scene !== "") this.applyScene(stage, scene);
    stage.ensureGl();
    this.stages.set(id, stage);
    this.schedule(stage);
    return stage;
  }

  schedule() {
    if (this.looping) return;
    this.looping = true;
    const tick = (now) => {
      const seconds = now / 1000;
      let live = false;
      for (const stage of this.stages.values()) {
        if (stage.canvas.isConnected && !stage.failed) {
          live = true;
          stage.draw(seconds);
        }
      }
      if (live) requestAnimationFrame(tick);
      else this.looping = false;
    };
    requestAnimationFrame(tick);
  }

  reportScript(source, message) {
    console.error(message);
    if (this.scriptReports === undefined) this.scriptReports = new Set();
    if (this.scriptReports.has(source)) return;
    this.scriptReports.add(source);
    const held = this.reported;
    this.reported = false;
    this.report(new Error(message));
    this.reported = held;
  }

  report(error) {
    if (this.reported) return;
    this.reported = true;
    const message = error instanceof Error ? error.message : String(error);
    console.error(message);
    const dialog = document.createElement("dialog");
    dialog.className = "message-box";
    const title = document.createElement("h2");
    title.className = "message-box-title";
    title.textContent = "Script";
    const body = document.createElement("p");
    body.className = "message-box-body";
    body.textContent = message;
    const button = document.createElement("button");
    button.type = "button";
    button.className = "message-box-confirm";
    button.textContent = "OK";
    button.addEventListener("click", () => dialog.close());
    dialog.append(title, body, button);
    document.body.append(dialog);
    dialog.showModal();
  }
}
