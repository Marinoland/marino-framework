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
  constructor() {
    this.context = null;
    this.warned = false;
  }

  play(name) {
    if (typeof name !== "string" || name === "") {
      throw new Error("sound.play requires a sound name.");
    }
    const notes = SOUNDS[name];
    if (notes === undefined) {
      throw new Error(`Unknown sound '${name}'.`);
    }
    try {
      const AudioContext = window.AudioContext || window.webkitAudioContext;
      if (AudioContext === undefined) {
        throw new Error("Web Audio is unavailable.");
      }
      if (this.context === null) {
        this.context = new AudioContext();
      }
      const audio = this.context;
      if (audio.state === "suspended") {
        audio.resume().catch(() => {});
      }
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
