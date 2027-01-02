import { registerGraphicsControl } from "./graphics-ui-hook.js";

registerGraphicsControl(function createGraphicsControl(controlId, control) {
  const canvas = document.createElement("canvas");
  canvas.className = "graphics-surface";
  canvas.dataset.graphicsId = controlId;
  if (typeof control.backgroundColor === "string") {
    canvas.dataset.graphicsBackground = control.backgroundColor;
  }
  if (typeof control.scene === "string" && control.scene !== "") {
    canvas.dataset.graphicsScene = control.scene;
  }
  return canvas;
});
