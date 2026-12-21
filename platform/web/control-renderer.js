import { controlFace, effectiveColors } from "./colors.js";
import { assignDragSource, contextItems } from "./host-model.js";
import { mountJavascriptEditor } from "./javascript-highlight.js";
import { buttonIconNames, resolveControlVisibility, resolveLayoutType } from "./ui-config.js";

export function paintButtonIcon(button, name) {
  const icon = buttonIcon(name);
  if (!button || !icon) return false;
  button.classList.add("icon-button");
  button.replaceChildren(icon);
  return true;
}

export function paintGroupIcon(element, name) {
  element.querySelectorAll(":scope > svg.marino-icon").forEach((node) => node.remove());
  if (!name) return;
  const icon = buttonIcon(name);
  if (!icon) return;
  icon.classList.add("marino-icon");
  element.append(icon);
}

function labeledControl(label, control) {
  const wrapper = document.createElement("label");
  wrapper.className = "field";
  const caption = document.createElement("span");
  caption.textContent = label;
  wrapper.append(caption, control);
  return wrapper;
}

function iconShape(svg, tag, attrs) {
  const node = document.createElementNS(svg.namespaceURI, tag);
  node.setAttribute("fill", "none");
  node.setAttribute("stroke", "currentColor");
  node.setAttribute("stroke-width", "2");
  node.setAttribute("stroke-linecap", "round");
  node.setAttribute("stroke-linejoin", "round");
  for (const [key, value] of Object.entries(attrs)) {
    node.setAttribute(key, value);
  }
  svg.append(node);
}

function buttonIcon(name) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  svg.setAttribute("focusable", "false");
  const shape = (tag, attrs) => iconShape(svg, tag, attrs);
  switch (name) {
    case "edit":
      shape("path", { d: "M4 16.2V20h3.8L18.2 9.6 14.4 5.8 4 16.2z" });
      break;
    case "design":
      shape("rect", { x: "3", y: "3", width: "7", height: "7", rx: "1" });
      shape("rect", { x: "14", y: "3", width: "7", height: "7", rx: "1" });
      shape("rect", { x: "3", y: "14", width: "7", height: "7", rx: "1" });
      shape("rect", { x: "14", y: "14", width: "7", height: "7", rx: "1" });
      break;
    case "preview":
      shape("path", { d: "M2 12s3.5-6 10-6 10 6 10 6-3.5 6-10 6S2 12 2 12z" });
      shape("circle", { cx: "12", cy: "12", r: "3" });
      break;
    case "script":
      shape("rect", { x: "5", y: "3", width: "14", height: "18", rx: "1" });
      shape("path", { d: "M8 8h8M8 12h8M8 16h5" });
      break;
    case "assets":
      shape("rect", { x: "3", y: "5", width: "18", height: "14", rx: "1" });
      shape("circle", { cx: "8", cy: "9", r: "1.5" });
      shape("path", { d: "M5 16l5-5 4 4 5-5" });
      break;
    case "save":
      shape("path", { d: "M5 19h14M5 15v4M19 15v4M12 4v10M8 10l4 4 4-4" });
      break;
    case "add":
      shape("path", { d: "M12 5v14M5 12h14" });
      break;
    case "open":
      shape("path", { d: "M3 7h6l2 2h10v9H3z" });
      break;
    case "back":
      shape("path", { d: "M19 12H5M10 7l-5 5 5 5" });
      break;
    case "forward":
      shape("path", { d: "M5 12h14M14 7l5 5-5 5" });
      break;
    case "up":
      shape("path", { d: "M6 14l6-6 6 6" });
      break;
    case "down":
      shape("path", { d: "M6 10l6 6 6-6" });
      break;
    case "delete":
      shape("path", { d: "M4 7h16M10 4h4v3M6 7h12v13H6zM10 11v6M14 11v6" });
      break;
    case "apply":
      shape("path", { d: "M5 12l5 5L19 7" });
      break;
    case "import":
      shape("path", { d: "M12 3v10M8 9l4 4 4-4M4 16v4h16v-4" });
      break;
    case "embed":
      shape("path", { d: "M14 5c-3 0-4 2-4 4v8c0 2 2 3 4 2M14 9c-1 0-2 1-2 2v5" });
      break;
    case "settings":
      shape("circle", { cx: "12", cy: "12", r: "3" });
      shape("path", { d: "M12 3v3M12 18v3M3 12h3M18 12h3M5.6 5.6l2.1 2.1M16.3 16.3l2.1 2.1M18.4 5.6l-2.1 2.1M7.7 16.3l-2.1 2.1" });
      break;
    default:
      return null;
  }
  return svg;
}

function eyeIcon(hidden) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  svg.setAttribute("focusable", "false");
  const eye = document.createElementNS(svg.namespaceURI, "path");
  eye.setAttribute("d", "M2 12s3.5-6 10-6 10 6 10 6-3.5 6-10 6S2 12 2 12z");
  eye.setAttribute("fill", "none");
  eye.setAttribute("stroke", "currentColor");
  eye.setAttribute("stroke-width", "2");
  const pupil = document.createElementNS(svg.namespaceURI, "circle");
  pupil.setAttribute("cx", "12");
  pupil.setAttribute("cy", "12");
  pupil.setAttribute("r", "3");
  pupil.setAttribute("fill", "none");
  pupil.setAttribute("stroke", "currentColor");
  pupil.setAttribute("stroke-width", "2");
  svg.append(eye, pupil);
  if (!hidden) {
    const slash = document.createElementNS(svg.namespaceURI, "path");
    slash.setAttribute("d", "M4 20L20 4");
    slash.setAttribute("fill", "none");
    slash.setAttribute("stroke", "currentColor");
    slash.setAttribute("stroke-width", "2");
    svg.append(slash);
  }
  return svg;
}

