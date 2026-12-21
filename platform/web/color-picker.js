function channelByte(value) {
  return Math.max(0, Math.min(255, Math.round(value)));
}

function hsvToRgb(hue, saturation, value) {
  const chroma = value * saturation;
  const section = ((hue % 360) + 360) % 360 / 60;
  const mix = chroma * (1 - Math.abs(section % 2 - 1));
  let red = 0;
  let green = 0;
  let blue = 0;
  if (section < 1) {
    red = chroma;
    green = mix;
  } else if (section < 2) {
    red = mix;
    green = chroma;
  } else if (section < 3) {
    green = chroma;
    blue = mix;
  } else if (section < 4) {
    green = mix;
    blue = chroma;
  } else if (section < 5) {
    red = mix;
    blue = chroma;
  } else {
    red = chroma;
    blue = mix;
  }
  const base = value - chroma;
  return [
    channelByte((red + base) * 255),
    channelByte((green + base) * 255),
    channelByte((blue + base) * 255),
  ];
}

function rgbToHsv(red, green, blue) {
  const r = red / 255;
  const g = green / 255;
  const b = blue / 255;
  const max = Math.max(r, g, b);
  const min = Math.min(r, g, b);
  const delta = max - min;
  let hue = 0;
  if (delta !== 0) {
    if (max === r) hue = ((g - b) / delta) % 6;
    else if (max === g) hue = (b - r) / delta + 2;
    else hue = (r - g) / delta + 4;
    hue *= 60;
    if (hue < 0) hue += 360;
  }
  return [hue, max === 0 ? 0 : delta / max, max];
}

