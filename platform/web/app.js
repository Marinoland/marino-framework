import { plainKeysActive } from "./host-model.js";
import { loadConfiguration, validateUi } from "./ui-config.js";
import { chromeColors } from "./colors.js";
import { renderControl, renderMenus, trackResponsiveLayout, updateResponsiveLayouts, watchAspectFit } from "./control-renderer.js";
import { ActionRuntime } from "./action-runtime.js";
import { ResourceStore } from "./resource-codec.js";
import { UiDom } from "./ui-dom.js";
import { formatGeometry, parseGeometry, placeWindow } from "./window-geometry.js";

async function startApplication() {
  const response = await fetch(new URL("payload.json", document.baseURI));
  if (!response.ok) {
    throw new Error(`Could not load the web payload: ${response.status}`);
  }
  const payload = await response.json();
  if (typeof payload.entry !== "string" || payload.entry === "" ||
      payload.files === null || typeof payload.files !== "object") {
    throw new Error("The web payload is missing its Marino Framework files.");
  }
  const resources = new ResourceStore(payload.files);
  const application = loadConfiguration(resources, payload.entry);
  const ui = validateUi(application.ui);
  attachBrowserWindow(payload.entry, ui.window);
  const showStatus = ui.window.status !== false;
  const statusElement = document.getElementById("status");
  if (!showStatus) statusElement.remove();
  const status = showStatus ? statusElement : null;
  const dom = new UiDom(ui.controls, status);
  const actionRuntime = new ActionRuntime(
    ui.controls,
    dom,
    resources,
    application.scripts ?? [],
  );
  actionRuntime.useAds(application.ads);
  await actionRuntime.prepare(ui.menus);
  const theme = ui.theme ?? {};
  const controls = document.getElementById("controls");
  dom.setMount(controls, (controlId) => renderControl(
    controlId, ui.controls, status, actionRuntime, dom, theme,
  ));

  document.title = ui.window.title;
  const windowElement = document.getElementById("window");
  const chrome = chromeColors(ui.window);
  if (chrome.background) {
    windowElement.style.backgroundColor = chrome.background;
    document.body.style.backgroundColor = chrome.background;
    windowElement.style.setProperty("--marino-chrome-bg", chrome.background);
    document.documentElement.style.setProperty("--marino-chrome-bg", chrome.background);
  }
  if (chrome.foreground) {
    windowElement.style.color = chrome.foreground;
    if (status) status.style.color = chrome.foreground;
    windowElement.style.setProperty("--marino-chrome-fg", chrome.foreground);
    document.documentElement.style.setProperty("--marino-chrome-fg", chrome.foreground);
  }
  if (chrome.background || chrome.foreground) {
    windowElement.classList.add("themed-chrome");
  }
  const fullscreenCenter = ui.window.fullscreen === true &&
    ui.window.layout.type === "center";
  windowElement.classList.toggle("fullscreen", ui.window.fullscreen === true);
  lockOrientation(ui.window.orientation);

  document.getElementById("menus").hidden = fullscreenCenter || ui.menus.length === 0;
  if (status) status.hidden = fullscreenCenter;
  renderMenus(ui.menus, status, document.getElementById("menus"), actionRuntime, dom);
  trackResponsiveLayout(controls, ui.window.layout);
  ui.window.layout.children.forEach((controlId) => {
    controls.append(renderControl(
      controlId, ui.controls, status, actionRuntime, dom, theme,
    ));
  });
  actionRuntime.notifyReady();
  window.addEventListener("keydown", (event) => {
    const ctrl = event.ctrlKey && !event.altKey && !event.metaKey;
    const alt = event.altKey && !event.ctrlKey && !event.metaKey;
    if (!ctrl && !alt) {
      const target = event.target;
      if (target instanceof HTMLElement) {
        const tag = target.tagName;
        if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" ||
            target.isContentEditable) {
          if (!event.ctrlKey && !event.altKey && !event.metaKey &&
              plainKeysActive(dom.viKeys, dom.hasPlainKeys(dom.focused()))) {
            const editor = editorKeyName(event);
            if (editor !== null && actionRuntime.deliverKey(editor)) {
              event.preventDefault();
              event.stopPropagation();
            }
          }
          return;
        }
      }
      if (event.ctrlKey || event.altKey || event.metaKey) return;
    }
    const key = keyboardName(event);
    if (key === null) return;
    let name = key;
    if (ctrl) name = event.shiftKey ? `ctrl+shift+${key}` : `ctrl+${key}`;
    else if (alt) name = event.shiftKey ? `alt+shift+${key}` : `alt+${key}`;
    if (actionRuntime.deliverKey(name)) event.preventDefault();
  }, true);
  watchHistoryButtons(actionRuntime);
  window.addEventListener("resize", updateResponsiveLayouts);
  watchAspectFit(windowElement);
  showSplash(application, ui, resources);
}

