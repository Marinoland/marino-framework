import { applyAspectFit, clampStatus, fillReorderList, moveDragSource, paintButtonIcon, paintGroupIcon, selectedReorderIndex, setReorderDropMark, syncPasswordToggle } from "./control-renderer.js";
import { clampSelection, replaceContextItems } from "./host-model.js";
import { buttonIconNames, iconNameMessage } from "./ui-config.js";
import { configureJavascriptIndent } from "./javascript-highlight.js";

function valueControl(element) {
  if (element.matches("input,select,textarea")) {
    return element;
  }
  return element.querySelector("input,select,textarea");
}

function wireNumber(value, fallback) {
  const number = Number(value);
  if (!Number.isFinite(number) || number <= 0 || number > 100000) return fallback;
  return number;
}

function parseWireframe(json) {
  const text = json == null ? "" : String(json).trim();
  if (text === "") return { width: 800, height: 600, boxes: [] };
  let root;
  try {
    root = JSON.parse(text);
  } catch {
    throw new Error("setWireframe requires a JSON picture.");
  }
  if (root === null || typeof root !== "object" || Array.isArray(root)) {
    throw new Error("setWireframe requires a JSON picture.");
  }
  if (root.boxes !== undefined && !Array.isArray(root.boxes)) {
    throw new Error("setWireframe requires a JSON picture.");
  }
  const boxes = [];
  const source = Array.isArray(root.boxes) ? root.boxes : [];
  for (let index = 0; index < source.length && boxes.length < 400; index += 1) {
    const box = source[index];
    if (box === null || typeof box !== "object" || Array.isArray(box)) continue;
    const x = Number(box.x);
    const y = Number(box.y);
    const w = Number(box.w);
    const h = Number(box.h);
    if (!Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(w) || !Number.isFinite(h)) {
      continue;
    }
    if (w <= 0 || h <= 0 || w > 100000 || h > 100000) continue;
    boxes.push({
      x,
      y,
      w,
      h,
      text: box.text == null ? "" : String(box.text).slice(0, 80),
      hot: box.hot === true,
    });
  }
  return {
    width: wireNumber(root.width, 800),
    height: wireNumber(root.height, 600),
    boxes,
  };
}

function paintWireframe(context, viewWidth, viewHeight, picture) {
  context.clearRect(0, 0, viewWidth, viewHeight);
  context.fillStyle = "#f7f9fc";
  context.fillRect(0, 0, viewWidth, viewHeight);
  const scale = Math.min(viewWidth / picture.width, viewHeight / picture.height);
  if (!Number.isFinite(scale) || scale <= 0) return;
  const originX = (viewWidth - picture.width * scale) / 2;
  const originY = (viewHeight - picture.height * scale) / 2;
  context.fillStyle = "#ffffff";
  context.fillRect(originX, originY, picture.width * scale, picture.height * scale);
  context.strokeStyle = "#d0d7e2";
  context.lineWidth = 1;
  context.strokeRect(originX + 0.5, originY + 0.5, picture.width * scale - 1, picture.height * scale - 1);
  picture.boxes.forEach((box) => {
    const rx = Math.round(originX + box.x * scale);
    const ry = Math.round(originY + box.y * scale);
    const rw = Math.round(box.w * scale);
    const rh = Math.round(box.h * scale);
    if (rw < 2 || rh < 2) return;
    context.fillStyle = "#ffffff";
    context.fillRect(rx, ry, rw, rh);
    context.strokeStyle = box.hot ? "#2a6fdb" : "#6b7c90";
    context.lineWidth = box.hot ? 2 : 1;
    context.strokeRect(rx + 0.5, ry + 0.5, rw - 1, rh - 1);
    if (!box.text || rh < 14) return;
    context.save();
    context.beginPath();
    context.rect(rx + 2, ry + 2, Math.max(0, rw - 4), Math.max(0, rh - 4));
    context.clip();
    context.fillStyle = "#1c2430";
    context.font = `${rh < 18 ? 10 : 12}px sans-serif`;
    context.textBaseline = "top";
    const max = Math.max(0, rw - 8);
    let shown = box.text;
    while (shown.length > 1 && context.measureText(shown).width > max) {
      shown = shown.slice(0, -1);
    }
    if (shown !== box.text && shown.length > 1) {
      shown = `${shown.slice(0, -1)}...`;
    }
    context.fillText(shown, rx + 4, ry + 4);
    context.restore();
  });
}