export function syncPasswordToggle(input) {
  const button = input.parentElement?.querySelector(":scope > .password-toggle");
  if (!button) {
    return;
  }
  const hidden = input.type === "password";
  button.replaceChildren(eyeIcon(hidden));
  const name = hidden ? "Show password" : "Hide password";
  button.setAttribute("aria-label", name);
  button.title = name;
  button.setAttribute("aria-pressed", hidden ? "false" : "true");
}

function passwordField(input) {
  const button = document.createElement("button");
  button.type = "button";
  button.className = "password-toggle";
  button.addEventListener("click", () => {
    input.type = input.type === "password" ? "text" : "password";
    syncPasswordToggle(input);
  });
  const line = document.createElement("span");
  line.className = "password-line";
  line.append(input, button);
  syncPasswordToggle(input);
  return line;
}

function paintColors(element, background, foreground, isRoot) {
  if (!isRoot && element.dataset.marinoControl === "true") {
    return;
  }
  const tag = element.tagName;
  const type = element.getAttribute?.("type") ?? "";
  const nativeMark = tag === "INPUT" &&
    (type === "checkbox" || type === "radio" || type === "range");
  const codeText = tag === "TEXTAREA" && element.closest(".code-editor");
  const face = controlFace(background, foreground);
  const raised = face && !nativeMark && !codeText && (
    tag === "BUTTON" || tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA" ||
    element.classList?.contains("code-highlight") ||
    element.classList?.contains("code-editor")
  );
  // A button's fill lives on the class so :hover can replace it. An inline
  // background would freeze the face and hide that hover.
  if (background && tag !== "svg" && !nativeMark && !codeText &&
      !(tag === "BUTTON" && face)) {
    element.style.backgroundColor = raised ? face.fill : background;
  }
  if (raised && !element.classList?.contains("code-editor")) {
    element.style.border = `1px solid ${face.edge}`;
    element.style.borderRadius = "4px";
  }
  if (tag === "BUTTON" && face) {
    element.classList.add("marino-face");
    element.style.setProperty("--marino-face", face.fill);
    element.style.setProperty("--marino-face-hover", face.hover);
    element.style.setProperty("--marino-edge", face.edge);
  }
  if (nativeMark && face) {
    element.style.accentColor = face.edge;
  }
  if (foreground && !codeText) {
    element.style.color = foreground;
    if (tag === "TEXTAREA" || tag === "INPUT") {
      element.style.caretColor = foreground;
    }
  }
  for (const child of element.children) {
    paintColors(child, background, foreground, false);
  }
}

export function renderControl(controlId, controls, status, actionRuntime, dom, theme = {}) {
  const control = controls[controlId];
  const element = renderControlContent(
    controlId, controls, status, actionRuntime, dom, theme,
  );
  if (control.margin !== undefined) {
    element.style.margin = `${control.margin}px`;
  }
  if (control.padding !== undefined) {
    element.style.padding = `${control.padding}px`;
  }
  if (control.fontSize !== undefined) {
    element.style.fontSize = typeof control.fontSize === "number"
      ? `${control.fontSize}px`
      : control.fontSize;
  }
  if (control.borderStyle !== undefined || control.borderColor !== undefined ||
      control.borderWidth !== undefined) {
    element.style.borderStyle = control.borderStyle ?? "solid";
    element.style.borderColor = control.borderColor ?? "#000000";
    element.style.borderWidth = `${control.borderWidth ?? 1}px`;
  }
  if (control.width !== undefined) {
    element.style.width = dimensionCss(control.width);
    // A percentage height fills leftover space. flex:none would cancel that.
    if (!dimensionIsPercent(control.height)) {
      element.style.flex = "none";
    }
  }
  if (control.maxWidth !== undefined) {
    element.style.maxWidth = `${control.maxWidth}px`;
  }
  if (control.height !== undefined && control.type !== "scrollPanel") {
    element.style.height = dimensionCss(control.height);
  }
  if (control.matchField === true) {
    element.classList.add("match-field");
    watchMatchField(element);
  }
  if (wantsAvailableHeight(controls, control)) {
    element.classList.add("fill-available");
  }
  if (control.center) {
    element.dataset.centerControl = "true";
    element.style.flex = "none";
    element.style.alignSelf = "center";
  }
  if (typeof control.aspectRatio === "number") {
    element.dataset.aspectRatio = String(control.aspectRatio);
    element.classList.add("aspect-fit");
    element.style.flex = "none";
    element.style.alignSelf = "center";
    if (typeof control.width === "number") {
      element.dataset.aspectWidthPixels = String(control.width);
    } else if (typeof control.width === "string" && control.width.endsWith("%")) {
      element.dataset.aspectWidthPercent = control.width.slice(0, -1);
    }
    if (typeof control.height === "number") {
      element.dataset.aspectHeightPixels = String(control.height);
    } else if (typeof control.height === "string" && control.height.endsWith("%")) {
      element.dataset.aspectHeightPercent = control.height.slice(0, -1);
    }
  }
  element.dataset.marinoControl = "true";
  dom.register(controlId, element);
  if ((control.type === "textField" || control.type === "textArea") &&
      control.plainKeys === true) {
    dom.setPlainKeys(controlId, true);
  }
  if (control.media !== undefined) {
    trackResponsiveVisibility(element, control.media);
  }
  const colors = effectiveColors(control, theme);
  if (colors.background || colors.foreground) {
    if (colors.foreground) {
      element.style.setProperty("--marino-placeholder", colors.foreground);
      element.classList.add("marino-colored");
    }
    paintColors(element, colors.background, colors.foreground, true);
  }
  if (control.type === "group" && control.actions && control.actions.click) {
    element.setAttribute("role", "button");
    element.tabIndex = 0;
    element.style.cursor = "pointer";
    element.setAttribute("aria-label", "Choose color");
    element.addEventListener("keydown", (event) => {
      if (event.key !== "Enter" && event.key !== " ") return;
      event.preventDefault();
      element.click();
    });
  }
  for (const [eventType, action] of Object.entries(control.actions ?? {})) {
    if (eventType === "reorder" || eventType === "context" || control.type === "tabs") continue;
    const targets = actionTargets(control.type, element);
    for (const target of targets[eventType] ?? []) {
      if (eventType === "enter") {
        target.addEventListener("keydown", (event) => {
          if (event.key === "Enter") {
            event.preventDefault();
            actionRuntime.invoke(controlId, eventType);
          }
        });
      } else {
        target.addEventListener(eventType, () => {
          if (target.dataset.marinoQuiet === "true") return;
          actionRuntime.invoke(controlId, eventType);
        });
      }
    }
    if (!targets[eventType]?.length && action) {
      throw new Error(`No '${eventType}' event target exists for control '${controlId}'.`);
    }
  }
  return element;
}

