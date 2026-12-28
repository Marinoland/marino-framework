/* Frame snapshot of keys, pointers, the wheel, and named actions.
 * Events queue until beginFrame, which runs before fixed steps. */

const BUTTON = "button";
const AXIS2 = "axis2";
const PAD_BUTTONS = [
  "PadA", "PadB", "PadX", "PadY", "PadLeft", "PadRight", "PadUp", "PadDown",
  "PadStart", "PadBack", "PadLeftShoulder", "PadRightShoulder",
];
const PAD_STICKS = new Set(["PadLeftX", "PadLeftY", "PadRightX", "PadRightY"]);

function clampAxis(value) {
  if (value > 1) return 1;
  if (value < -1) return -1;
  return value;
}

export function applyDeadZone(value) {
  if (typeof value !== "number" || !Number.isFinite(value)) return 0;
  const clamped = clampAxis(value);
  if (Math.abs(clamped) < 0.15) return 0;
  return clamped;
}

function clampTrigger(value) {
  if (typeof value !== "number" || !Number.isFinite(value)) return 0;
  if (value < 0) return 0;
  if (value > 1) return 1;
  return value;
}

function requireObject(value, message) {
  if (value === null || typeof value !== "object" || Array.isArray(value)) {
    throw new Error(message);
  }
  return value;
}

function copyBinding(binding, kind) {
  requireObject(binding, "a binding must be an object.");
  const stored = { global: binding.global === true };
  if (kind === BUTTON) {
    if (typeof binding.code !== "string" || binding.code === "") {
      throw new Error("a button binding needs a code.");
    }
    stored.code = binding.code;
    return stored;
  }
  if (binding.sensor !== undefined || binding.axis !== undefined) {
    if (binding.sensor !== "accelerometer") throw new Error("a sensor binding must be accelerometer.");
    if (binding.axis !== "x" && binding.axis !== "y" && binding.axis !== "z") {
      throw new Error("a sensor axis must be x, y, or z.");
    }
    stored.sensor = "accelerometer";
    stored.axis = binding.axis;
  }
  for (const name of ["negativeX", "positiveX", "negativeY", "positiveY"]) {
    if (binding[name] !== undefined && typeof binding[name] !== "string") {
      throw new Error(`${name} must be a string.`);
    }
    stored[name] = typeof binding[name] === "string" ? binding[name] : "";
  }
  return stored;
}

function mapStandardPad(pad) {
  const buttons = {};
  const face = ["PadA", "PadB", "PadX", "PadY", "PadLeftShoulder", "PadRightShoulder"];
  for (let index = 0; index < face.length; index += 1) {
    const button = pad.buttons[index];
    buttons[face[index]] = !!(button && (button.pressed || button.value > 0.5));
  }
  const named = { 8: "PadBack", 9: "PadStart", 12: "PadUp", 13: "PadDown", 14: "PadLeft", 15: "PadRight" };
  for (const index of Object.keys(named)) {
    const button = pad.buttons[Number(index)];
    buttons[named[index]] = !!(button && (button.pressed || button.value > 0.5));
  }
  const axis = (index) => (pad.axes && typeof pad.axes[index] === "number" ? pad.axes[index] : 0);
  const trigger = (index) => {
    const button = pad.buttons[index];
    return button && typeof button.value === "number" ? button.value : 0;
  };
  return {
    connected: true,
    name: typeof pad.id === "string" ? pad.id : "",
    buttons,
    axes: {
      PadLeftX: axis(0),
      PadLeftY: -axis(1),
      PadRightX: axis(2),
      PadRightY: -axis(3),
      PadLeftTrigger: trigger(6),
      PadRightTrigger: trigger(7),
    },
  };
}

function browserPad() {
  if (typeof navigator === "undefined" || typeof navigator.getGamepads !== "function") return null;
  const pads = navigator.getGamepads();
  if (!pads) return null;
  for (const pad of pads) {
    if (pad && pad.connected === true) return mapStandardPad(pad);
  }
  return { connected: false, name: "", buttons: {}, axes: {} };
}

