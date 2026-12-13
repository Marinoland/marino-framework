// Screen axes, including gravity: +x toward the right edge, +y toward the top,
// +z out of the screen toward the user. Values are meters per second squared.

export class AccelerometerApi {
  constructor() {
    this.sample = { x: 0, y: 0, z: 0, available: false };
    this.onMotion = (event) => {
      const accel = event.accelerationIncludingGravity;
      if (!accel) return;
      const x = accel.x;
      const y = accel.y;
      const z = accel.z;
      if (!Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(z)) return;
      this.sample = { x, y, z, available: true };
    };
    if (typeof window !== "undefined" && typeof window.addEventListener === "function") {
      window.addEventListener("devicemotion", this.onMotion);
    }
  }

  reading() {
    const sample = this.sample;
    return {
      x: sample.x,
      y: sample.y,
      z: sample.z,
      available: sample.available,
    };
  }
}