function actionTargets(type, element) {
  if (type === "group") {
    return { click: [element] };
  }
  const selectors = {
    button: { click: "button" },
    comboBox: { change: "select" },
    textField: { input: "input", enter: "input" },
    textArea: { input: "textarea" },
    checkbox: { change: "input[type=checkbox]" },
    radioGroup: { change: "input[type=radio]" },
    slider: { input: "input[type=range]" },
    list: { change: "select, .reorder-list" },
  };
  return Object.fromEntries(
    Object.entries(selectors[type] ?? {}).map(([event, selector]) => [
      event,
      element.matches(selector)
        ? [element]
        : [...element.querySelectorAll(selector)],
    ]),
  );
}

export function clampStatus(text) {
  const raw = String(text ?? "");
  const limit = raw.length < 240 ? raw.length : 240;
  let out = "";
  for (let index = 0; index < limit; index += 1) {
    const ch = raw[index];
    out += ch === "\n" || ch === "\r" || ch === "\t" ? " " : ch;
  }
  return out;
}

function closeContextMenu() {
  document.querySelectorAll(".context-menu").forEach((menu) => {
    if (menu.marinoDismiss) {
      document.removeEventListener("pointerdown", menu.marinoDismiss, true);
      document.removeEventListener("keydown", menu.marinoDismiss);
    }
    menu.remove();
  });
}

function fillContextItems(parent, items, status, actionRuntime, dom) {
  items.forEach((item) => {
    if (Array.isArray(item.items)) {
      const label = document.createElement("div");
      label.className = "context-menu-label";
      label.textContent = item.text;
      const nested = document.createElement("div");
      nested.className = "context-menu-nested";
      fillContextItems(nested, item.items, status, actionRuntime, dom);
      parent.append(label, nested);
      return;
    }
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = item.text;
    button.addEventListener("click", () => {
      closeContextMenu();
      writeStatus(status, item.message);
      if (item.group && dom) dom.setMenuChoice(item.group, item.text);
      if (item.action && actionRuntime) actionRuntime.invokeAction(item.action);
    });
    parent.append(button);
  });
}

function presentContextMenu(target, event, status, actionRuntime, dom) {
  const items = contextItems(target.marinoContextMenu);
  if (items.length === 0) return;
  showContextMenu(items, event.clientX, event.clientY, status, actionRuntime, dom);
}

function showContextMenu(items, x, y, status, actionRuntime, dom) {
  closeContextMenu();
  const menu = document.createElement("div");
  menu.className = "context-menu";
  fillContextItems(menu, items, status, actionRuntime, dom);
  const host = document.getElementById("window") || document.body;
  host.append(menu);
  const bounds = menu.getBoundingClientRect();
  menu.style.left = `${Math.max(4, Math.min(x, window.innerWidth - bounds.width - 4))}px`;
  menu.style.top = `${Math.max(4, Math.min(y, window.innerHeight - bounds.height - 4))}px`;
  const dismiss = (event) => {
    if (event.type === "keydown" && event.key !== "Escape") return;
    if (event.type === "pointerdown" && menu.contains(event.target)) return;
    closeContextMenu();
  };
  menu.marinoDismiss = dismiss;
  setTimeout(() => {
    document.addEventListener("pointerdown", dismiss, true);
    document.addEventListener("keydown", dismiss);
  }, 0);
}

function writeStatus(status, text) {
  if (status) status.textContent = clampStatus(text);
}

export function fillReorderList(list, options, selectedIndex) {
  list.replaceChildren(...options.map((option, index) => {
    const row = document.createElement("div");
    row.className = "reorder-row";
    row.setAttribute("role", "option");
    row.dataset.index = String(index);
    row.textContent = option;
    row.setAttribute("aria-selected", index === selectedIndex ? "true" : "false");
    return row;
  }));
}

export function selectedReorderIndex(list) {
  const row = list.querySelector(":scope > .reorder-row[aria-selected='true']");
  if (!row) return -1;
  const index = Number(row.dataset.index);
  return Number.isInteger(index) ? index : -1;
}

export function setReorderDropMark(list, index, place) {
  const rows = [...list.querySelectorAll(":scope > .reorder-row")];
  rows.forEach((row) => {
    row.classList.remove("drop-before", "drop-after", "drop-into");
  });
  if (index < 0 || place === "") return;
  const row = rows[index];
  if (!row) {
    throw new Error("Drop mark index is out of range.");
  }
  if (place === "before") row.classList.add("drop-before");
  else if (place === "after") row.classList.add("drop-after");
  else if (place === "into") row.classList.add("drop-into");
  else throw new Error("setDropMark place must be before, after, or into.");
}

export function moveDragSource(list, index) {
  const rows = [...list.querySelectorAll(":scope > .reorder-row")];
  const highlight = assignDragSource(list.marinoDrag, rows.length, index);
  rows.forEach((row) => row.classList.remove("reorder-source"));
  if (highlight) rows[index].classList.add("reorder-source");
}

