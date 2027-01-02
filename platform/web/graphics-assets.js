/* Cooked meshes, materials, and skin documents. world-model.js imports this for a graphics-assets build. */
import { assetSim } from "./sim-hooks.js";

export function decodeMesh(bytes, path) {
  const label = path || "";
  const fail = () => { throw new Error(`Mesh '${label}' is not a Marino mesh.`); };
  if (!(bytes instanceof Uint8Array) || bytes.length < 20) fail();
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const magic = String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]);
  const version = view.getUint32(4, true);
  if (magic !== "MMSH" || version !== 1) fail();
  const vertices = view.getUint32(8, true);
  const indexCount = view.getUint32(12, true);
  const flags = view.getUint32(16, true);
  if (vertices === 0 || vertices > 65535 || indexCount === 0 || indexCount % 3 !== 0 || (flags & ~1) !== 0) fail();
  const normals = (flags & 1) !== 0;
  const stride = normals ? 32 : 20;
  const payload = vertices * stride + indexCount * 2;
  const header = bytes.length === payload + 20 ? 20 : bytes.length === payload + 24 ? 24 : 0;
  if (header === 0) fail();
  const source = new Float32Array(vertices * 6);
  const sourceUvs = new Float32Array(vertices * 2);
  let offset = header;
  for (let index = 0; index < vertices; index += 1) {
    for (let axis = 0; axis < 3; axis += 1) {
      const value = view.getFloat32(offset + axis * 4, true);
      if (!Number.isFinite(value)) fail();
      source[index * 6 + axis] = value;
    }
    if (normals) {
      for (let axis = 0; axis < 3; axis += 1) {
        const value = view.getFloat32(offset + 12 + axis * 4, true);
        if (!Number.isFinite(value)) fail();
        source[index * 6 + 3 + axis] = value;
      }
    }
    const uvOffset = offset + (normals ? 24 : 12);
    for (let axis = 0; axis < 2; axis += 1) {
      const value = view.getFloat32(uvOffset + axis * 4, true);
      if (!Number.isFinite(value)) fail();
      sourceUvs[index * 2 + axis] = value;
    }
    offset += stride;
  }
  const indices = [];
  for (let index = 0; index < indexCount; index += 1) {
    const value = view.getUint16(offset, true);
    if (value >= vertices) fail();
    indices.push(value);
    offset += 2;
  }
  const positions = [];
  for (let index = 0; index < vertices; index += 1) {
    positions.push(source[index * 6], source[index * 6 + 1], source[index * 6 + 2]);
  }
  const meshVertices = [];
  const meshUvs = [];
  for (const index of indices) {
    for (let axis = 0; axis < 6; axis += 1) meshVertices.push(source[index * 6 + axis]);
    meshUvs.push(sourceUvs[index * 2], sourceUvs[index * 2 + 1]);
  }
  if (!normals) {
    for (let index = 0; index < meshVertices.length; index += 18) {
      const ax = meshVertices[index + 6] - meshVertices[index];
      const ay = meshVertices[index + 7] - meshVertices[index + 1];
      const az = meshVertices[index + 8] - meshVertices[index + 2];
      const bx = meshVertices[index + 12] - meshVertices[index];
      const by = meshVertices[index + 13] - meshVertices[index + 1];
      const bz = meshVertices[index + 14] - meshVertices[index + 2];
      let nx = ay * bz - az * by;
      let ny = az * bx - ax * bz;
      let nz = ax * by - ay * bx;
      const length = Math.hypot(nx, ny, nz);
      if (length > 1e-20) { nx /= length; ny /= length; nz /= length; }
      else { nx = 0; ny = 1; nz = 0; }
      for (let vertex = 0; vertex < 3; vertex += 1) {
        meshVertices[index + vertex * 6 + 3] = nx;
        meshVertices[index + vertex * 6 + 4] = ny;
        meshVertices[index + vertex * 6 + 5] = nz;
      }
    }
  }
  return { vertices, indices, positions, meshVertices, meshUvs };
}

export function loadMaterial(document) {
  if (document === null || typeof document !== "object" || Array.isArray(document)) {
    throw new Error("a material must be an object.");
  }
  if (document.shader !== "lit" && document.shader !== "unlit") {
    throw new Error("shader must be lit or unlit.");
  }
  const blend = document.blend === undefined ? "opaque" : document.blend;
  if (blend !== "opaque" && blend !== "alpha") throw new Error('blend must be "opaque" or "alpha".');
  const cutoff = document.cutoff === undefined ? 0 : document.cutoff;
  if (typeof cutoff !== "number" || !Number.isFinite(cutoff) || cutoff < 0 || cutoff > 1) {
    throw new Error("cutoff must be from 0 through 1.");
  }
  return {
    shader: document.shader,
    color: typeof document.color === "string" ? document.color : "#ffffff",
    albedo: typeof document.albedo === "string" ? document.albedo : "",
    cutoff,
    blend,
  };
}

assetSim.defineMesh = (world, path, bytes) => {
  const decoded = decodeMesh(bytes, path);
  world.meshes.set(path, decoded);
  return decoded;
};

assetSim.defineMeshMeta = (world, path, document) => {
  if (document === null || typeof document !== "object") return null;
  if (document.skin !== undefined && document.skin !== null) {
    const skin = document.skin;
    if (typeof skin !== "object") throw new Error("skin must be an object.");
    if (Array.isArray(skin.bones) && skin.bones.length > 64) {
      throw new Error(`Skin '${path}' exceeds 64 bones.`);
    }
    world.meshSkins.set(path, { skin });
    return skin;
  }
  return null;
};

assetSim.defineMaterial = (world, path, document) => {
  const material = loadMaterial(document);
  world.materials.set(path, material);
  return material;
};