function paintWireframeCanvas(canvas) {
  const picture = canvas.wireframePicture || { width: 800, height: 600, boxes: [] };
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  if (width < 2 || height < 2) return;
  const ratio = window.devicePixelRatio || 1;
  const bitmapWidth = Math.max(1, Math.floor(width * ratio));
  const bitmapHeight = Math.max(1, Math.floor(height * ratio));
  if (canvas.width !== bitmapWidth || canvas.height !== bitmapHeight) {
    canvas.width = bitmapWidth;
    canvas.height = bitmapHeight;
  }
  const context = canvas.getContext("2d");
  context.setTransform(ratio, 0, 0, ratio, 0, 0);
  paintWireframe(context, width, height, picture);
}

function watchWireframe(canvas) {
  if (canvas.wireframeWatch || typeof ResizeObserver !== "function") return;
  const observer = new ResizeObserver(() => paintWireframeCanvas(canvas));
  observer.observe(canvas);
  canvas.wireframeWatch = observer;
}

function imageObjectUrl(data) {
  const text = data == null ? "" : String(data).trim();
  if (text === "") return "";
  let payload = text;
  const marker = text.indexOf("base64,");
  if (text.startsWith("data:") && marker !== -1) {
    payload = text.slice(marker + 7);
  }
  let binary;
  try {
    binary = atob(payload.replace(/\s/g, ""));
  } catch {
    throw new Error("image must be a JPEG, PNG, or GIF file.");
  }
  const bytes = new Uint8Array(binary.length);
  for (let index = 0; index < binary.length; index += 1) {
    bytes[index] = binary.charCodeAt(index);
  }
  let mime = "";
  if (bytes[0] === 0x89 && bytes[1] === 0x50 && bytes[2] === 0x4e && bytes[3] === 0x47) {
    mime = "image/png";
  } else if (bytes[0] === 0xff && bytes[1] === 0xd8 && bytes[2] === 0xff) {
    mime = "image/jpeg";
  } else if (bytes[0] === 0x47 && bytes[1] === 0x49 && bytes[2] === 0x46) {
    mime = "image/gif";
  }
  if (!mime) {
    throw new Error("image must be a JPEG, PNG, or GIF file.");
  }
  return URL.createObjectURL(new Blob([bytes], { type: mime }));
}

export class UiDom {
  constructor(controlDefinitions, statusElement) {
    this.controlDefinitions = controlDefinitions;
    this.statusElement = statusElement;
    this.elements = new Map();
    this.mountParent = null;
    this.renderMounted = null;
    this.updating = false;
    this.mutatedText = new Set();
    this.actionOpen = false;
    this.menuGroups = new Map();
    this.menuCommands = new Map();
    this.viKeys = false;
    this.plainKeyIds = new Set();
    this.layoutSuspendCount = 0;
    this.pendingVisibility = new Map();
  }

  registerMenuCommand(text, button) {
    let items = this.menuCommands.get(text);
    if (!items) {
      items = [];
      this.menuCommands.set(text, items);
    }
    items.push(button);
  }

  setMenuEnabled(text, enabled) {
    if (typeof text !== "string" || typeof enabled !== "boolean") {
      throw new Error("setMenuEnabled requires item text and a boolean.");
    }
    const items = this.menuCommands.get(text);
    if (!items) return;
    for (const button of items) button.disabled = !enabled;
  }

  registerMenuItem(group, text, button) {
    let items = this.menuGroups.get(group);
    if (!items) {
      items = new Map();
      this.menuGroups.set(group, items);
    }
    items.set(text, button);
  }

  setMenuChoice(group, text) {
    const items = this.menuGroups.get(group);
    if (!items || !items.has(text)) return;
    for (const [label, button] of items) {
      const checked = label === text;
      button.classList.toggle("checked", checked);
      button.setAttribute("aria-checked", checked ? "true" : "false");
    }
  }

  setMount(parent, render) {
    this.mountParent = parent;
    this.renderMounted = render;
  }

  register(id, element) {
    this.elements.set(id, element);
  }