function attachReorderDrag(list, controlId, actionRuntime) {
  let drag = null;
  let scrollTimer = 0;
  const rows = () => [...list.querySelectorAll(":scope > .reorder-row")];
  function stopScroll() {
    if (scrollTimer) {
      window.clearInterval(scrollTimer);
      scrollTimer = 0;
    }
  }
  function finish(cancel) {
    const armed = drag && drag.armed;
    const from = drag ? drag.from : -1;
    stopScroll();
    list.classList.remove("reorder-dragging");
    rows().forEach((row) => row.classList.remove("reorder-source"));
    list.marinoDrag = null;
    drag = null;
    if (!armed) return;
    actionRuntime.invoke(controlId, "reorder", {
      from,
      index: -1,
      place: cancel ? "cancel" : "drop",
    });
  }
  function placeAt(clientX, clientY) {
    const items = rows();
    if (items.length === 0) return null;
    const hit = document.elementFromPoint(clientX, clientY);
    const row = hit && hit.closest ? hit.closest(".reorder-row") : null;
    if (row && list.contains(row)) {
      const rect = row.getBoundingClientRect();
      const fraction = rect.height > 0 ? (clientY - rect.top) / rect.height : 0.5;
      const index = Number(row.dataset.index);
      let place = "into";
      if (fraction < 0.28) place = "before";
      else if (fraction > 0.72) place = "after";
      return { index, place };
    }
    const first = items[0].getBoundingClientRect();
    const last = items[items.length - 1].getBoundingClientRect();
    if (clientY < first.top + first.height / 2) return { index: 0, place: "before" };
    return { index: items.length - 1, place: "after" };
  }
  list.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    const row = event.target.closest ? event.target.closest(".reorder-row") : null;
    if (!row || !list.contains(row)) return;
    list.focus();
    const index = Number(row.dataset.index);
    drag = {
      pointer: event.pointerId,
      from: index,
      x: event.clientX,
      y: event.clientY,
      clientX: event.clientX,
      clientY: event.clientY,
      armed: false,
      lastKey: "",
    };
    list.marinoDrag = drag;
    rows().forEach((item, itemIndex) => {
      item.setAttribute("aria-selected", itemIndex === index ? "true" : "false");
    });
  });
  list.addEventListener("pointermove", (event) => {
    if (!drag || event.pointerId !== drag.pointer) return;
    const dx = event.clientX - drag.x;
    const dy = event.clientY - drag.y;
    if (!drag.armed) {
      if (dx * dx + dy * dy < 64) return;
      const allowed = actionRuntime.invoke(controlId, "reorder", {
        from: drag.from,
        index: drag.from,
        place: "start",
      });
      if (!allowed) {
        drag = null;
        return;
      }
      drag.armed = true;
      list.classList.add("reorder-dragging");
      const source = rows()[drag.from];
      if (source) source.classList.add("reorder-source");
      list.setPointerCapture(event.pointerId);
      stopScroll();
      scrollTimer = window.setInterval(() => {
        if (!drag || !drag.armed) return;
        const rect = list.getBoundingClientRect();
        let scrolled = false;
        if (drag.clientY < rect.top + 24) {
          list.scrollTop -= 12;
          scrolled = true;
        } else if (drag.clientY > rect.bottom - 24) {
          list.scrollTop += 12;
          scrolled = true;
        }
        if (!scrolled) return;
        const hit = placeAt(drag.clientX, drag.clientY);
        if (!hit) return;
        const key = `${hit.index}:${hit.place}`;
        if (key === drag.lastKey) return;
        drag.lastKey = key;
        actionRuntime.invoke(controlId, "reorder", {
          from: drag.from,
          index: hit.index,
          place: hit.place,
        });
      }, 50);
    }
    drag.clientX = event.clientX;
    drag.clientY = event.clientY;
    const hit = placeAt(event.clientX, event.clientY);
    if (!hit) return;
    const key = `${hit.index}:${hit.place}`;
    if (key === drag.lastKey) return;
    drag.lastKey = key;
    actionRuntime.invoke(controlId, "reorder", {
      from: drag.from,
      index: hit.index,
      place: hit.place,
    });
  });
  list.addEventListener("pointerup", (event) => {
    if (!drag || event.pointerId !== drag.pointer) return;
    const armed = drag.armed;
    finish(false);
    /* A press selects the row. Change waits until release so a drag does not
     * open the row or toggle a folder before the gesture is known. */
    if (!armed) list.dispatchEvent(new Event("change", { bubbles: true }));
  });
  list.addEventListener("pointercancel", (event) => {
    if (!drag || event.pointerId !== drag.pointer) return;
    finish(true);
  });
  list.addEventListener("keydown", (event) => {
    if (event.key !== "Escape" || !drag || !drag.armed) return;
    event.preventDefault();
    finish(true);
  });
}

