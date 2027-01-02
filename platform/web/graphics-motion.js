/* Animation, timelines, parallax, and follow. world-model.js imports this for a graphics-motion build. */
import { motionSim } from "./sim-hooks.js";

function parallaxShift(previous, current, factor) {
  if (previous === null || previous === undefined) {
    return { x: 0, y: 0, z: 0 };
  }
  return {
    x: (current.x - previous.x) * (1 - factor.x),
    y: (current.y - previous.y) * (1 - factor.y),
    z: (current.z - previous.z) * (1 - factor.z),
  };
}

function timelineCrossings(previous, next, tracks) {
  return (tracks || []).filter((track) => previous < track.time && next >= track.time);
}

function smoothDamp(current, target, velocity, smooth, dt) {
  const smoothTime = Math.max(0.0001, smooth || 0);
  const omega = 2 / smoothTime;
  const x = omega * dt;
  const exp = 1 / (1 + x + 0.48 * x * x + 0.235 * x * x * x);
  const change = current - target;
  const temp = (velocity + omega * change) * dt;
  return {
    value: target + (change + temp) * exp,
    velocity: (velocity - omega * temp) * exp,
  };
}

function followAxes(camera, target, follow, velocity, dt) {
  function axis(current, goal, dead, speed) {
    const delta = goal - current;
    let error = 0;
    if (delta > dead) error = delta - dead;
    else if (delta < -dead) error = delta + dead;
    return smoothDamp(current, current + error, speed, follow.smooth, dt);
  }
  const x = axis(camera.x, target.x, follow.deadX || 0, velocity.x || 0);
  const y = axis(camera.y, target.y, follow.deadY || 0, velocity.y || 0);
  const z = axis(camera.z, target.z, follow.deadZ || 0, velocity.z || 0);
  return {
    x: x.value,
    y: y.value,
    z: z.value,
    velocity: { x: x.velocity, y: y.velocity, z: z.velocity },
  };
}

let host = null;

function defineClip(world, path, document) {
  if (typeof path !== "string" || path === "") throw new Error("Clip '' was not found.");
  const clip = host.loadClip(document);
  world.clips.set(path, clip);
  return clip;
}

function ensureClip(world, path) {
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
  return defineClip(world, path, document);
}

function applyWrite(world, node, path, value) {
  if (path.startsWith("bone:")) {
    const rest = path.slice("bone:".length);
    const dot = rest.lastIndexOf(".");
    if (dot <= 0) throw new Error(`clip path '${path}' is not a pose or component field.`);
    const name = rest.slice(0, dot);
    const field = rest.slice(dot + 1);
    const bone = world.nodes.get(name);
    if (bone === undefined || !host.poseKeys.includes(field)) {
      throw new Error(`clip path '${path}' is not a pose or component field.`);
    }
    bone.pose[field] = host.readPoseValue(field, value);
    return;
  }
  if (host.poseKeys.includes(path)) {
    node.pose[path] = host.readPoseValue(path, value);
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
    component.fields[name] = host.readFieldValue(value, name);
    return;
  }
  component[rest] = value;
}

function applyWrites(world, id, writes) {
  const node = host.nodeOrThrow(id, "sample");
  for (const write of writes) applyWrite(world, node, write.path, write.value);
}