  getText(id) {
    const definition = this.definition(id);
    const element = this.element(id);
    if (definition.type === "label" || definition.type === "button") {
      return element.textContent;
    }
    if (definition.type === "checkbox") {
      return element.lastChild.textContent;
    }
    if (definition.type === "radioGroup") {
      return element.querySelector("legend").textContent;
    }
    if (definition.type === "scrollPanel") {
      return element.querySelector("h2").textContent;
    }
    if (definition.type === "panel") {
      const titleId = this.panelTitleId(id);
      return titleId ? this.getText(titleId) : "";
    }
    return element.querySelector(":scope > span")?.textContent ?? definition.label ?? "";
  }

  setText(id, text) {
    const type = this.definition(id).type;
    const element = this.element(id);
    this.noteText(id);
    if (type === "button" && this.definition(id).icon) {
      const button = element.matches("button") ? element : element.querySelector("button");
      if (button) {
        button.title = String(text);
        button.setAttribute("aria-label", String(text));
      }
      return;
    }
    if (type === "label" || type === "button") {
      element.textContent = String(text);
      return;
    }
    if (type === "checkbox") {
      element.lastChild.textContent = String(text);
      return;
    }
    if (type === "radioGroup") {
      element.querySelector("legend").textContent = String(text);
      return;
    }
    if (type === "scrollPanel") {
      element.querySelector("h2").textContent = String(text);
      return;
    }
    if (type === "panel") {
      const titleId = this.panelTitleId(id);
      if (!titleId) {
        throw new Error(`Panel '${id}' has no leading label control.`);
      }
      this.setText(titleId, text);
      return;
    }
    const caption = element.querySelector(":scope > span");
    if (caption) {
      caption.textContent = String(text);
      return;
    }
    throw new Error(`Control '${id}' does not expose writable text.`);
  }

  setImage(id, data) {
    const definition = this.definition(id);
    const element = this.element(id);
    if (definition.type !== "image") {
      throw new Error(`Control '${id}' does not display an image.`);
    }
    const image = element.matches("img") ? element : element.querySelector("img");
    if (!image) {
      throw new Error(`Control '${id}' does not display an image.`);
    }
    if (image.dataset.objectUrl) {
      URL.revokeObjectURL(image.dataset.objectUrl);
      delete image.dataset.objectUrl;
    }
    const source = imageObjectUrl(data);
    if (!source) {
      image.removeAttribute("src");
      return;
    }
    image.dataset.objectUrl = source;
    image.src = source;
  }

  setWireframe(id, json) {
    const definition = this.definition(id);
    const element = this.element(id);
    const canvas = element.matches("canvas") ? element : element.querySelector("canvas.wireframe-surface");
    if (definition.type !== "wireframe" || !canvas) {
      throw new Error(`Control '${id}' does not display a wireframe.`);
    }
    canvas.wireframePicture = parseWireframe(json);
    watchWireframe(canvas);
    paintWireframeCanvas(canvas);
  }

  getValue(id) {
    const definition = this.definition(id);
    const element = this.element(id);
    if (["button", "label", "checkbox", "scrollPanel"].includes(definition.type)) {
      return null;
    }
    if (definition.type === "radioGroup") {
      return element.querySelector("input[type=radio]:checked")?.value ?? null;
    }
    return valueControl(element)?.value ?? null;
  }

  setValue(id, value) {
    const definition = this.definition(id);
    const element = this.element(id);
    if (["button", "label", "checkbox", "scrollPanel"].includes(definition.type)) {
      throw new Error(`Control '${id}' does not expose a value.`);
    }
    if (definition.type === "radioGroup") {
      const option = [...element.querySelectorAll("input[type=radio]")]
        .find((input) => input.value === String(value));
      if (!option) {
        throw new Error(`Value '${value}' is not an option of control '${id}'.`);
      }
      option.checked = true;
      return;
    }
    const input = valueControl(element);
    if (!input) {
      throw new Error(`Control '${id}' does not expose a value.`);
    }
    input.value = String(value);
    if (typeof input.refreshHighlight === "function") input.refreshHighlight();
    if (definition.followEnd === true) {
      input.scrollTop = input.scrollHeight;
    }
    if (input.type === "range") {
      const output = element.querySelector("output");
      if (output) output.value = input.value;
    }
  }