function renderControlContent(controlId, controls, status, actionRuntime, dom, theme) {
  const control = controls[controlId];
  switch (control.type) {
    case "label": {
      const label = document.createElement("p");
      label.className = "control-label";
      label.textContent = control.text;
      return label;
    }
    case "button": {
      const button = document.createElement("button");
      button.type = "button";
      const icon = buttonIconNames.has(control.icon) ? buttonIcon(control.icon) : null;
      if (icon) {
        button.className = "icon-button";
        button.append(icon);
        button.setAttribute("aria-label", control.text);
        button.title = control.text;
        button.addEventListener("click", () => {
          writeStatus(status, control.clickedText);
        });
      } else {
        button.textContent = control.text;
        button.addEventListener("click", () => {
          writeStatus(status, control.clickedText);
        });
      }
      return button;
    }
    case "comboBox": {
      const select = document.createElement("select");
      control.options.forEach((option) => {
        const element = document.createElement("option");
        element.textContent = option;
        select.append(element);
      });
      select.selectedIndex = control.selectedIndex;
      select.addEventListener("change", () => {
        const caption = control.label || controlId;
        writeStatus(status, `${caption}: ${select.value}`);
      });
      return control.label ? labeledControl(control.label, select) : select;
    }
    case "textField": {
      const input = document.createElement("input");
      const caption = control.label ?? controlId;
      input.type = control.password ? "password" : "text";
      input.value = control.value;
      input.placeholder = control.placeholder ?? "";
      if (control.autocomplete !== undefined) {
        input.autocomplete = control.autocomplete;
      }
      input.addEventListener("input", () => {
        writeStatus(status, input.type === "password"
          ? `${caption}: hidden`
          : `${caption}: ${input.value}`);
      });
      const field = control.password ? passwordField(input) : input;
      return control.label ? labeledControl(control.label, field) : field;
    }
    case "textArea": {
      const input = document.createElement("textarea");
      input.value = control.value;
      input.rows = 4;
      if (control.readOnly === true) {
        input.readOnly = true;
        input.style.fontFamily = "ui-monospace, monospace";
      }
      if (typeof control.height === "number") {
        input.style.minHeight = "0";
        input.style.resize = "none";
        input.style.overflowY = "auto";
      }
      const field = control.highlight === "javascript"
        ? mountJavascriptEditor(input)
        : input;
      if (control.readOnly !== true) {
        input.addEventListener("input", () => {
          writeStatus(status, `${control.label}: ${input.value}`);
        });
      }
      return labeledControl(control.label, field);
    }
    case "checkbox": {
      const label = document.createElement("label");
      label.className = "check-field";
      const input = document.createElement("input");
      input.type = "checkbox";
      input.checked = control.checked;
      input.addEventListener("change", () => {
        writeStatus(status, `${control.label}: ${input.checked ? "on" : "off"}`);
      });
      label.append(input, document.createTextNode(control.label));
      return label;
    }
    case "radioGroup": {
      const group = document.createElement("fieldset");
      const legend = document.createElement("legend");
      legend.textContent = control.label;
      group.append(legend);
      const name = `radio-${nextRadioId++}`;
      control.options.forEach((option, index) => {
        const label = document.createElement("label");
        label.className = "radio-option";
        const input = document.createElement("input");
        input.type = "radio";
        input.name = name;
        input.value = option;
        input.checked = index === control.selectedIndex;
        input.addEventListener("change", () => {
          writeStatus(status, `${control.label}: ${option}`);
        });
        label.append(input, document.createTextNode(option));
        group.append(label);
      });
      return group;
    }
    case "slider": {
      const input = document.createElement("input");
      input.type = "range";
      input.min = control.min;
      input.max = control.max;
      input.value = control.value;
      const value = document.createElement("output");
      value.value = control.value;
      input.addEventListener("input", () => {
        value.value = input.value;
        writeStatus(status, `${control.label}: ${input.value}`);
      });
      const slider = document.createElement("span");
      slider.className = "slider-control";
      slider.append(input, value);
      return labeledControl(control.label, slider);
    }
    case "list": {
      if (control.actions && control.actions.reorder) {
        const list = document.createElement("div");
        list.className = "reorder-list";
        list.setAttribute("role", "listbox");
        list.tabIndex = 0;
        fillReorderList(list, control.options, control.selectedIndex);
        attachReorderDrag(list, controlId, actionRuntime);
        if (Array.isArray(control.contextMenu) && control.contextMenu.length) {
          list.marinoContextMenu = { items: control.contextMenu };
          list.addEventListener("contextmenu", (event) => {
            const target = event.target && event.target.nodeType === 1
              ? event.target
              : event.target && event.target.parentElement;
            const row = target && target.closest ? target.closest(".reorder-row") : null;
            const inside = !!(row && list.contains(row));
            event.preventDefault();
            let index = -1;
            if (inside) {
              index = Number(row.dataset.index);
              if (!Number.isInteger(index)) index = -1;
              [...list.querySelectorAll(":scope > .reorder-row")].forEach((item, itemIndex) => {
                item.setAttribute("aria-selected", itemIndex === index ? "true" : "false");
              });
            }
            if (actionRuntime) actionRuntime.invoke(controlId, "context", { index });
            presentContextMenu(list, event, status, actionRuntime, dom);
          });
        }
        return labeledControl(control.label, list);
      }
      const select = document.createElement("select");
      select.size = Math.max(control.options.length, 2);
      control.options.forEach((option) => {
        const element = document.createElement("option");
        element.textContent = option;
        select.append(element);
      });
      select.selectedIndex = control.selectedIndex;
      select.addEventListener("change", () => {
        if (select.dataset.marinoQuiet === "true") return;
        writeStatus(status, `${control.label}: ${select.value}`);
      });
      if (Array.isArray(control.contextMenu) && control.contextMenu.length) {
        select.marinoContextMenu = { items: control.contextMenu };
        select.addEventListener("contextmenu", (event) => {
          const option = event.target instanceof HTMLOptionElement ? event.target : null;
          event.preventDefault();
          let index = -1;
          if (option) {
            index = option.index;
            if (select.selectedIndex !== option.index) {
              select.dataset.marinoQuiet = "true";
              select.selectedIndex = option.index;
              select.dataset.marinoQuiet = "false";
            }
          }
          if (actionRuntime) actionRuntime.invoke(controlId, "context", { index });
          presentContextMenu(select, event, status, actionRuntime, dom);
        });
      }
      // A click on the row that is already selected does not fire change.
      let indexBeforePress = select.selectedIndex;
      select.addEventListener("mousedown", () => {
        indexBeforePress = select.selectedIndex;
      });
      select.addEventListener("click", (event) => {
        const option = event.target;
        if (!(option instanceof HTMLOptionElement)) return;
        if (option.index !== indexBeforePress) return;
        select.dispatchEvent(new Event("change", { bubbles: true }));
      });
      return labeledControl(control.label, select);
    }
    case "panel": {
      const panel = document.createElement("section");
      panel.className = "view-panel";
      const children = document.createElement("div");
      children.className = "control-list";
      if (wantsAvailableHeight(controls, control)) {
        children.classList.add("fill-available");
      }
      control.children.forEach((childId) => {
        children.append(renderControl(
          childId, controls, status, actionRuntime, dom, theme,
        ));
      });
      panel.append(children);
      return panel;
    }
    case "dialog": {
      const dialog = document.createElement("dialog");
      dialog.className = "marino-dialog";
      const heading = document.createElement("h2");
      heading.textContent = control.label;
      const children = document.createElement("div");
      children.className = "control-list";
      control.children.forEach((childId) => {
        children.append(renderControl(
          childId, controls, status, actionRuntime, dom, theme,
        ));
      });
      dialog.append(heading, children);
      dialog.addEventListener("cancel", (event) => {
        event.preventDefault();
        dialog.close();
      });
      return dialog;
    }
    case "tabs": {
      const root = document.createElement("div");
      root.className = "tab-control";
      const header = document.createElement("div");
      header.className = "tab-header";
      const strip = document.createElement("div");
      strip.className = "tab-strip";
      strip.setAttribute("role", "tablist");
      const pages = document.createElement("div");
      pages.className = "tab-pages";
      const pageNodes = [];
      const tabButtons = [];
      const state = { index: control.selectedIndex };
      function pageTitle(page, id) {
        if (typeof page.title === "string" && page.title !== "") return page.title;
        if (typeof page.label === "string" && page.label !== "") return page.label;
        if (typeof page.text === "string" && page.text !== "") return page.text;
        return id;
      }
      function selectTab(index, reveal) {
        const open = reveal || pageNodes.some((page) => !page.hidden);
        state.index = index;
        pageNodes.forEach((page, pageIndex) => {
          const selected = pageIndex === index;
          page.hidden = !(open && selected);
          const tab = tabButtons[pageIndex];
          tab.classList.toggle("selected", selected);
          tab.setAttribute("aria-selected", selected ? "true" : "false");
        });
      }
      (control.leading ?? []).forEach((childId) => {
        header.append(renderControl(
          childId, controls, status, actionRuntime, dom, theme,
        ));
      });
      header.append(strip);
      control.children.forEach((childId, index) => {
        const page = renderControl(
          childId, controls, status, actionRuntime, dom, theme,
        );
        const title = pageTitle(controls[childId], childId);
        const tab = document.createElement("button");
        tab.type = "button";
        tab.className = "tab";
        tab.setAttribute("role", "tab");
        tab.textContent = title;
        tab.addEventListener("click", () => {
          selectTab(index, true);
          writeStatus(status, title);
          actionRuntime.invoke(controlId, "change");
        });
        strip.append(tab);
        pages.append(page);
        pageNodes.push(page);
        tabButtons.push(tab);
      });
      root.append(header, pages);
      root.marinoTabs = {
        get index() { return state.index; },
        select: selectTab,
        count: pageNodes.length,
      };
      selectTab(control.selectedIndex, true);
      return root;
    }
    case "group": {
      const group = document.createElement("div");
      group.className = "control-list control-group";
      if (control.layout?.spread === false) {
        group.classList.add("packed");
      }
      control.children.forEach((childId) => {
        group.append(renderControl(
          childId, controls, status, actionRuntime, dom, theme,
        ));
      });
      trackResponsiveLayout(group, control.layout ?? { type: "vertical" });
      return group;
    }
    case "image": {
      const image = document.createElement("img");
      image.className = "control-image";
      image.alt = "";
      return image;
    }
    case "wireframe": {
      const canvas = document.createElement("canvas");
      canvas.className = "wireframe-surface";
      return canvas;
    }
    case "graphics": {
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
    }
    case "scrollPanel": {
      const panel = document.createElement("section");
      panel.className = "scroll-panel";
      panel.style.height = dimensionCss(control.height);
      const heading = document.createElement("h2");
      heading.textContent = control.label;
      const children = document.createElement("div");
      children.className = "control-list";
      control.children.forEach((childId) => {
        children.append(renderControl(
          childId, controls, status, actionRuntime, dom, theme,
        ));
      });
      panel.append(heading, children);
      return panel;
    }
    default:
      throw new Error(`Unsupported control type: ${control.type}`);
  }
}