function browserMonitors() {
  const screen = window.screen;
  if (!screen || !screen.width || !screen.height) return [];
  return [{
    x: Number.isFinite(screen.availLeft) ? screen.availLeft : 0,
    y: Number.isFinite(screen.availTop) ? screen.availTop : 0,
    width: screen.availWidth || screen.width,
    height: screen.availHeight || screen.height,
  }];
}

function browserMaximized() {
  const screen = window.screen;
  if (!screen || !screen.availWidth || !screen.availHeight) return false;
  const left = Number.isFinite(screen.availLeft) ? screen.availLeft : 0;
  const top = Number.isFinite(screen.availTop) ? screen.availTop : 0;
  const near = (actual, expected) => Math.abs(actual - expected) <= 16;
  return near(window.screenX, left) && near(window.screenY, top) &&
    near(window.outerWidth, screen.availWidth) &&
    near(window.outerHeight, screen.availHeight);
}

function attachBrowserWindow(entry, uiWindow) {
  if (!uiWindow || uiWindow.fullscreen === true) return;
  const key = `marino.window-geometry:${entry}`;
  let saved = null;
  try {
    saved = parseGeometry(localStorage.getItem(key));
  } catch (error) {
    saved = null;
  }
  const monitors = browserMonitors();
  const placement = saved
    ? placeWindow(
      saved.x, saved.y, saved.width, saved.height, saved.maximized,
      monitors, uiWindow.width, uiWindow.height,
    )
    : null;
  let normalWidth = placement ? placement.width : uiWindow.width;
  let normalHeight = placement ? placement.height : uiWindow.height;
  let normalX = placement && placement.hasPosition ? placement.x : -1;
  let normalY = placement && placement.hasPosition ? placement.y : -1;
  let positioned = Boolean(placement && placement.hasPosition);
  let applying = true;
  if (placement) {
    try {
      if (placement.maximized) {
        const screen = window.screen;
        const left = screen && Number.isFinite(screen.availLeft) ? screen.availLeft : 0;
        const top = screen && Number.isFinite(screen.availTop) ? screen.availTop : 0;
        const width = screen && screen.availWidth ? screen.availWidth : placement.width;
        const height = screen && screen.availHeight ? screen.availHeight : placement.height;
        window.moveTo(left, top);
        window.resizeTo(width, height);
      } else {
        window.resizeTo(placement.width, placement.height);
        if (placement.hasPosition) window.moveTo(placement.x, placement.y);
      }
    } catch (error) {
      // A normal browser tab ignores move and resize and stays where it was opened.
    }
  }
  const write = () => {
    if (applying) return;
    const maximized = browserMaximized();
    if (!maximized && window.outerWidth >= 200 && window.outerHeight >= 120) {
      normalWidth = window.outerWidth;
      normalHeight = window.outerHeight;
      if (Number.isFinite(window.screenX) && Number.isFinite(window.screenY)) {
        normalX = window.screenX;
        normalY = window.screenY;
        positioned = true;
      }
    }
    if (normalWidth < 200 || normalHeight < 120) return;
    try {
      localStorage.setItem(key, formatGeometry(
        positioned ? normalX : -1,
        positioned ? normalY : -1,
        normalWidth,
        normalHeight,
        maximized,
      ));
    } catch (error) {
      // Private browsing can reject localStorage.
    }
  };
  let timer = 0;
  const schedule = () => {
    if (applying) return;
    window.clearTimeout(timer);
    timer = window.setTimeout(write, 400);
  };
  window.setTimeout(() => {
    applying = false;
    write();
  }, 750);
  window.addEventListener("resize", schedule);
  window.addEventListener("pagehide", write);
  window.addEventListener("beforeunload", write);
}