  reviseText(id, value) {
    const definition = this.definition(id);
    if (definition.type !== "textArea" && definition.type !== "textField") {
      this.setValue(id, value);
      return;
    }
    const input = valueControl(this.element(id));
    if (!input) {
      throw new Error(`Control '${id}' does not expose a value.`);
    }
    const next = value == null ? "" : String(value);
    if (input.value === next) return;
    const start = Number.isInteger(input.selectionStart) ? input.selectionStart : 0;
    const end = Number.isInteger(input.selectionEnd) ? input.selectionEnd : start;
    const top = input.scrollTop || 0;
    const left = input.scrollLeft || 0;
    input.value = next;
    const length = input.value.length;
    const caret = Math.max(0, Math.min(start, length));
    const bound = Math.max(0, Math.min(end, length));
    if (typeof input.setSelectionRange === "function") {
      input.setSelectionRange(Math.min(caret, bound), Math.max(caret, bound));
    }
    input.scrollTop = top;
    input.scrollLeft = left;
    if (typeof input.refreshHighlight === "function") input.refreshHighlight();
    input.scrollTop = top;
    input.scrollLeft = left;
  }

  getSelection(id) {
    const definition = this.definition(id);
    if (definition.type !== "textArea" && definition.type !== "textField") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    const input = valueControl(this.element(id));
    if (!input || typeof input.selectionStart !== "number" || typeof input.selectionEnd !== "number") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    if (input.selectionStart === input.selectionEnd) return "";
    const start = Math.min(input.selectionStart, input.selectionEnd);
    const end = Math.max(input.selectionStart, input.selectionEnd);
    return String(input.value ?? "").slice(start, end);
  }

  selectionRange(id) {
    const definition = this.definition(id);
    if (definition.type !== "textArea" && definition.type !== "textField") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    const input = valueControl(this.element(id));
    if (!input || typeof input.selectionStart !== "number" || typeof input.selectionEnd !== "number") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    return `${input.selectionStart} ${input.selectionEnd}`;
  }