export function loadInputDocument(document) {
  requireObject(document, "input must be an object.");
  if (!Array.isArray(document.maps) || document.maps.length === 0) {
    throw new Error("input maps must be an array.");
  }
  const maps = [];
  const seenMaps = new Set();
  for (const map of document.maps) {
    requireObject(map, "an input map must be an object.");
    if (typeof map.name !== "string" || map.name === "") {
      throw new Error("an input map needs a name.");
    }
    if (seenMaps.has(map.name)) throw new Error(`input map '${map.name}' is listed twice.`);
    seenMaps.add(map.name);
    if (!Array.isArray(map.actions)) throw new Error("input actions must be an array.");
    const actions = [];
    const seenActions = new Set();
    for (const action of map.actions) {
      requireObject(action, "an input action must be an object.");
      if (typeof action.name !== "string" || action.name === "") {
        throw new Error("an input action needs a name.");
      }
      if (seenActions.has(action.name)) throw new Error(`action '${action.name}' is listed twice.`);
      seenActions.add(action.name);
      if (action.kind !== BUTTON && action.kind !== AXIS2) {
        throw new Error("an action kind must be button or axis2.");
      }
      if (!Array.isArray(action.bindings) || action.bindings.length === 0) {
        throw new Error("an action needs bindings.");
      }
      actions.push({
        name: action.name,
        kind: action.kind,
        bindings: action.bindings.map((binding) => copyBinding(binding, action.kind)),
      });
    }
    maps.push({ name: map.name, actions });
  }
  return maps;
}

