/* Scene audio. The live stage uses the sound API mixer when both are built.
 * A graphics world without that mixer keeps its own. */

import { createMixer } from "./sound-mixer.js";

export function sceneMixer(shared) {
  return shared || createMixer(44100);
}