function dimensionCss(value) {
  return typeof value === "number" ? `${value}px` : value;
}

function dimensionIsPercent(value) {
  return typeof value === "string" && value.endsWith("%");
}

// A percentage height needs a parent with a real height. Mark the control and
// every ancestor so leftover space in the panel reaches the percentage.
function wantsAvailableHeight(controls, control) {
  if (dimensionIsPercent(control.height)) return true;
  if (!Array.isArray(control.children)) return false;
  return control.children.some((childId) =>
    wantsAvailableHeight(controls, controls[childId]));
}

let nextRadioId = 0;

const responsiveElements = [];
const responsiveControls = [];

export function trackResponsiveLayout(element, layout) {
  responsiveElements.push({ element, layout });
  applyResponsiveLayout({ element, layout }, window.innerWidth);
}

function watchMatchField(element) {
  const sync = () => {
    const parent = element.parentElement;
    let target = 0;
    if (!parent) return;
    for (const child of parent.children) {
      if (child === element || child.classList.contains("match-field")) continue;
      if (!isShown(child)) continue;
      target = Math.max(target, child.offsetHeight);
    }
    if (target <= 0) return;
    if (element.style.flex === "none" &&
        element.offsetWidth === target && element.offsetHeight === target) {
      return;
    }
    element.style.boxSizing = "border-box";
    element.style.flex = "none";
    element.style.alignSelf = "center";
    element.style.width = `${target}px`;
    element.style.height = `${target}px`;
  };
  const observe = () => {
    const parent = element.parentElement;
    if (!parent || typeof ResizeObserver !== "function") {
      sync();
      return;
    }
    const observer = new ResizeObserver(sync);
    observer.observe(parent);
    for (const child of parent.children) observer.observe(child);
    sync();
  };
  if (element.parentElement) observe();
  else queueMicrotask(observe);
}

