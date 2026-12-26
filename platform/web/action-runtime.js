import { NativeApi } from "./native-api.js";
import { normalizeResourcePath } from "./resource-codec.js";

function publishHostObject(name, value) {
  Object.defineProperty(globalThis, name, {
    value,
    writable: false,
    enumerable: true,
    configurable: true,
  });
}

function actionReferences(controls) {
  return Object.values(controls).flatMap((control) =>
    Object.values(control.actions ?? {}),
  );
}

function collectItemActions(items, actions) {
  for (const item of items ?? []) {
    if (Array.isArray(item.items)) collectItemActions(item.items, actions);
    else if (item.action) actions.push(item.action);
  }
}

function menuActionReferences(menus) {
  const actions = [];
  for (const menu of menus ?? []) collectItemActions(menu.items, actions);
  return actions;
}

function contextMenuReferences(controls) {
  const actions = [];
  for (const control of Object.values(controls)) {
    collectItemActions(control.contextMenu, actions);
  }
  return actions;
}

function compileAction(source) {
  try {
    return new Function("event", source);
  } catch (error) {
    const message = error && error.message ? error.message : String(error);
    throw new Error(
      `Action script is not valid JavaScript: ${message}`,
    );
  }
}

function isExcludedScriptPath(file) {
  const parts = String(file).replaceAll("\\", "/").replace(/^\/+/, "").split("/");
  for (let index = 0; index < parts.length - 1; index += 1) {
    const segment = parts[index].toLowerCase();
    if (segment === "build" || segment === "tests" || segment === "test") return true;
  }
  const name = parts[parts.length - 1].toLowerCase();
  return name.endsWith(".test.js") || name.endsWith(".spec.js");
}

export class ActionRuntime {
  constructor(controls, dom, resources) {
    this.controls = controls;
    this.dom = dom;
    this.api = new NativeApi(resources);
    this.resources = resources;
    this.loadedFiles = new Set();
    this.compiledActions = new Map();
    publishHostObject("dom", this.dom);
    publishHostObject("api", this.api);
  }

  useAds(ads) {
    if (this.api.ads) this.api.ads.configure(ads);
  }

  async prepare(menus = []) {
    if (typeof this.resources?.listPaths === "function") {
      for (const file of this.resources.listPaths()) {
        if (file.toLowerCase().endsWith(".js") && !isExcludedScriptPath(file)) {
          this.loadFile(file, false);
        }
      }
    }
    for (const action of actionReferences(this.controls)) {
      this.actionHandler(action);
    }
    for (const action of menuActionReferences(menus)) {
      this.actionHandler(action);
    }
    for (const action of contextMenuReferences(this.controls)) {
      this.actionHandler(action);
    }
  }

  notifyReady() {
    try {
      this.api.notifyReady();
    } catch (error) {
      const message = `JavaScript startup failed: ${error.message}`;
      if (this.dom.hasStatus) {
        this.dom.setStatus(message);
      } else {
        this.api.messageBox("Script", message);
      }
    }
  }

  invokeAction(action) {
    if (!action || this.dom.updating) return;
    const handler = this.actionHandler(action);
    this.dom.beginAction();
    try {
      handler({
        type: "menu",
        targetId: "",
        text: "",
        value: null,
        checked: null,
        from: -1,
        index: -1,
        place: "",
      });
      this.dom.endAction();
    } catch (error) {
      this.dom.endAction();
      const message = `JavaScript action failed: ${error.message}`;
      if (this.dom.hasStatus) {
        this.dom.setStatus(message);
      } else {
        this.api.messageBox("Script", message);
      }
      console.error(error);
    }
  }

  invoke(controlId, eventType, detail) {
    if (this.dom.updating) return false;
    const action = this.controls[controlId].actions?.[eventType];
    if (!action) return false;
    const handler = this.actionHandler(action);
    this.dom.beginAction();
    try {
      const result = handler({
        type: eventType,
        targetId: controlId,
        text: this.dom.getText(controlId),
        value: this.dom.getValue(controlId),
        checked: this.controls[controlId].type === "checkbox"
          ? this.dom.getChecked(controlId)
          : null,
        from: detail && Number.isInteger(detail.from) ? detail.from : -1,
        index: detail && Number.isInteger(detail.index) ? detail.index : -1,
        place: detail && typeof detail.place === "string" ? detail.place : "",
      });
      if (eventType === "click") this.dom.finishClick(controlId);
      else this.dom.endAction();
      return result === true;
    } catch (error) {
      this.dom.endAction();
      const message = `JavaScript action failed: ${error.message}`;
      if (this.dom.hasStatus) {
        this.dom.setStatus(message);
      } else {
        this.api.messageBox("Script", message);
      }
      console.error(error);
      return false;
    }
  }

  deliverKey(key) {
    if (this.api.keyHandlers.length === 0) return false;
    let consumed = false;
    for (const handler of this.api.keyHandlers) {
      try {
        if (handler({ type: "key", key }) === true) consumed = true;
      } catch (error) {
        const message = `JavaScript action failed: ${error.message}`;
        if (this.dom.hasStatus) this.dom.setStatus(message);
        else this.api.messageBox("Script", message);
        console.error(error);
      }
    }
    return consumed;
  }

  actionHandler(action) {
    const key = action.function;
    let handler = this.compiledActions.get(key);
    if (handler === undefined) {
      handler = compileAction(action.function);
      this.compiledActions.set(key, handler);
    }
    return handler;
  }

  loadFile(file, action = true) {
    const normalized = normalizeResourcePath(file);
    if (!normalized.toLowerCase().endsWith(".js")) {
      throw new Error(
        action
          ? "Action files must be relative .js paths without parent segments."
          : "Script files must be relative .js paths without parent segments.",
      );
    }
    if (this.loadedFiles.has(normalized)) return;
    const source = this.resources.readText(normalized);
    const script = document.createElement("script");
    script.textContent = source;
    document.head.append(script);
    this.loadedFiles.add(normalized);
  }
}