function pushClip(world, node, source, time) {
  if (world.calls.length >= host.CALL_LIMIT) throw new Error("Too many script calls.");
  host.pushCall({ fields: {} }, source, "clip", node.id, false);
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

function setParameter(world, id, index, name, value) {
  const animator = animatorAt(host.nodeOrThrow(id, "setParameter"), index, "setParameter");
  const parameter = parameterOf(animator, name);
  if (parameter.kind === "trigger") throw new Error(`trigger '${name}' is set with setTrigger.`);
  if (parameter.kind === "boolean") {
    if (typeof value !== "boolean") throw new Error(`${name} must be a boolean.`);
    parameter.value = value;
    return;
  }
  parameter.value = host.finite(value, name);
}

function setTrigger(world, id, index, name) {
  const animator = animatorAt(host.nodeOrThrow(id, "setTrigger"), index, "setTrigger");
  const parameter = parameterOf(animator, name);
  if (parameter.kind !== "trigger") throw new Error(`parameter '${name}' is not a trigger.`);
  parameter.value = true;
}

function animator(world, id) {
  const node = host.nodeOrThrow(id, "animator");
  const found = node.components.find((item) => item.type === "animator");
  if (found === undefined) throw new Error(`Graphics object '${id}' has no animator.`);
  return { state: found.state || "", time: found.time || 0 };
}

function transitionMatches(animatorComponent, transition) {
  if (transition.from !== animatorComponent.state) return false;
  const parameter = animatorComponent.parameters[transition.parameter];
  if (parameter === undefined) return false;
  if (transition.op === "true") return parameter.value === true;
  if (transition.op === "false") return parameter.value === false;
  if (transition.op === "greater") return typeof parameter.value === "number" && parameter.value > transition.value;
  if (transition.op === "less") return typeof parameter.value === "number" && parameter.value < transition.value;
  return false;
}

function enterState(animatorComponent, name) {
  if (!animatorComponent.states.some((state) => state.name === name)) {
    throw new Error(`Unknown animator state '${name}'.`);
  }
  animatorComponent.state = name;
  animatorComponent.time = 0;
  animatorComponent.playing = true;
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

function timingClip(animatorComponent, state) {
  if (state.blend && Array.isArray(state.blend.clips) && state.blend.clips.length > 0) {
    const parameter = animatorComponent.parameters[state.blend.parameter];
    const value = parameter && typeof parameter.value === "number" ? parameter.value : 0;
    let chosen = state.blend.clips[0];
    for (const clip of state.blend.clips) {
      if (clip.at <= value) chosen = clip;
    }
    return chosen.clip;
  }
  return state.clip;
}

function applyBlend(world, node, animatorComponent, state, time) {
  const parameter = animatorComponent.parameters[state.blend.parameter];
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
  const leftWrites = host.sampleClip(ensureClip(world, animatorComponent.clips[left.clip]), time);
  const rightWrites = host.sampleClip(ensureClip(world, animatorComponent.clips[right.clip]), time);
  const rightByPath = new Map(rightWrites.map((item) => [item.path, item.value]));
  for (const write of leftWrites) {
    const other = rightByPath.get(write.path);
    const next = typeof write.value === "number" && typeof other === "number"
      ? write.value + (other - write.value) * weight
      : write.value;
    applyWrite(world, node, write.path, next);
  }
}

function playClip(world, node, animatorComponent, state, dt) {
  const clipName = timingClip(animatorComponent, state);
  const path = animatorComponent.clips[clipName];
  if (typeof path !== "string" || path === "") throw new Error(`Unknown clip '${clipName}'.`);
  const clip = ensureClip(world, path);
  const speed = state.speed;
  const loop = state.loop !== false;
  let time = animatorComponent.time || 0;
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
          pushClip(world, node, event.function, event.time);
        }
        time = loop ? end : Math.min(end, clip.length);
        if (loop && time >= clip.length) {
          time -= clip.length;
          for (const event of clip.events) {
            if (event.time === 0) pushClip(world, node, event.function, 0);
          }
        }
        left = 0;
      } else {
        for (const event of clipEvents(clip, time, clip.length, true)) {
          pushClip(world, node, event.function, event.time);
        }
        left -= clip.length - time;
        time = 0;
        for (const event of clip.events) {
          if (event.time === 0) pushClip(world, node, event.function, 0);
        }
      }
    } else {
      const end = time - left;
      if (!loop || end > 0) {
        const stop = Math.max(end, 0);
        for (const event of clipEvents(clip, time, stop, false)) {
          pushClip(world, node, event.function, event.time);
        }
        time = loop ? end : stop;
        if (loop && time <= 0) {
          time += clip.length;
          for (const event of clip.events) {
            if (event.time === 0) pushClip(world, node, event.function, 0);
          }
        }
        left = 0;
      } else {
        for (const event of clipEvents(clip, time, 0, false)) {
          pushClip(world, node, event.function, event.time);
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
  animatorComponent.time = time;
  if (state.blend) applyBlend(world, node, animatorComponent, state, time);
  else for (const write of host.sampleClip(clip, time)) applyWrite(world, node, write.path, write.value);
}

function sampleAnimators(world) {
  if (world.paused) return;
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
    for (const animatorComponent of node.components) {
      if (animatorComponent.type !== "animator" || animatorComponent.enabled === false) continue;
      if (animatorComponent.playing !== true) {
        const start = animatorComponent.default || (animatorComponent.states[0] ? animatorComponent.states[0].name : "");
        if (start === "") continue;
        enterState(animatorComponent, start);
      }
      const transition = (animatorComponent.transitions || []).find((item) => transitionMatches(animatorComponent, item));
      if (transition !== undefined) {
        const parameter = animatorComponent.parameters[transition.parameter];
        enterState(animatorComponent, transition.to);
        if (parameter && parameter.kind === "trigger") parameter.value = false;
      }
      const state = animatorComponent.states.find((item) => item.name === animatorComponent.state);
      if (state === undefined) continue;
      playClip(world, node, animatorComponent, state, world.frameDt);
    }
  }
}

function applyParallax(world) {
  const current = host.cameraPoint();
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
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

function defineTimeline(world, path, document) {
  host.requireObject(document, "a timeline must be an object.");
  const tracks = Array.isArray(document.tracks) ? document.tracks : [];
  const stored = {
    length: document.length === undefined ? 0 : host.finite(document.length, "length"),
    tracks: tracks.map((track) => {
      host.requireObject(track, "a timeline track must be an object.");
      return {
        kind: track.kind,
        id: typeof track.id === "string" ? track.id : "",
        state: typeof track.state === "string" ? track.state : "",
        path: typeof track.path === "string" ? track.path : "",
        scene: typeof track.scene === "string" ? track.scene : "",
        time: host.finite(track.time, "time"),
      };
    }),
  };
  world.timelines.set(path, stored);
  return stored;
}

function stepTimelines(world) {
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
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
        const animatorComponent = actor === undefined ? undefined : actor.components.find((item) => item.type === "animator");
        if (animatorComponent === undefined || !animatorComponent.states.some((state) => state.name === track.state)) {
          world.logs.push("Timeline track 'animator' is unavailable.");
          continue;
        }
        enterState(animatorComponent, track.state);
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

function timeline(world, id, action) {
  const node = host.nodeOrThrow(id, "timeline");
  const found = node.components.find((item) => item.type === "timeline");
  if (found === undefined) throw new Error(`Graphics object '${id}' has no timeline.`);
  if (action === "play") found.timelinePlaying = true;
  else if (action === "pause") found.timelinePlaying = false;
  else if (action === "stop") {
    found.timelinePlaying = false;
    found.clock = 0;
  } else throw new Error(`Unknown timeline action '${action}'.`);
}

function followFrame(world) {
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
    const follow = node.components.find((item) => item.type === "follow" && item.enabled !== false);
    if (follow === undefined) continue;
    const target = world.nodes.get(follow.target);
    if (target === undefined || target.removing) continue;
    const pose = host.worldPose(node);
    const goal = host.worldPose(target);
    const step = followAxes(pose, goal, follow, follow.followVelocity || { x: 0, y: 0, z: 0 }, world.frameDt);
    if (node.parentId === "") {
      node.pose.x = step.x;
      node.pose.y = step.y;
      node.pose.z = step.z;
    }
    follow.followVelocity = step.velocity;
  }
}

motionSim.bind = (value) => { host = value; };
motionSim.parallaxShift = parallaxShift;
motionSim.timelineCrossings = timelineCrossings;
motionSim.followAxes = followAxes;
motionSim.sampleAnimators = sampleAnimators;
motionSim.applyParallax = applyParallax;
motionSim.stepTimelines = stepTimelines;
motionSim.followFrame = followFrame;
motionSim.defineClip = defineClip;
motionSim.applyWrites = applyWrites;
motionSim.setParameter = setParameter;
motionSim.setTrigger = setTrigger;
motionSim.animator = animator;
motionSim.defineTimeline = defineTimeline;
motionSim.timeline = timeline;

export { parallaxShift, timelineCrossings, smoothDamp, followAxes };