function trackResponsiveVisibility(element, media) {
  const responsiveControl = { element, media };
  responsiveControls.push(responsiveControl);
  applyResponsiveVisibility(responsiveControl, window.innerWidth);
}

function applyResponsiveVisibility({ element, media }, width) {
  element.style.display = resolveControlVisibility(media, width) ? "" : "none";
}

function applyResponsiveLayout({ element, layout }, width) {
  const type = resolveLayoutType(layout, width);
  element.classList.toggle("horizontal", type === "horizontal");
  element.classList.toggle("centered", type === "center");
  element.classList.toggle("align-start", layout.align === "start");
  element.classList.toggle("align-center", layout.align === "center");
  element.classList.toggle("align-end", layout.align === "end");
  for (const child of element.children) {
    if (child.dataset.centerControl !== "true") continue;
    const aspect = child.classList.contains("aspect-fit");
    child.style.alignSelf = type === "horizontal" ? "" : "center";
    child.style.marginInlineStart = type === "horizontal" && !aspect ? "auto" : "";
    child.style.marginInlineEnd = type === "horizontal" && !aspect ? "auto" : "";
  }
}

function outerHeight(element) {
  const style = getComputedStyle(element);
  return element.offsetHeight +
    (Number.parseFloat(style.marginTop) || 0) +
    (Number.parseFloat(style.marginBottom) || 0);
}

function outerWidth(element) {
  const style = getComputedStyle(element);
  return element.offsetWidth +
    (Number.parseFloat(style.marginLeft) || 0) +
    (Number.parseFloat(style.marginRight) || 0);
}

function isShown(element) {
  return !element.hasAttribute("hidden") && element.style.display !== "none";
}

function stacksVertically(parentStyle, node, child) {
  const display = parentStyle.display;
  if (display === "flex" || display === "inline-flex") {
    return parentStyle.flexDirection !== "row" &&
      parentStyle.flexDirection !== "row-reverse";
  }
  if (display === "grid" || display === "inline-grid") {
    return getComputedStyle(node).gridColumnStart ===
      getComputedStyle(child).gridColumnStart;
  }
  return true;
}

function leftoverSize(element) {
  const windowElement = document.getElementById("window");
  if (!windowElement) return null;
  const controls = document.getElementById("controls");
  const side = windowElement.classList.contains("ad-side") &&
    controls && controls.contains(element);
  const origin = side ? controls : windowElement;
  const originStyle = getComputedStyle(origin);
  let availableHeight = origin.clientHeight -
    (Number.parseFloat(originStyle.paddingTop) || 0) -
    (Number.parseFloat(originStyle.paddingBottom) || 0);
  let node = element;
  while (node && node !== origin) {
    const parent = node.parentElement;
    if (!parent) break;
    const parentStyle = getComputedStyle(parent);
    availableHeight -= (Number.parseFloat(parentStyle.paddingTop) || 0) +
      (Number.parseFloat(parentStyle.paddingBottom) || 0);
    const stacked = [...parent.children].filter((child) =>
      child !== node && !child.hasAttribute("hidden") &&
      stacksVertically(parentStyle, node, child));
    if (stacked.length > 0) {
      const gap = Number.parseFloat(parentStyle.rowGap) ||
        Number.parseFloat(parentStyle.gap) || 0;
      for (const child of stacked) availableHeight -= outerHeight(child);
      availableHeight -= gap * stacked.length;
    }
    node = parent;
  }
  const ownStyle = getComputedStyle(element);
  const parent = element.parentElement;
  const parentStyle = parent ? getComputedStyle(parent) : null;
  let availableWidth = parent ? parent.clientWidth : origin.clientWidth;
  const row = parentStyle &&
    (parentStyle.display === "flex" || parentStyle.display === "inline-flex") &&
    (parentStyle.flexDirection === "row" || parentStyle.flexDirection === "row-reverse");
  if (row && parent) {
    availableWidth -= (Number.parseFloat(parentStyle.paddingLeft) || 0) +
      (Number.parseFloat(parentStyle.paddingRight) || 0);
    const siblings = [...parent.children].filter((child) =>
      child !== element && isShown(child));
    const gap = Number.parseFloat(parentStyle.columnGap) ||
      Number.parseFloat(parentStyle.gap) || 0;
    for (const child of siblings) availableWidth -= outerWidth(child);
    if (siblings.length > 0) availableWidth -= gap * siblings.length;
  }
  const ownCentered = element.style.marginInlineStart === "auto" ||
    element.style.marginInlineEnd === "auto";
  availableWidth -= ownCentered ? 0 : (Number.parseFloat(ownStyle.marginLeft) || 0) +
    (Number.parseFloat(ownStyle.marginRight) || 0);
  availableHeight -= (Number.parseFloat(ownStyle.marginTop) || 0) +
    (Number.parseFloat(ownStyle.marginBottom) || 0);
  return {
    width: Math.max(1, Math.floor(availableWidth)),
    height: Math.max(1, Math.floor(availableHeight)),
  };
}

