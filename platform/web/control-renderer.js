import { effectiveColors } from "./colors.js";
import { resolveControlVisibility, resolveLayoutType } from "./ui-config.js";

function labeledControl(label, control) {
  const wrapper = document.createElement("label");
  wrapper.className = "field";
  const caption = document.createElement("span");
  caption.textContent = label;
  wrapper.append(caption, control);
  return wrapper;
}

function editIcon() {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("aria-hidden", "true");
  svg.setAttribute("focusable", "false");
  const body = document.createElementNS(svg.namespaceURI, "path");
  body.setAttribute("d", "M4 16.2V20h3.8L18.2 9.6 14.4 5.8 4 16.2z");
  body.setAttribute("fill", "none");
  body.setAttribute("stroke", "currentColor");
  body.setAttribute("stroke-width", "2");
  body.setAttribute("stroke-linejoin", "round");
  svg.append(body);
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
  if (!isRoot && element.dataset.allwhitherControl === "true") {
    return;
  }
  if (background) {
    element.style.backgroundColor = background;
  }
  if (foreground) {
    element.style.color = foreground;
    element.style.caretColor = foreground;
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
    element.style.flex = "none";
  }
  if (control.maxWidth !== undefined) {
    element.style.maxWidth = `${control.maxWidth}px`;
  }
  if (control.height !== undefined && control.type !== "scrollPanel") {
    element.style.height = dimensionCss(control.height);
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
  element.dataset.allwhitherControl = "true";
  dom.register(controlId, element);
  if (control.media !== undefined) {
    trackResponsiveVisibility(element, control.media);
  }
  const colors = effectiveColors(control, theme);
  if (colors.background || colors.foreground) {
    if (colors.foreground) {
      element.style.setProperty("--allwhither-placeholder", colors.foreground);
      element.classList.add("allwhither-colored");
    }
    paintColors(element, colors.background, colors.foreground, true);
  }
  for (const [eventType, action] of Object.entries(control.actions ?? {})) {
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
  const selectors = {
    button: { click: "button" },
    comboBox: { change: "select" },
    textField: { input: "input", enter: "input" },
    textArea: { input: "textarea" },
    checkbox: { change: "input[type=checkbox]" },
    radioGroup: { change: "input[type=radio]" },
    slider: { input: "input[type=range]" },
    list: { change: "select" },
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

function writeStatus(status, text) {
  if (status) status.textContent = text;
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
      if (control.icon === "edit") {
        button.className = "icon-button";
        button.append(editIcon());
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
        writeStatus(status, `${control.label}: ${select.value}`);
      });
      return labeledControl(control.label, select);
    }
    case "textField": {
      const input = document.createElement("input");
      input.type = control.password ? "password" : "text";
      input.value = control.value;
      input.placeholder = control.placeholder ?? "";
      if (control.autocomplete !== undefined) {
        input.autocomplete = control.autocomplete;
      }
      input.addEventListener("input", () => {
        writeStatus(status, input.type === "password"
          ? `${control.label}: hidden`
          : `${control.label}: ${input.value}`);
      });
      return labeledControl(
        control.label,
        control.password ? passwordField(input) : input,
      );
    }
    case "textArea": {
      const input = document.createElement("textarea");
      input.value = control.value;
      input.rows = 4;
      input.addEventListener("input", () => {
        writeStatus(status, `${control.label}: ${input.value}`);
      });
      return labeledControl(control.label, input);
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
      const select = document.createElement("select");
      select.size = Math.max(control.options.length, 2);
      control.options.forEach((option) => {
        const element = document.createElement("option");
        element.textContent = option;
        select.append(element);
      });
      select.selectedIndex = control.selectedIndex;
      select.addEventListener("change", () => {
        writeStatus(status, `${control.label}: ${select.value}`);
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
  for (const child of element.children) {
    if (child.dataset.centerControl !== "true") continue;
    child.style.alignSelf = type === "horizontal" ? "" : "center";
    child.style.marginInlineStart = type === "horizontal" ? "auto" : "";
    child.style.marginInlineEnd = type === "horizontal" ? "auto" : "";
  }
}

function outerHeight(element) {
  const style = getComputedStyle(element);
  return element.offsetHeight +
    (Number.parseFloat(style.marginTop) || 0) +
    (Number.parseFloat(style.marginBottom) || 0);
}

function leftoverSize(element) {
  const windowElement = document.getElementById("window");
  if (!windowElement) return null;
  const windowStyle = getComputedStyle(windowElement);
  let availableHeight = windowElement.clientHeight -
    (Number.parseFloat(windowStyle.paddingTop) || 0) -
    (Number.parseFloat(windowStyle.paddingBottom) || 0);
  let node = element;
  while (node && node !== windowElement) {
    const parent = node.parentElement;
    if (!parent) break;
    const parentStyle = getComputedStyle(parent);
    availableHeight -= (Number.parseFloat(parentStyle.paddingTop) || 0) +
      (Number.parseFloat(parentStyle.paddingBottom) || 0);
    const horizontal = parentStyle.flexDirection === "row" ||
      parentStyle.flexDirection === "row-reverse";
    if (!horizontal) {
      const visible = [...parent.children].filter((child) => !child.hasAttribute("hidden"));
      const gap = Number.parseFloat(parentStyle.rowGap) ||
        Number.parseFloat(parentStyle.gap) || 0;
      for (const child of visible) {
        if (child !== node) availableHeight -= outerHeight(child);
      }
      if (visible.length > 1) availableHeight -= gap * (visible.length - 1);
    }
    node = parent;
  }
  const ownStyle = getComputedStyle(element);
  const parent = element.parentElement;
  const parentWidth = parent ? parent.clientWidth : windowElement.clientWidth;
  const availableWidth = parentWidth -
    (Number.parseFloat(ownStyle.marginLeft) || 0) -
    (Number.parseFloat(ownStyle.marginRight) || 0);
  availableHeight -= (Number.parseFloat(ownStyle.marginTop) || 0) +
    (Number.parseFloat(ownStyle.marginBottom) || 0);
  return {
    width: Math.max(1, Math.floor(availableWidth)),
    height: Math.max(1, Math.floor(availableHeight)),
  };
}

function applyAspectFit() {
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

export function renderMenus(menus, status, menuBar) {
  menus.forEach((menu) => {
    const dropdown = document.createElement("details");
    dropdown.className = "menu";
    const summary = document.createElement("summary");
    summary.textContent = menu.label;
    const items = document.createElement("div");
    items.className = "menu-items";
    menu.items.forEach((item) => {
      const button = document.createElement("button");
      button.type = "button";
      button.textContent = item.text;
      button.addEventListener("click", () => {
        writeStatus(status, item.message);
        dropdown.open = false;
      });
      items.append(button);
    });
    dropdown.append(summary, items);
    menuBar.append(dropdown);
  });
}
