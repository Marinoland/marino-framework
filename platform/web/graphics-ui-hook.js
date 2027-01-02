let createGraphicsControl = null;

export function registerGraphicsControl(factory) {
  createGraphicsControl = factory;
}

export function mountGraphicsControl(controlId, control) {
  if (createGraphicsControl == null) {
    throw new Error("Unsupported control type: graphics");
  }
  return createGraphicsControl(controlId, control);
}