function lockOrientation(orientation) {
  if (orientation !== "landscape" && orientation !== "portrait") return;
  const orientationApi = window.screen && window.screen.orientation;
  if (!orientationApi || typeof orientationApi.lock !== "function") return;
  try {
    const pending = orientationApi.lock(orientation);
    if (pending && typeof pending.catch === "function") pending.catch(() => {});
  } catch (error) {
    // The browser refuses the lock outside fullscreen or a user gesture.
  }
}

function watchHistoryButtons(actionRuntime) {
  let consume = false;
  const onMouse = (event) => {
    const back = event.button === 3;
    const forward = event.button === 4;
    if (!back && !forward) return;
    if (event.type === "mousedown") {
      consume = actionRuntime.deliverKey(back ? "MouseBack" : "MouseForward");
    }
    if (consume) event.preventDefault();
  };
  window.addEventListener("mousedown", onMouse, true);
  window.addEventListener("mouseup", onMouse, true);
  window.addEventListener("auxclick", onMouse, true);
}

function editorKeyName(event) {
  if (event.isComposing || event.key === "Dead" || event.key === "Process" ||
      event.key === "Unidentified") {
    return null;
  }
  if (event.key === "Escape" || event.key === "Backspace" || event.key === "Delete" ||
      event.key === "Enter" || event.key === "Tab" ||
      event.key === "ArrowLeft" || event.key === "ArrowRight" ||
      event.key === "ArrowUp" || event.key === "ArrowDown") {
    return event.key;
  }
  if (typeof event.key === "string" && event.key.length === 1) return event.key;
  return null;
}

function keyboardName(event) {
  if (/^Numpad[0-9]$/.test(event.code)) return event.code.slice(6);
  if (/^Digit[0-9]$/.test(event.code)) return event.code.slice(5);
  if (/^Key[A-Z]$/.test(event.code)) return event.code.slice(3).toLowerCase();
  if (event.key === "ArrowLeft" || event.key === "ArrowRight" ||
      event.key === "ArrowUp" || event.key === "ArrowDown" ||
      event.key === "Backspace" || event.key === "Delete" ||
      event.key === "Escape") {
    return event.key;
  }
  return null;
}

function splashMime(path) {
  const extension = path.split(".").pop().toLowerCase();
  if (extension === "png") return "image/png";
  if (extension === "gif") return "image/gif";
  return "image/jpeg";
}

function showSplash(application, ui, resources) {
  const splash = ui.splash;
  if (splash === undefined) return;
  const bytes = resources.readBytes(splash.image);
  const url = URL.createObjectURL(new Blob([bytes], { type: splashMime(splash.image) }));
  const overlay = document.createElement("div");
  overlay.className = "splash";
  overlay.style.backgroundColor = splash.backgroundColor ||
    ui.window.backgroundColor ||
    "#000000";
  const image = document.createElement("img");
  const applicationName = application.application?.name;
  image.alt = typeof applicationName === "string" && applicationName.trim() !== ""
    ? applicationName.trim()
    : "Splash";
  image.src = url;
  overlay.append(image);
  const windowElement = document.getElementById("window");
  const covered = [
    document.getElementById("controls"),
    document.getElementById("menus"),
    document.getElementById("status"),
  ].filter(Boolean);
  covered.forEach((element) => {
    element.inert = true;
  });
  windowElement.append(overlay);
  window.setTimeout(() => {
    overlay.remove();
    URL.revokeObjectURL(url);
    covered.forEach((element) => {
      element.inert = false;
    });
  }, splash.duration);
}

startApplication().catch((error) => {
  console.error(error);
  document.body.textContent = error.message;
});
