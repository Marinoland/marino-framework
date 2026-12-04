import { loadConfiguration, validateUi } from "./ui-config.js";
import { chromeColors } from "./colors.js";
import { renderControl, renderMenus, trackResponsiveLayout, updateResponsiveLayouts, watchAspectFit } from "./control-renderer.js";
import { ActionRuntime } from "./action-runtime.js";
import { ResourceStore } from "./resource-codec.js";
import { UiDom } from "./ui-dom.js";

async function startApplication() {
  const response = await fetch(new URL("payload.json", document.baseURI));
  if (!response.ok) {
    throw new Error(`Could not load the web payload: ${response.status}`);
  }
  const payload = await response.json();
  if (typeof payload.entry !== "string" || payload.entry === "" ||
      payload.files === null || typeof payload.files !== "object") {
    throw new Error("The web payload is missing its Allwhither files.");
  }
  const resources = new ResourceStore(payload.files);
  const application = loadConfiguration(resources, payload.entry);
  const ui = validateUi(application.ui);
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
  await actionRuntime.prepare();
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
    windowElement.style.setProperty("--allwhither-chrome-bg", chrome.background);
  }
  if (chrome.foreground) {
    windowElement.style.color = chrome.foreground;
    if (status) status.style.color = chrome.foreground;
    windowElement.style.setProperty("--allwhither-chrome-fg", chrome.foreground);
  }
  if (chrome.background || chrome.foreground) {
    windowElement.classList.add("themed-chrome");
  }
  const fullscreenCenter = ui.window.fullscreen === true &&
    ui.window.layout.type === "center";
  windowElement.classList.toggle("fullscreen", ui.window.fullscreen === true);

  document.getElementById("menus").hidden = fullscreenCenter || ui.menus.length === 0;
  if (status) status.hidden = fullscreenCenter;
  renderMenus(ui.menus, status, document.getElementById("menus"));
  trackResponsiveLayout(controls, ui.window.layout);
  ui.window.layout.children.forEach((controlId) => {
    controls.append(renderControl(
      controlId, ui.controls, status, actionRuntime, dom, theme,
    ));
  });
  actionRuntime.notifyReady();
  window.addEventListener("keydown", (event) => {
    const target = event.target;
    if (target instanceof HTMLElement) {
      const tag = target.tagName;
      if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" ||
          target.isContentEditable) {
        return;
      }
    }
    if (event.ctrlKey || event.altKey || event.metaKey) return;
    const key = keyboardName(event);
    if (key === null) return;
    if (actionRuntime.deliverKey(key)) event.preventDefault();
  });
  window.addEventListener("resize", updateResponsiveLayouts);
  watchAspectFit(windowElement);
  showSplash(application, ui, resources);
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
