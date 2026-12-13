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

function menuActionReferences(menus) {
  const actions = [];
  const walk = (items) => {
    for (const item of items ?? []) {
      if (Array.isArray(item.items)) walk(item.items);
      else if (item.action) actions.push(item.action);
    }
  };
  for (const menu of menus ?? []) walk(menu.items);
  return actions;
}

function compileAction(source, file) {
  try {
    return new Function("event", source);
  } catch (error) {
    const message = error && error.message ? error.message : String(error);
    throw new Error(
      `Action script in ${file} is not valid JavaScript: ${message}`,
    );
  }
}

export class ActionRuntime {
  constructor(controls, dom, resources, scripts = []) {
    this.controls = controls;
    this.dom = dom;
    this.api = new NativeApi(resources);
    this.resources = resources;
    this.scripts = scripts;
    this.loadedFiles = new Set();
    this.compiledActions = new Map();
    publishHostObject("dom", this.dom);
    publishHostObject("api", this.api);
  }

  useAds(ads) {
    if (this.api.ads) this.api.ads.configure(ads);
  }

  async prepare(menus = []) {
    for (const file of this.scripts) {
      this.loadFile(file, false);
    }
    for (const action of actionReferences(this.controls)) {
      this.loadFile(action.file, true);
      this.actionHandler(action);
    }
    for (const action of menuActionReferences(menus)) {
      this.loadFile(action.file, true);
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

  invoke(controlId, eventType) {
    if (this.dom.updating) return;
    const action = this.controls[controlId].actions?.[eventType];
    if (!action) return;
    const handler = this.actionHandler(action);
    this.dom.beginAction();
    try {
      handler({
        type: eventType,
        targetId: controlId,
        text: this.dom.getText(controlId),
        value: this.dom.getValue(controlId),
        checked: this.controls[controlId].type === "checkbox"
          ? this.dom.getChecked(controlId)
          : null,
      });
      if (eventType === "click") this.dom.finishClick(controlId);
      else this.dom.endAction();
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
    const key = `${action.file}\n${action.function}`;
    let handler = this.compiledActions.get(key);
    if (handler === undefined) {
      handler = compileAction(action.function, action.file);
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