export function applyAspectFit() {
  for (const element of document.querySelectorAll("[data-aspect-ratio]")) {
    watchAspectParent(element);
    const ratio = Number(element.dataset.aspectRatio);
    if (!Number.isFinite(ratio) || ratio <= 0) continue;
    const available = leftoverSize(element);
    if (!available) continue;
    let widthCap = available.width;
    let heightCap = available.height;
    if (element.dataset.aspectWidthPercent) {
      const percent = Number(element.dataset.aspectWidthPercent);
      const parentWidth = element.parentElement ? element.parentElement.clientWidth : widthCap;
      widthCap = Math.min(widthCap, parentWidth * percent / 100);
    }
    if (element.dataset.aspectWidthPixels) {
      widthCap = Math.min(widthCap, Number(element.dataset.aspectWidthPixels));
    }
    if (element.dataset.aspectHeightPercent) {
      const percent = Number(element.dataset.aspectHeightPercent);
      heightCap = Math.min(heightCap, available.height * percent / 100);
    }
    if (element.dataset.aspectHeightPixels) {
      heightCap = Math.min(heightCap, Number(element.dataset.aspectHeightPixels));
    }
    if (element.style.maxWidth.endsWith("px")) {
      widthCap = Math.min(widthCap, Number.parseFloat(element.style.maxWidth));
    }
    if (heightCap > 4) heightCap -= 4;
    const byWidth = widthCap / ratio;
    const width = byWidth <= heightCap ? widthCap : Math.max(1, Math.round(heightCap * ratio));
    const height = byWidth <= heightCap ? Math.max(1, Math.round(byWidth)) : heightCap;
    const nextWidth = `${width}px`;
    const nextHeight = `${height}px`;
    const currentWidth = Number.parseFloat(element.style.width);
    const currentHeight = Number.parseFloat(element.style.height);
    if (!Number.isFinite(currentWidth) || !Number.isFinite(currentHeight) ||
        Math.abs(currentWidth - width) > 1 || Math.abs(currentHeight - height) > 1) {
      element.style.width = nextWidth;
      element.style.height = nextHeight;
      element.style.flex = "none";
      element.style.alignSelf = "center";
    }
  }
}

let aspectWatch = null;
const aspectObserved = new WeakSet();

function watchAspectParent(element) {
  const parent = element.parentElement;
  if (!aspectWatch || !parent || aspectObserved.has(parent)) return;
  aspectObserved.add(parent);
  aspectWatch.observe(parent);
}

export function watchAspectFit(windowElement) {
  if (aspectWatch || !windowElement) return;
  aspectWatch = new ResizeObserver(() => applyAspectFit());
  aspectWatch.observe(windowElement);
  const controls = document.getElementById("controls");
  if (controls) {
    aspectObserved.add(controls);
    aspectWatch.observe(controls);
  }
  applyAspectFit();
}

export function updateResponsiveLayouts() {
  const width = window.innerWidth;
  for (let i = responsiveElements.length - 1; i >= 0; i--) {
    if (!responsiveElements[i].element.isConnected && responsiveElements[i].seen) {
      responsiveElements.splice(i, 1);
      continue;
    }
    responsiveElements[i].seen = responsiveElements[i].element.isConnected;
    applyResponsiveLayout(responsiveElements[i], width);
  }
  for (let i = responsiveControls.length - 1; i >= 0; i--) {
    if (!responsiveControls[i].element.isConnected && responsiveControls[i].seen) {
      responsiveControls.splice(i, 1);
      continue;
    }
    responsiveControls[i].seen = responsiveControls[i].element.isConnected;
    applyResponsiveVisibility(responsiveControls[i], width);
  }
  applyAspectFit();
}

export function renderMenus(menus, status, menuBar, actionRuntime, dom) {
  // A details element stays open on its own. Close the siblings when one opens.
  function closeSiblingMenus(menu) {
    const parent = menu.parentElement;
    if (!parent) return;
    for (let i = 0; i < parent.children.length; i++) {
      const other = parent.children[i];
      if (other === menu || other.tagName !== "DETAILS") continue;
      other.open = false;
      other.querySelectorAll("details").forEach((nested) => {
        nested.open = false;
      });
    }
  }

  function watchMenu(menu) {
    // Close the other menus on the summary click. That click is what opens this
    // one, and the open flag may already have flipped by the time the listener runs.
    menu.querySelector(":scope > summary").addEventListener("click", () => {
      closeSiblingMenus(menu);
    });
  }

  function renderItems(items, parent, topDropdown) {
    items.forEach((item) => {
      if (Array.isArray(item.items)) {
        const nested = document.createElement("details");
        nested.className = "menu";
        const summary = document.createElement("summary");
        summary.textContent = item.text;
        const nestedItems = document.createElement("div");
        nestedItems.className = "menu-items";
        renderItems(item.items, nestedItems, topDropdown);
        nested.append(summary, nestedItems);
        watchMenu(nested);
        parent.append(nested);
        return;
      }
      const button = document.createElement("button");
      button.type = "button";
      button.textContent = item.text;
      if (item.group && dom) {
        button.setAttribute("role", "menuitemradio");
        button.setAttribute("aria-checked", "false");
        dom.registerMenuItem(item.group, item.text, button);
      } else if (dom && dom.registerMenuCommand) {
        dom.registerMenuCommand(item.text, button);
      }
      button.addEventListener("click", () => {
        writeStatus(status, item.message);
        if (item.group && dom) dom.setMenuChoice(item.group, item.text);
        if (item.action && actionRuntime) actionRuntime.invokeAction(item.action);
        topDropdown.open = false;
      });
      parent.append(button);
    });
  }

  menus.forEach((menu) => {
    const dropdown = document.createElement("details");
    dropdown.className = "menu";
    const summary = document.createElement("summary");
    summary.textContent = menu.label;
    const items = document.createElement("div");
    items.className = "menu-items";
    renderItems(menu.items, items, dropdown);
    dropdown.append(summary, items);
    watchMenu(dropdown);
    menuBar.append(dropdown);
  });
}