export function normalizeHex(text) {
  const value = String(text ?? "").trim();
  if (!/^#[0-9A-Fa-f]{6}$/.test(value)) return "";
  return value.toLowerCase();
}

function hexFromRgb(red, green, blue) {
  const part = (channel) => channelByte(channel).toString(16).padStart(2, "0");
  return `#${part(red)}${part(green)}${part(blue)}`;
}

function paintSquare(canvas, hue, saturation, value) {
  const context = canvas.getContext("2d");
  const width = canvas.width;
  const height = canvas.height;
  const [red, green, blue] = hsvToRgb(hue, 1, 1);
  const horizontal = context.createLinearGradient(0, 0, width, 0);
  horizontal.addColorStop(0, "#ffffff");
  horizontal.addColorStop(1, `rgb(${red}, ${green}, ${blue})`);
  context.fillStyle = horizontal;
  context.fillRect(0, 0, width, height);
  const vertical = context.createLinearGradient(0, 0, 0, height);
  vertical.addColorStop(0, "rgba(0, 0, 0, 0)");
  vertical.addColorStop(1, "#000000");
  context.fillStyle = vertical;
  context.fillRect(0, 0, width, height);
  const x = saturation * width;
  const y = (1 - value) * height;
  context.beginPath();
  context.arc(x, y, 6, 0, Math.PI * 2);
  context.lineWidth = 2;
  context.strokeStyle = value > 0.6 && saturation < 0.4 ? "#000000" : "#ffffff";
  context.stroke();
}

function paintHue(canvas, hue) {
  const context = canvas.getContext("2d");
  const gradient = context.createLinearGradient(0, 0, 0, canvas.height);
  gradient.addColorStop(0, "#ff0000");
  gradient.addColorStop(1 / 6, "#ffff00");
  gradient.addColorStop(2 / 6, "#00ff00");
  gradient.addColorStop(3 / 6, "#00ffff");
  gradient.addColorStop(4 / 6, "#0000ff");
  gradient.addColorStop(5 / 6, "#ff00ff");
  gradient.addColorStop(1, "#ff0000");
  context.fillStyle = gradient;
  context.fillRect(0, 0, canvas.width, canvas.height);
  const y = (hue / 360) * canvas.height;
  context.strokeStyle = "#ffffff";
  context.lineWidth = 2;
  context.strokeRect(1, Math.max(1, y - 3), canvas.width - 2, 6);
}

function bindDrag(canvas, onPoint) {
  const point = (event) => {
    const bounds = canvas.getBoundingClientRect();
    const x = bounds.width ? (event.clientX - bounds.left) / bounds.width : 0;
    const y = bounds.height ? (event.clientY - bounds.top) / bounds.height : 0;
    onPoint(
      Math.min(1, Math.max(0, x)),
      Math.min(1, Math.max(0, y)),
    );
  };
  canvas.addEventListener("pointerdown", (event) => {
    canvas.setPointerCapture(event.pointerId);
    point(event);
  });
  canvas.addEventListener("pointermove", (event) => {
    if (!canvas.hasPointerCapture(event.pointerId)) return;
    point(event);
  });
}

export function showColorPicker(initial) {
  const start = normalizeHex(initial) || "#000000";
  const parsed = rgbToHsv(
    parseInt(start.slice(1, 3), 16),
    parseInt(start.slice(3, 5), 16),
    parseInt(start.slice(5, 7), 16),
  );
  const state = { hue: parsed[0], saturation: parsed[1], value: parsed[2] };
  return new Promise((resolve) => {
    const dialog = document.createElement("dialog");
    dialog.className = "color-picker";
    const title = document.createElement("h2");
    title.className = "color-picker-title";
    title.id = "color-picker-title";
    title.textContent = "Pick a Color";
    const stage = document.createElement("div");
    stage.className = "color-picker-stage";
    const square = document.createElement("canvas");
    square.className = "color-picker-square";
    square.width = 196;
    square.height = 196;
    square.setAttribute("aria-label", "Saturation and brightness");
    const hue = document.createElement("canvas");
    hue.className = "color-picker-hue";
    hue.width = 18;
    hue.height = 196;
    hue.setAttribute("aria-label", "Hue");
    stage.append(square, hue);
    const readout = document.createElement("div");
    readout.className = "color-picker-readout";
    const preview = document.createElement("div");
    preview.className = "color-picker-preview";
    preview.setAttribute("aria-hidden", "true");
    const hexLabel = document.createElement("label");
    hexLabel.textContent = "Hex";
    const hex = document.createElement("input");
    hex.type = "text";
    hex.className = "color-picker-hex";
    hex.spellcheck = false;
    hex.maxLength = 7;
    hexLabel.append(hex);
    const channels = document.createElement("div");
    channels.className = "color-picker-channels";
    const fields = ["R", "G", "B"].map((name) => {
      const label = document.createElement("label");
      label.textContent = name;
      const input = document.createElement("input");
      input.type = "number";
      input.min = "0";
      input.max = "255";
      input.step = "1";
      label.append(input);
      channels.append(label);
      return input;
    });
    readout.append(preview, hexLabel, channels);
    const actions = document.createElement("div");
    actions.className = "message-box-actions";
    const cancel = document.createElement("button");
    cancel.type = "button";
    cancel.className = "message-box-cancel";
    cancel.textContent = "Cancel";
    const ok = document.createElement("button");
    ok.type = "button";
    ok.className = "message-box-confirm";
    ok.textContent = "OK";
    actions.append(cancel, ok);
    dialog.setAttribute("aria-labelledby", title.id);
    dialog.append(title, stage, readout, actions);
    let settled = false;
    let painting = false;
    const currentHex = () => {
      const [red, green, blue] = hsvToRgb(state.hue, state.saturation, state.value);
      return hexFromRgb(red, green, blue);
    };
    const paint = () => {
      painting = true;
      const [red, green, blue] = hsvToRgb(state.hue, state.saturation, state.value);
      const next = hexFromRgb(red, green, blue);
      paintSquare(square, state.hue, state.saturation, state.value);
      paintHue(hue, state.hue);
      preview.style.background = next;
      hex.value = next;
      fields[0].value = String(red);
      fields[1].value = String(green);
      fields[2].value = String(blue);
      painting = false;
    };
    const finish = (value) => {
      if (settled) return;
      settled = true;
      resolve(value);
      if (dialog.open) dialog.close();
    };
    bindDrag(square, (x, y) => {
      state.saturation = x;
      state.value = 1 - y;
      paint();
    });
    bindDrag(hue, (_x, y) => {
      state.hue = y * 360;
      if (state.hue >= 360) state.hue = 0;
      paint();
    });
    hex.addEventListener("input", () => {
      if (painting) return;
      const next = normalizeHex(hex.value);
      if (!next) return;
      const hsv = rgbToHsv(
        parseInt(next.slice(1, 3), 16),
        parseInt(next.slice(3, 5), 16),
        parseInt(next.slice(5, 7), 16),
      );
      state.hue = hsv[0];
      state.saturation = hsv[1];
      state.value = hsv[2];
      paint();
    });
    fields.forEach((input) => {
      input.addEventListener("input", () => {
        if (painting) return;
        if (fields.some((field) => field.value.trim() === "")) return;
        const numbers = fields.map((field) => Number(field.value));
        if (numbers.some((number) => !Number.isInteger(number) || number < 0 || number > 255)) {
          return;
        }
        const hsv = rgbToHsv(numbers[0], numbers[1], numbers[2]);
        state.hue = hsv[0];
        state.saturation = hsv[1];
        state.value = hsv[2];
        paint();
      });
    });
    ok.addEventListener("click", () => finish(currentHex()));
    cancel.addEventListener("click", () => finish(null));
    dialog.addEventListener("cancel", (event) => {
      event.preventDefault();
      finish(null);
    });
    dialog.addEventListener("close", () => {
      finish(null);
      dialog.remove();
    });
    document.body.append(dialog);
    paint();
    dialog.showModal();
    hex.focus();
    hex.select();
  });
}
