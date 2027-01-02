/* No-op tilemap, effect, motion, asset, and snapshot hooks. The graphics-tilemap,
 * graphics-fx, graphics-motion, graphics-assets, and graphics-snapshot modules
 * replace these when those units are in the build. Stepping does nothing.
 * Commands throw, so a script can tell the unit is absent. */

export const tilemapSim = {
  tileCoord() {
    throw new Error("Tilemaps are not in this build.");
  },
  tileSprites() {
    return [];
  },
  tileBoxes() {
    return [];
  },
  gridPath() {
    return null;
  },
  bakeNav() {
    return { cell: 0.3, radius: 0, polygons: [] };
  },
  navQuery() {
    return null;
  },
  tile() {
    throw new Error("Tilemaps are not in this build.");
  },
  setTile() {
    throw new Error("Tilemaps are not in this build.");
  },
  path() {
    throw new Error("Tilemaps are not in this build.");
  },
  defineTileset() {
    throw new Error("Tilemaps are not in this build.");
  },
  defineNavDoc() {
    throw new Error("Tilemaps are not in this build.");
  },
  defineNav() {
    throw new Error("Tilemaps are not in this build.");
  },
  navPath() {
    return null;
  },
  navBlock() {},
  navClear() {},
  collectBoxes() {
    return [];
  },
  bind() {},
};

export const fxSim = {
  emitParticles() {
    throw new Error("Effects are not in this build.");
  },
  stepEmitter() {},
  pushTrail(samples) {
    return samples || [];
  },
  emit() {
    throw new Error("Effects are not in this build.");
  },
  step() {},
  stepTrails() {},
  bind() {},
};

export const motionSim = {
  parallaxShift() {
    return { x: 0, y: 0, z: 0 };
  },
  timelineCrossings() {
    return [];
  },
  followAxes(camera) {
    return { x: camera.x, y: camera.y, z: camera.z, velocity: { x: 0, y: 0, z: 0 } };
  },
  sampleAnimators() {},
  applyParallax() {},
  stepTimelines() {},
  followFrame() {},
  defineClip() {
    throw new Error("Motion is not in this build.");
  },
  applyWrites() {
    throw new Error("Motion is not in this build.");
  },
  setParameter() {
    throw new Error("Motion is not in this build.");
  },
  setTrigger() {
    throw new Error("Motion is not in this build.");
  },
  animator() {
    throw new Error("Motion is not in this build.");
  },
  defineTimeline() {
    throw new Error("Motion is not in this build.");
  },
  timeline() {
    throw new Error("Motion is not in this build.");
  },
  bind() {},
};

export const assetSim = {
  defineMesh() {
    throw new Error("Mesh assets are not in this build.");
  },
  defineMeshMeta() {
    throw new Error("Mesh assets are not in this build.");
  },
  defineMaterial() {
    throw new Error("Mesh assets are not in this build.");
  },
};

export const snapshotSim = {
  capture() {
    throw new Error("Snapshots are not in this build.");
  },
  apply() {
    throw new Error("Snapshots are not in this build.");
  },
  stats() {
    throw new Error("Snapshots are not in this build.");
  },
  pool() {
    throw new Error("Pools are not in this build.");
  },
  acquire() {
    throw new Error("Pools are not in this build.");
  },
  release() {
    throw new Error("Pools are not in this build.");
  },
  bind() {},
};