  editorPage(id) {
    const definition = this.definition(id);
    if (definition.type !== "textArea" && definition.type !== "textField") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    const input = valueControl(this.element(id));
    if (!input) {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    if (input.tagName !== "TEXTAREA") return 1;
    const style = getComputedStyle(input);
    const fontSize = parseFloat(style.fontSize);
    let lineHeight = parseFloat(style.lineHeight);
    const pixel = typeof style.lineHeight === "string" && style.lineHeight.endsWith("px") &&
      Number.isFinite(lineHeight) && lineHeight > 0;
    if (!pixel) {
      lineHeight = (Number.isFinite(fontSize) ? fontSize : 16) * 1.2;
    }
    const lines = Math.floor((input.clientHeight || 0) / lineHeight);
    return lines < 1 ? 1 : lines;
  }

  setViKeys(enabled) {
    if (typeof enabled !== "boolean") {
      throw new Error("setViKeys requires a boolean.");
    }
    this.viKeys = enabled;
  }

  setPlainKeys(id, enabled) {
    const type = this.definition(id).type;
    if (type !== "textField" && type !== "textArea") {
      throw new Error(`Control '${id}' does not accept plain keys.`);
    }
    if (typeof enabled !== "boolean") {
      throw new Error("setPlainKeys requires a boolean.");
    }
    if (enabled) this.plainKeyIds.add(id);
    else this.plainKeyIds.delete(id);
  }

  hasPlainKeys(id) {
    return this.plainKeyIds.has(id);
  }

  setSelection(id, start, end) {
    const definition = this.definition(id);
    if (definition.type !== "textArea" && definition.type !== "textField") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    if (!Number.isInteger(start) || !Number.isInteger(end) || start < 0 || end < 0) {
      throw new Error("Selection indexes must be zero or greater.");
    }
    const input = valueControl(this.element(id));
    if (!input || typeof input.setSelectionRange !== "function") {
      throw new Error(`Control '${id}' does not expose a selection.`);
    }
    const length = String(input.value ?? "").length;
    const range = clampSelection(length, start, end);
    const from = range.start;
    const to = range.end;
    input.focus();
    input.setSelectionRange(from, to);
    if (input.tagName === "TEXTAREA") {
      const style = getComputedStyle(input);
      let lineHeight = parseFloat(style.lineHeight);
      if (!Number.isFinite(lineHeight) || lineHeight <= 0) {
        const fontSize = parseFloat(style.fontSize);
        lineHeight = (Number.isFinite(fontSize) ? fontSize : 16) * 1.2;
      }
      const line = String(input.value).slice(0, from).split("\n").length - 1;
      const view = input.clientHeight || 0;
      const lineTop = line * lineHeight;
      const visibleTop = input.scrollTop || 0;
      if (lineTop < visibleTop || lineTop + lineHeight > visibleTop + view) {
        input.scrollTop = Math.max(0, Math.round(lineTop - view / 3));
      }
    }
  }

  beginAction() {
    this.mutatedText.clear();
    this.actionOpen = true;
  }

  noteText(id) {
    if (this.actionOpen) this.mutatedText.add(id);
  }

  endAction() {
    this.actionOpen = false;
  }

  finishClick(id) {
    this.actionOpen = false;
    const definition = this.controlDefinitions[id];
    if (!definition || definition.type !== "button" || definition.icon) return;
    if (this.mutatedText.has(id)) return;
    const element = this.elements.get(id);
    if (!element) return;
    const button = element.matches("button") ? element : element.querySelector("button");
    if (!button || button.classList.contains("icon-button")) return;
    button.textContent = definition.clickedText;
  }

  setIcon(id, name) {
    if (typeof name !== "string") {
      throw new Error("setIcon requires a control id and an icon name.");
    }
    const definition = this.definition(id);
    if (definition.type === "button") {
      const button = this.element(id).matches("button")
        ? this.element(id)
        : this.element(id).querySelector("button");
      if (!button || !paintButtonIcon(button, name)) {
        throw new Error(iconNameMessage);
      }
      definition.icon = name;
      return;
    }
    if (definition.type !== "group") {
      throw new Error(`Control '${id}' does not display an icon.`);
    }
    if (name !== "" && !buttonIconNames.has(name)) {
      throw new Error(iconNameMessage);
    }
    paintGroupIcon(this.element(id), name);
  }

  setBackground(id, color) {
    this.paintChannel(id, color, "background");
  }

  setForeground(id, color) {
    this.paintChannel(id, color, "foreground");
  }

  paintChannel(id, color, channel) {
    const usage = channel === "background"
      ? "setBackground requires a control id and a #RRGGBB color."
      : "setForeground requires a control id and a #RRGGBB color.";
    if (typeof color !== "string") {
      throw new Error(usage);
    }
    if (color !== "" && !/^#[0-9A-Fa-f]{6}$/.test(color)) {
      throw new Error("Color must be #RRGGBB.");
    }
    const element = this.element(id);
    this.rememberOriginalColors(element, true);
    this.applyChannel(element, channel, color, true);
  }

  rememberOriginalColors(element, isRoot) {
    if (!isRoot && element.dataset.marinoControl === "true") return;
    if (element.dataset.originalBackground === undefined) {
      element.dataset.originalBackground = element.style.backgroundColor || "";
      element.dataset.originalForeground = element.style.color || "";
    }
    for (const child of element.children) {
      this.rememberOriginalColors(child, false);
    }
  }

  applyChannel(element, channel, color, isRoot) {
    if (!isRoot && element.dataset.marinoControl === "true") return;
    if (channel === "background") {
      element.style.backgroundColor = color === ""
        ? element.dataset.originalBackground || ""
        : color;
    } else {
      const value = color === "" ? element.dataset.originalForeground || "" : color;
      element.style.color = value;
      element.style.caretColor = value;
    }
    for (const child of element.children) {
      this.applyChannel(child, channel, color, false);
    }
  }

  setScriptIndent(useTabs, spaces) {
    const count = Number(spaces);
    if (typeof useTabs !== "boolean" || !Number.isInteger(count) || count < 1 || count > 8) {
      throw new Error("setScriptIndent requires a boolean and a space count from 1 to 8.");
    }
    configureJavascriptIndent(useTabs, count);
  }

  setHighlight(id, language) {
    if (language !== "javascript" && language !== "text") {
      throw new Error('setHighlight language must be "javascript" or "text".');
    }
    const definition = this.definition(id);
    const input = valueControl(this.element(id));
    if (definition.type !== "textArea" || !input || typeof input.refreshHighlight !== "function") {
      throw new Error(`Highlight is not supported by control '${id}'.`);
    }
    input.highlightLanguage = language;
    input.refreshHighlight();
  }

  setVisible(id, visible) {
    if (typeof visible !== "boolean") {
      throw new Error("visible must be a boolean.");
    }
    const element = this.element(id);
    if (this.layoutSuspendCount > 0) {
      this.pendingVisibility.set(id, visible);
      return;
    }
    this.applyVisible(element, visible);
    if (!(element instanceof HTMLDialogElement)) applyAspectFit();
  }

  suspendLayout() {
    this.layoutSuspendCount += 1;
  }

  resumeLayout() {
    if (this.layoutSuspendCount === 0) {
      throw new Error("resumeLayout requires a matching suspendLayout.");
    }
    this.layoutSuspendCount -= 1;
    if (this.layoutSuspendCount > 0) return;
    const hadVisibilityChanges = this.pendingVisibility.size > 0;
    try {
      for (const [id, visible] of this.pendingVisibility) {
        this.applyVisible(this.element(id), visible);
      }
    } finally {
      this.pendingVisibility.clear();
    }
    if (hadVisibilityChanges) applyAspectFit();
  }

  applyVisible(element, visible) {
    if (element instanceof HTMLDialogElement) {
      if (visible) {
        element.hidden = false;
        if (!element.open) element.showModal();
      } else if (element.open) {
        element.close();
      }
      return;
    }
    element.hidden = !visible;
  }

  getChecked(id) {
    if (this.definition(id).type !== "checkbox") {
      throw new Error(`Control '${id}' does not expose a checked state.`);
    }
    return this.element(id).querySelector("input[type=checkbox]").checked;
  }

  setChecked(id, checked) {
    if (this.definition(id).type !== "checkbox") {
      throw new Error(`Control '${id}' does not expose a checked state.`);
    }
    this.element(id).querySelector("input[type=checkbox]").checked = Boolean(checked);
  }

  setSecure(id, secure) {
    const root = this.element(id);
    const input = root.matches("input") ? root : root.querySelector("input");
    if (!input) {
      throw new Error(`Control '${id}' does not expose a secure state.`);
    }
    input.type = secure ? "password" : "text";
    syncPasswordToggle(input);
  }

  getSecure(id) {
    const root = this.element(id);
    const input = root.matches("input") ? root : root.querySelector("input");
    return input ? input.type === "password" : false;
  }

  get hasStatus() {
    return this.statusElement != null;
  }

  setStatus(text) {
    if (this.statusElement) {
      this.statusElement.textContent = clampStatus(text);
    }
  }

  setTitle(text) {
    const single = String(text ?? "").replace(/[\n\r\t]/g, " ");
    document.title = single;
  }

  addPanel(id) {
    const definition = this.definition(id);
    if (definition.type !== "panel") {
      throw new Error(`Control '${id}' is not a panel.`);
    }
    if (this.elements.has(id)) {
      throw new Error(`Panel '${id}' is already shown.`);
    }
    if (!this.mountParent || !this.renderMounted) {
      throw new Error("The window is not ready to add a panel.");
    }
    this.mountParent.append(this.renderMounted(id));
  }

  removePanel(id) {
    const definition = this.definition(id);
    if (definition.type !== "panel") {
      throw new Error(`Control '${id}' is not a panel.`);
    }
    const element = this.elements.get(id);
    if (!element) {
      throw new Error(`Panel '${id}' is not shown.`);
    }
    this.unregisterTree(id);
    element.remove();
  }

  setOptions(id, options, selectedIndex) {
    if (!Array.isArray(options) || options.some((option) =>
      typeof option !== "string" || option.trim() === "")) {
      throw new Error("options must be an array of non-empty strings.");
    }
    const definition = this.definition(id);
    if (definition.type !== "list" && definition.type !== "comboBox") {
      throw new Error(`Control '${id}' does not expose options.`);
    }
    const reorder = this.element(id).querySelector(".reorder-list");
    const select = this.element(id).querySelector("select");
    if (!select && !reorder) {
      throw new Error(`Control '${id}' does not expose options.`);
    }
    const indexProvided = arguments.length >= 3 && selectedIndex !== undefined;
    let index;
    if (options.length === 0) {
      if (indexProvided && selectedIndex !== -1) {
        throw new Error("selectedIndex is out of range.");
      }
      index = -1;
    } else if (!indexProvided) {
      index = 0;
    } else if (!Number.isInteger(selectedIndex) ||
        selectedIndex < 0 || selectedIndex >= options.length) {
      throw new Error("selectedIndex is out of range.");
    } else {
      index = selectedIndex;
    }
    this.updating = true;
    try {
      if (reorder) {
        fillReorderList(reorder, options, index);
      } else {
        select.replaceChildren(...options.map((option) => {
          const element = document.createElement("option");
          element.textContent = option;
          element.style.color = select.style.color;
          element.style.backgroundColor = select.style.backgroundColor;
          return element;
        }));
        if (definition.type === "list") {
          select.size = Math.max(options.length, 2);
        }
        select.selectedIndex = index;
      }
    } finally {
      this.updating = false;
    }
  }

  setDropMark(id, index, place) {
    const definition = this.definition(id);
    if (definition.type !== "list") {
      throw new Error(`Control '${id}' is not a list.`);
    }
    const list = this.element(id).querySelector(".reorder-list");
    if (!list) {
      throw new Error(`Control '${id}' does not expose a drop mark.`);
    }
    const mark = Number(index);
    const where = place == null ? "" : String(place);
    if (!Number.isInteger(mark)) {
      throw new Error("setDropMark requires a list, an index, and a place.");
    }
    setReorderDropMark(list, mark, where);
  }

  contextTarget(id) {
    const root = this.element(id);
    return root.querySelector(".reorder-list") || root.querySelector("select");
  }

  setDragSource(id, index) {
    const definition = this.definition(id);
    if (definition.type !== "list") {
      throw new Error(`Control '${id}' is not a list.`);
    }
    const list = this.element(id).querySelector(".reorder-list");
    if (!list) {
      throw new Error(`Control '${id}' does not expose a drag source.`);
    }
    if (!Number.isInteger(index)) {
      throw new Error("Drag source index is out of range.");
    }
    moveDragSource(list, index);
  }

  setContextMenu(id, items) {
    const definition = this.definition(id);
    if (definition.type !== "list") {
      throw new Error(`Control '${id}' is not a list.`);
    }
    const target = this.contextTarget(id);
    if (!target || !target.marinoContextMenu) {
      throw new Error(`Control '${id}' does not show a context menu.`);
    }
    const normalized = replaceContextItems(target.marinoContextMenu, items);
    definition.contextMenu = normalized;
  }

  focused() {
    let node = document.activeElement;
    while (node && node !== document.body && node !== document.documentElement) {
      for (const [id, element] of this.elements) {
        if (element === node) return id;
      }
      node = node.parentElement;
    }
    return "";
  }

  getSelectedIndex(id) {
    const definition = this.definition(id);
    if (definition.type === "tabs") {
      const tabs = this.element(id).marinoTabs;
      if (!tabs) {
        throw new Error(`Control '${id}' does not expose a selection index.`);
      }
      return tabs.index;
    }
    if (definition.type !== "list" && definition.type !== "comboBox") {
      throw new Error(`Control '${id}' does not expose a selection index.`);
    }
    const reorder = this.element(id).querySelector(".reorder-list");
    if (reorder) return selectedReorderIndex(reorder);
    const select = this.element(id).querySelector("select");
    if (!select) {
      throw new Error(`Control '${id}' does not expose a selection index.`);
    }
    return select.selectedIndex;
  }

  setSelectedIndex(id, index) {
    const definition = this.definition(id);
    if (definition.type !== "tabs") {
      throw new Error(`Control '${id}' is not a tabs control.`);
    }
    const tabs = this.element(id).marinoTabs;
    if (!tabs || !Number.isInteger(index) || index < 0 || index >= tabs.count) {
      throw new Error("selectedIndex is out of range.");
    }
    tabs.select(index, false);
  }

  unregisterTree(id) {
    const definition = this.controlDefinitions[id];
    if (definition &&
        (definition.type === "panel" || definition.type === "scrollPanel" ||
         definition.type === "tabs")) {
      for (const childId of definition.children ?? []) {
        this.unregisterTree(childId);
      }
      for (const childId of definition.leading ?? []) {
        this.unregisterTree(childId);
      }
    }
    this.elements.delete(id);
  }

  panelTitleId(id) {
    const firstChildId = this.definition(id).children?.[0];
    return typeof firstChildId === "string" &&
      this.definition(firstChildId).type === "label"
      ? firstChildId
      : null;
  }

  definition(id) {
    if (!Object.hasOwn(this.controlDefinitions, id)) {
      throw new Error(`Unknown control id: ${id}`);
    }
    return this.controlDefinitions[id];
  }

  element(id) {
    const element = this.elements.get(id);
    if (!element) {
      throw new Error(`Control '${id}' has not been rendered.`);
    }
    return element;
  }
}
