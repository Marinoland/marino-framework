/* No-op physics hooks. graphics-physics2d.js and graphics-physics3d.js replace
 * these functions when those units are in the build. */

export const physics2d = {
  stepBodies() {
    return [];
  },
  raycast2d() {
    return null;
  },
  overlap2d() {
    return [];
  },
  moveCharacter(body, dx, dy) {
    return { x: body.x + dx, y: body.y + dy, grounded: false };
  },
};

export const physics3d = {
  stepBodies3d() {
    return [];
  },
  raycast3d() {
    return null;
  },
  move3d(body, dx, dy, dz) {
    return { x: body.x + dx, y: body.y + dy, z: body.z + dz, grounded: false };
  },
};
