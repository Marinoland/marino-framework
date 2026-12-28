/* 32 voices plus one reserved legacy voice. Output is the sum of the
 * voices, clamped to the device range. Sample rate is the device rate.
 * Linear resampling converts a clip recorded at another rate.
 * api.sound.play uses only the legacy voice. */

export const VOICE_COUNT = 32;

function emptyVoice() {
  return {
    active: false,
    samples: null,
    rate: 44100,
    cursor: 0,
    volume: 1,
    pitch: 1,
    loop: false,
    group: "sfx",
    spatial: 0,
    reference: 5,
    pan: 0,
    distance: 0,
    id: "",
  };
}

export function createMixer(rate) {
  const voices = [];
  for (let index = 0; index < VOICE_COUNT; index += 1) voices.push(emptyVoice());
  return {
    rate: rate > 0 ? rate : 44100,
    voices,
    legacy: emptyVoice(),
    groups: { master: 1, music: 1, sfx: 1 },
  };
}

export function synthesizeNotes(notes, rate, id) {
  const sampleRate = rate > 0 ? rate : 44100;
  let seconds = 0;
  for (const note of notes) seconds += note[1];
  const count = Math.max(1, Math.round(seconds * sampleRate));
  const samples = new Float32Array(count);
  let at = 0;
  for (const note of notes) {
    const frequency = note[0];
    const frames = Math.max(1, Math.round(note[1] * sampleRate));
    for (let index = 0; index < frames && at < count; index += 1) {
      if (frequency > 0) {
        samples[at] = Math.sin((2 * Math.PI * frequency * index) / sampleRate) * 0.35;
      }
      at += 1;
    }
  }
  return { samples, rate: sampleRate, id: id || "" };
}

function assignVoice(voice, buffer, options) {
  const fields = options || {};
  voice.active = true;
  voice.samples = buffer.samples;
  voice.rate = buffer.rate > 0 ? buffer.rate : 44100;
  voice.cursor = 0;
  voice.volume = fields.volume === undefined ? 1 : fields.volume;
  voice.pitch = fields.pitch > 0 ? fields.pitch : 1;
  voice.loop = fields.loop === true;
  voice.group = fields.group || "sfx";
  voice.spatial = fields.spatial === undefined ? 0 : fields.spatial;
  voice.reference = fields.reference > 0 ? fields.reference : 5;
  voice.pan = fields.pan || 0;
  voice.distance = fields.distance || 0;
  voice.id = buffer.id || "";
}

function remainingTime(voice) {
  if (!voice.samples || voice.samples.length === 0) return 0;
  const left = Math.max(0, voice.samples.length - voice.cursor);
  return left / (voice.rate * voice.pitch);
}

function heardOf(mixer, voice) {
  return heardVolume(mixer, voice);
}

function stealVoice(mixer) {
  const active = mixer.voices.filter((voice) => voice.active);
  const quiet = active.filter((voice) => !voice.loop);
  const pool = quiet.length > 0 ? quiet : active;
  if (pool.length === 0) return mixer.voices[0];
  if (quiet.length > 0) {
    pool.sort((left, right) => heardOf(mixer, left) - heardOf(mixer, right));
    return pool[0];
  }
  pool.sort((left, right) => remainingTime(left) - remainingTime(right));
  return pool[0];
}

export function playVoice(mixer, buffer, options) {
  let voice = mixer.voices.find((item) => !item.active);
  if (voice === undefined) voice = stealVoice(mixer);
  assignVoice(voice, buffer, options);
  return voice;
}

export function playLegacy(mixer, buffer) {
  assignVoice(mixer.legacy, buffer, { group: "master", spatial: 0, volume: 1, pitch: 1, loop: false });
  return mixer.legacy;
}

export function stopLegacy(mixer) {
  mixer.legacy.active = false;
  mixer.legacy.samples = null;
  mixer.legacy.cursor = 0;
  mixer.legacy.id = "";
}

export function advanceMixer(mixer, seconds) {
  const deviceFrames = seconds * mixer.rate;
  const voices = mixer.voices.concat([mixer.legacy]);
  for (const voice of voices) {
    if (!voice.active || voice.samples === null || voice.samples.length === 0) continue;
    const clipFrames = deviceFrames * (voice.rate / mixer.rate) * voice.pitch;
    voice.cursor += clipFrames;
    const length = voice.samples.length;
    if (voice.loop) {
      voice.cursor %= length;
    } else if (voice.cursor >= length) {
      voice.cursor = length;
      voice.active = false;
    }
  }
}

export function sampleAt(voice, cursor) {
  const samples = voice.samples;
  if (!samples || samples.length === 0) return 0;
  const length = samples.length;
  let index = cursor;
  if (voice.loop) index = ((index % length) + length) % length;
  if (index >= length - 1) return samples[length - 1];
  const left = Math.floor(index);
  const fraction = index - left;
  const right = Math.min(length - 1, left + 1);
  return samples[left] + (samples[right] - samples[left]) * fraction;
}

export function spatialGain(distance, reference, spatial) {
  const span = reference > 0 ? reference : 5;
  const attenuated = Math.min(1, span / Math.max(span, distance));
  const amount = spatial < 0 ? 0 : spatial > 1 ? 1 : spatial;
  return (1 - amount) + amount * attenuated;
}

export function panGains(localX) {
  const pan = localX < -1 ? -1 : localX > 1 ? 1 : localX;
  return {
    left: Math.max(0, Math.min(1, 0.5 - pan / 2)),
    right: Math.max(0, Math.min(1, 0.5 + pan / 2)),
  };
}

export function heardVolume(mixer, voice) {
  const master = mixer.groups.master;
  if (voice === mixer.legacy) return voice.volume * master;
  const group = mixer.groups[voice.group];
  const groupGain = group === undefined ? 1 : group;
  const gain = spatialGain(voice.distance || 0, voice.reference, voice.spatial || 0);
  return voice.volume * groupGain * master * gain;
}

export function mixSample(mixer, cursorScale) {
  let sum = 0;
  const voices = mixer.voices.concat([mixer.legacy]);
  for (const voice of voices) {
    if (!voice.active) continue;
    const gain = heardVolume(mixer, voice);
    sum += sampleAt(voice, voice.cursor) * gain * (cursorScale === undefined ? 1 : cursorScale);
  }
  if (sum > 1) return 1;
  if (sum < -1) return -1;
  return sum;
}

export function setMix(mixer, group, volume) {
  if (group !== "master" && group !== "music" && group !== "sfx") {
    throw new Error(`Unknown mix group '${group}'.`);
  }
  if (typeof volume !== "number" || !Number.isFinite(volume) || volume < 0 || volume > 1) {
    throw new Error("volume must be from 0 through 1.");
  }
  mixer.groups[group] = volume;
}
