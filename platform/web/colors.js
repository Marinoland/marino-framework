function channelLuminance(hex, offset) {
  const value = parseInt(hex.slice(offset, offset + 2), 16) / 255;
  return value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4;
}

export function contrastForeground(hex) {
  const luminance = 0.2126 * channelLuminance(hex, 1) +
    0.7152 * channelLuminance(hex, 3) +
    0.0722 * channelLuminance(hex, 5);
  const black = (luminance + 0.05) / 0.05;
  const white = 1.05 / (luminance + 0.05);
  return black >= white ? "#000000" : "#FFFFFF";
}

export function effectiveColors(control, theme = {}) {
  const background = control.backgroundColor ?? theme.backgroundColor;
  const explicit = control.foregroundColor ?? theme.foregroundColor;
  const foreground = explicit ?? (background ? contrastForeground(background) : undefined);
  return { background, foreground };
}

export function mixHex(from, to, amount) {
  const channel = (start, end) => Math.round(start + (end - start) * amount);
  const parse = (hex) => [1, 3, 5].map((offset) => parseInt(hex.slice(offset, offset + 2), 16));
  const start = parse(from);
  const end = parse(to);
  return `#${start.map((value, index) => channel(value, end[index]).toString(16).padStart(2, "0")).join("")}`;
}

/* Dark fills painted onto buttons and fields match the panel, so the control
 * disappears. A lifted face and a stronger edge keep it visible. */
export function controlFace(background, foreground) {
  if (!/^#[0-9A-Fa-f]{6}$/.test(background ?? "") ||
      contrastForeground(background) !== "#FFFFFF") {
    return null;
  }
  const ink = /^#[0-9A-Fa-f]{6}$/.test(foreground ?? "") ? foreground : "#ffffff";
  return {
    fill: mixHex(background, "#ffffff", 0.16),
    edge: mixHex(background, ink, 0.58),
    hover: mixHex(background, "#ffffff", 0.28),
  };
}

export function chromeColors(windowDefinition) {
  const background = windowDefinition.backgroundColor;
  const explicit = windowDefinition.foregroundColor;
  const foreground = explicit ?? (background ? contrastForeground(background) : undefined);
  return { background, foreground };
}
