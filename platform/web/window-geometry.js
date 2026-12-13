export const TITLE_STRIP = 32;
export const MIN_OVERLAP_WIDTH = 80;
export const MIN_OVERLAP_HEIGHT = 8;
export const MIN_WIDTH = 200;
export const MIN_HEIGHT = 120;
export const MAX_EDGE = 16000;

function dimensionCap(monitors, useWidth) {
  if (!monitors || monitors.length === 0) return MAX_EDGE;
  let sum = 0;
  monitors.forEach((monitor) => {
    const length = useWidth ? monitor.width : monitor.height;
    if (length > 0) sum += length;
  });
  if (sum <= 0 || sum > MAX_EDGE) return MAX_EDGE;
  return sum;
}

function overlap(ax, ay, aw, ah, bx, by, bw, bh) {
  if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) return null;
  const x1 = Math.max(ax, bx);
  const y1 = Math.max(ay, by);
  const x2 = Math.min(ax + aw, bx + bw);
  const y2 = Math.min(ay + ah, by + bh);
  if (x2 <= x1 || y2 <= y1) return null;
  return { width: x2 - x1, height: y2 - y1 };
}

function fit(origin, length, monitorOrigin, monitorLength) {
  if (length > monitorLength) {
    return { origin: monitorOrigin, length: monitorLength };
  }
  let next = origin;
  if (next < monitorOrigin) next = monitorOrigin;
  else if (next + length > monitorOrigin + monitorLength) {
    next = monitorOrigin + monitorLength - length;
  }
  return { origin: next, length };
}

export function placeWindow(
  savedX, savedY, savedWidth, savedHeight, savedMaximized,
  monitors, fallbackWidth, fallbackHeight,
) {
  const list = monitors || [];
  const capWidth = dimensionCap(list, true);
  const capHeight = dimensionCap(list, false);
  const sane = savedWidth >= MIN_WIDTH && savedHeight >= MIN_HEIGHT &&
    savedWidth <= capWidth && savedHeight <= capHeight;
  const placed = {
    x: 0,
    y: 0,
    width: sane ? savedWidth : fallbackWidth,
    height: sane ? savedHeight : fallbackHeight,
    maximized: savedMaximized ? 1 : 0,
    hasPosition: false,
  };
  const known = !(savedX === -1 && savedY === -1);
  if (!known) return placed;
  if (list.length === 0) {
    placed.x = savedX;
    placed.y = savedY;
    placed.hasPosition = true;
    return placed;
  }
  const strip = Math.min(TITLE_STRIP, placed.height);
  let best = -1;
  let bestArea = -1;
  list.forEach((monitor, index) => {
    if (monitor.width <= 0 || monitor.height <= 0) return;
    const hit = overlap(
      savedX, savedY, placed.width, strip,
      monitor.x, monitor.y, monitor.width, monitor.height,
    );
    if (!hit) return;
    if (hit.width < MIN_OVERLAP_WIDTH || hit.height < MIN_OVERLAP_HEIGHT) return;
    const area = hit.width * hit.height;
    if (area > bestArea) {
      bestArea = area;
      best = index;
    }
  });
  if (best < 0) return placed;
  const fittedX = fit(savedX, placed.width, list[best].x, list[best].width);
  const fittedY = fit(savedY, placed.height, list[best].y, list[best].height);
  placed.x = fittedX.origin;
  placed.y = fittedY.origin;
  placed.width = fittedX.length;
  placed.height = fittedY.length;
  placed.hasPosition = true;
  return placed;
}

function utf8TextOk(text) {
  if (text.length === 0 || text.length > 256) return false;
  for (let index = 0; index < text.length; index += 1) {
    const code = text.charCodeAt(index);
    if (code < 0x20 || code === 0x7f) return false;
  }
  return true;
}

export function parseGeometry(text) {
  if (typeof text !== "string") return null;
  const lines = text.split(/\r?\n/);
  if (lines[0] !== "1" || lines.length < 2) return null;
  const parts = lines[1].trim().split(/[ \t]+/);
  if (parts.length !== 5 || parts.some((part) => !/^-?\d+$/.test(part))) return null;
  const numbers = parts.map((part) => Number(part));
  if (numbers.some((number) => !Number.isSafeInteger(number))) return null;
  if (numbers[4] !== 0 && numbers[4] !== 1) return null;
  let session = null;
  if (lines.length >= 3) {
    const trimmed = lines[2].trim();
    if (trimmed !== "" && trimmed !== "-" && utf8TextOk(trimmed)) session = trimmed;
  }
  return {
    x: numbers[0],
    y: numbers[1],
    width: numbers[2],
    height: numbers[3],
    maximized: numbers[4],
    session,
  };
}

export function formatGeometry(x, y, width, height, maximized, session) {
  const id = session && utf8TextOk(session) ? session : "-";
  return `1\n${x} ${y} ${width} ${height} ${maximized ? 1 : 0}\n${id}\n`;
}