export function createInput() {
  const pending = [];
  const down = new Set();
  const rawDown = new Set();
  const pressed = new Set();
  const released = new Set();
  const pointers = [];
  let wheelX = 0;
  let wheelY = 0;
  let opened = false;
  let maps = [];
  let active = 0;
  let padConnected = false;
  let padName = "";
  let sensorReader = null;
  let provider = null;
  const axes = new Map();
  const actionWas = new Map();
  const actionPressed = new Set();
  const actionReleased = new Set();

  function held(code, global) {
    return (global ? rawDown : down).has(code);
  }

  function findAction(name) {
    const map = maps[active];
    if (map === undefined) throw new Error(`Unknown action '${name}'.`);
    const action = map.actions.find((item) => item.name === name);
    if (action === undefined) throw new Error(`Unknown action '${name}'.`);
    return action;
  }

  function buttonValue(action) {
    let value = 0;
    for (const binding of action.bindings) {
      if (held(binding.code, binding.global)) value = 1;
    }
    return value;
  }

  function sideValue(code, sign, global) {
    if (!code) return 0;
    if (axes.has(code)) {
      const value = axes.get(code);
      return sign < 0 ? Math.max(0, -value) : Math.max(0, value);
    }
    return held(code, global) ? 1 : 0;
  }

  function sensorValue(binding) {
    if (binding.sensor !== "accelerometer" || typeof sensorReader !== "function") return 0;
    const reading = sensorReader();
    if (reading === null || typeof reading !== "object" || reading.available !== true) return 0;
    const raw = reading[binding.axis];
    if (typeof raw !== "number" || !Number.isFinite(raw)) return 0;
    return clampAxis(raw / 9.81);
  }

  function axisValue(action) {
    let x = 0;
    let y = 0;
    for (const binding of action.bindings) {
      x -= sideValue(binding.negativeX, -1, binding.global);
      x += sideValue(binding.positiveX, 1, binding.global);
      y -= sideValue(binding.negativeY, -1, binding.global);
      y += sideValue(binding.positiveY, 1, binding.global);
      const sample = sensorValue(binding);
      if (binding.axis === "y") y += sample;
      else if (binding.sensor) x += sample;
    }
    return { x: clampAxis(x), y: clampAxis(y) };
  }

  function applyPad(device) {
    const next = new Set();
    if (device && device.connected === true) {
      padConnected = true;
      padName = typeof device.name === "string" ? device.name : "";
      const buttons = device.buttons || {};
      for (const code of PAD_BUTTONS) {
        if (buttons[code] === true) next.add(code);
      }
      axes.clear();
      const source = device.axes || {};
      for (const code of Object.keys(source)) {
        axes.set(code, PAD_STICKS.has(code) ? applyDeadZone(source[code]) : clampTrigger(source[code]));
      }
    } else {
      padConnected = false;
      padName = "";
      axes.clear();
    }
    for (const code of PAD_BUTTONS) {
      const was = down.has(code);
      const now = next.has(code);
      if (now && !was) pressed.add(code);
      if (!now && was) released.add(code);
      if (now) {
        down.add(code);
        rawDown.add(code);
      } else {
        down.delete(code);
        rawDown.delete(code);
      }
    }
  }

  function noteEdges() {
    actionPressed.clear();
    actionReleased.clear();
    const map = maps[active];
    if (map === undefined) return;
    for (const action of map.actions) {
      if (action.kind !== BUTTON) continue;
      const virtual = typeof provider === "function" ? provider(action.name) : null;
      const now = virtual && virtual.active && virtual.kind === BUTTON
        ? !!virtual.value : buttonValue(action) === 1;
      const was = actionWas.get(action.name) === true;
      if (now && !was) actionPressed.add(action.name);
      if (!now && was) actionReleased.add(action.name);
      actionWas.set(action.name, now);
    }
  }

  const input = {
    prepareFrame() {
      opened = false;
    },
    beginFrame() {
      if (opened) return;
      opened = true;
      pressed.clear();
      released.clear();
      wheelX = 0;
      wheelY = 0;
      for (const event of pending) {
        if (event.kind === "key") {
          if (event.down) {
            rawDown.add(event.code);
            if (event.visible && !down.has(event.code)) pressed.add(event.code);
            if (event.visible) down.add(event.code);
          } else {
            if (down.has(event.code)) released.add(event.code);
            down.delete(event.code);
            rawDown.delete(event.code);
          }
        } else if (event.kind === "wheel") {
          wheelX += event.x;
          wheelY += event.y;
        } else if (event.kind === "pointer") {
          pointers[event.index] = { x: event.x, y: event.y, down: event.down };
        }
      }
      let queuedPad = null;
      for (const event of pending) {
        if (event.kind === "pad") queuedPad = event;
      }
      pending.length = 0;
      applyPad(queuedPad || browserPad());
      noteEdges();
    },
    notePad(device) {
      requireObject(device, "a gamepad must be an object.");
      pending.push({
        kind: "pad",
        connected: device.connected === true,
        name: typeof device.name === "string" ? device.name : "",
        buttons: device.buttons && typeof device.buttons === "object" ? { ...device.buttons } : {},
        axes: device.axes && typeof device.axes === "object" ? { ...device.axes } : {},
      });
    },
    attachSensor(reader) {
      sensorReader = typeof reader === "function" ? reader : null;
    },
    setProvider(next) {
      provider = typeof next === "function" ? next : null;
    },
    gamepad() {
      return { connected: padConnected, name: padName };
    },
    noteKey(code, isDown, visible) {
      if (typeof code !== "string" || code === "") return;
      pending.push({ kind: "key", code, down: isDown === true, visible: visible !== false });
    },
    notePointer(index, x, y, isDown) {
      if (!Number.isInteger(index) || index < 0) return;
      pending.push({
        kind: "pointer",
        index,
        x: typeof x === "number" ? x : 0,
        y: typeof y === "number" ? y : 0,
        down: isDown === true,
      });
    },
    noteWheel(x, y) {
      pending.push({
        kind: "wheel",
        x: typeof x === "number" ? x : 0,
        y: typeof y === "number" ? y : 0,
      });
    },
    down(code) {
      return down.has(code);
    },
    pressed(name) {
      if (maps[active] !== undefined && maps[active].actions.some((item) => item.name === name)) {
        return actionPressed.has(name);
      }
      return pressed.has(name);
    },
    released(name) {
      if (maps[active] !== undefined && maps[active].actions.some((item) => item.name === name)) {
        return actionReleased.has(name);
      }
      return released.has(name);
    },
    pointer(index) {
      const point = pointers[index];
      if (point === undefined) return { x: 0, y: 0, down: false };
      return { x: point.x, y: point.y, down: point.down };
    },
    wheel() {
      return { x: wheelX, y: wheelY };
    },
    load(document) {
      maps = loadInputDocument(document);
      active = 0;
      actionWas.clear();
    },
    map(name) {
      const index = maps.findIndex((item) => item.name === name);
      if (index < 0) throw new Error(`Unknown map '${name}'.`);
      active = index;
      actionWas.clear();
    },
    action(name) {
      const virtual = typeof provider === "function" ? provider(name) : null;
      let mapped = null;
      const map = maps[active];
      if (map !== undefined) {
        const found = map.actions.find((item) => item.name === name);
        if (found !== undefined) {
          mapped = found.kind === BUTTON ? { value: buttonValue(found) } : axisValue(found);
        }
      }
      if (virtual && virtual.active) {
        if (virtual.kind === "button") return { value: virtual.value ? 1 : 0 };
        return { x: clampAxis(virtual.x), y: clampAxis(virtual.y) };
      }
      if (mapped) return mapped;
      if (virtual) {
        if (virtual.kind === "button") return { value: 0 };
        return { x: 0, y: 0 };
      }
      throw new Error(`Unknown action '${name}'.`);
    },
    actionPressed(name) {
      findAction(name);
      return actionPressed.has(name);
    },
    actionReleased(name) {
      findAction(name);
      return actionReleased.has(name);
    },
  };
  return input;
}
