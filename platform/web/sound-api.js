import { normalizeResourcePath } from "./resource-codec.js";
import { createMixer, playLegacy, stopLegacy, synthesizeNotes } from "./sound-mixer.js";

const SOUNDS = {
  tap: [[740, 0.05]],
  place: [[523, 0.045], [784, 0.075]],
  conflict: [[196, 0.07], [0, 0.03], [155, 0.1]],
  clear: [[440, 0.04], [294, 0.07]],
  solved: [[523, 0.07], [659, 0.07], [784, 0.07], [1046, 0.14]],
  new: [[392, 0.06], [523, 0.06], [659, 0.1]],
  denied: [[140, 0.11]],
};

export class SoundApi {
  constructor(resources) {
    this.context = null;
    this.warned = false;
    this.resources = resources || null;
    this.clips = new Map();
    this.playing = null;
    this.mixer = createMixer(44100);
  }

  stop() {
    stopLegacy(this.mixer);
    if (this.playing !== null) {
      try {
        this.playing.stop();
      } catch (error) {
        this.playing = null;
      }
      this.playing = null;
    }
  }

  ensureContext() {
    const AudioContext = window.AudioContext || window.webkitAudioContext;
    if (AudioContext === undefined) {
      throw new Error("Web Audio is unavailable.");
    }
    if (this.context === null) {
      this.context = new AudioContext();
    }
    if (this.context.state === "suspended" && this.resumePending !== true) {
      this.resumePending = true;
      this.context.resume().then(() => {
        this.resumePending = false;
      }).catch(() => {
        this.resumePending = false;
      });
    }
    return this.context;
  }

  playClip(name) {
    const path = normalizeResourcePath(name);
    if (this.resources === null || typeof this.resources.readBytes !== "function") {
      throw new Error(`Embedded resource '${path}' was not found.`);
    }
    const bytes = this.resources.readBytes(path);
    const audio = this.ensureContext();
    const start = (buffer) => {
      if (this.playing !== null) {
        try {
          this.playing.stop();
        } catch (error) {
          this.playing = null;
        }
      }
      const source = audio.createBufferSource();
      source.buffer = buffer;
      source.connect(audio.destination);
      source.start();
      this.playing = source;
      source.onended = () => {
        if (this.playing === source) this.playing = null;
      };
    };
    const cached = this.clips.get(path);
    if (cached instanceof AudioBuffer) {
      start(cached);
      return;
    }
    if (cached !== undefined) return;
    const copy = bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength);
    const pending = audio.decodeAudioData(copy).then((buffer) => {
      this.clips.set(path, buffer);
      start(buffer);
    }).catch((error) => {
      this.clips.delete(path);
      if (!this.warned) {
        console.warn("Sounds will be silent.", error);
        this.warned = true;
      }
    });
    this.clips.set(path, pending);
  }

  play(name) {
    if (typeof name !== "string" || name === "") {
      throw new Error("sound.play requires a sound name.");
    }
    const notes = SOUNDS[name];
    const wav = name.length >= 4 && name.slice(-4).toLowerCase() === ".wav";
    if (notes === undefined && !wav) throw new Error(`Unknown sound '${name}'.`);
    if (notes !== undefined) playLegacy(this.mixer, synthesizeNotes(notes, this.mixer.rate, name));
    else playLegacy(this.mixer, { samples: new Float32Array([0]), rate: this.mixer.rate, id: name });
    if (typeof window === "undefined") return;
    if (wav) {
      try {
        this.playClip(name);
      } catch (error) {
        if (String(error && error.message).indexOf("Embedded resource") === 0) throw error;
        if (!this.warned) {
          console.warn("Sounds will be silent.", error);
          this.warned = true;
        }
      }
      return;
    }
    try {
      const audio = this.ensureContext();
      let when = audio.currentTime;
      for (const note of notes) {
        const frequency = note[0];
        const seconds = note[1];
        if (frequency > 0) {
          const oscillator = audio.createOscillator();
          const gain = audio.createGain();
          oscillator.type = "sine";
          oscillator.frequency.value = frequency;
          gain.gain.setValueAtTime(0.0001, when);
          gain.gain.linearRampToValueAtTime(0.35, when + Math.min(0.01, seconds / 4));
          gain.gain.linearRampToValueAtTime(0.0001, when + seconds);
          oscillator.connect(gain);
          gain.connect(audio.destination);
          oscillator.start(when);
          oscillator.stop(when + seconds);
        }
        when += seconds;
      }
    } catch (error) {
      if (!this.warned) {
        console.warn("Sounds will be silent.", error);
        this.warned = true;
      }
    }
  }
}
