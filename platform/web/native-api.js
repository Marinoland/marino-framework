import { HttpClient } from "./http-client.js";
import { FileApi } from "./file-api.js";
import { CryptoApi } from "./crypto-api.js";
import { OauthBrowser } from "./oauth-browser.js";
import { SoundApi } from "./sound-api.js";

let messageBoxSerial = 0;
let busyDialog = null;

function setBusyMessage(message) {
  const text = message == null ? "" : String(message);
  if (text === "") {
    if (busyDialog !== null) {
      busyDialog.close();
      busyDialog.remove();
      busyDialog = null;
    }
    return;
  }
  if (busyDialog === null) {
    const dialog = document.createElement("dialog");
    dialog.className = "server-busy";
    const body = document.createElement("p");
    body.className = "server-busy-message";
    dialog.append(body);
    dialog.addEventListener("cancel", (event) => event.preventDefault());
    document.body.append(dialog);
    dialog.showModal();
    busyDialog = dialog;
  }
  const body = busyDialog.querySelector(".server-busy-message");
  if (body) body.textContent = text;
}

function confirmChoice(title, message, confirmLabel, cancelLabel) {
  return new Promise((resolve) => {
    const serial = ++messageBoxSerial;
    const dialog = document.createElement("dialog");
    dialog.className = "message-box";
    const heading = document.createElement("h2");
    heading.className = "message-box-title";
    heading.id = `confirm-title-${serial}`;
    heading.textContent = title;
    const body = document.createElement("p");
    body.className = "message-box-body";
    body.id = `confirm-body-${serial}`;
    body.textContent = message;
    const actions = document.createElement("div");
    actions.className = "message-box-actions";
    const cancel = document.createElement("button");
    cancel.type = "button";
    cancel.className = "message-box-cancel";
    cancel.textContent = cancelLabel;
    const confirm = document.createElement("button");
    confirm.type = "button";
    confirm.className = "message-box-confirm";
    confirm.textContent = confirmLabel;
    let settled = false;
    const finish = (accepted) => {
      if (settled) return;
      settled = true;
      resolve(accepted);
      if (dialog.open) dialog.close();
    };
    confirm.addEventListener("click", () => finish(true));
    cancel.addEventListener("click", () => finish(false));
    dialog.addEventListener("cancel", (event) => {
      event.preventDefault();
      finish(false);
    });
    dialog.addEventListener("close", () => {
      finish(false);
      dialog.remove();
    });
    dialog.setAttribute("aria-labelledby", heading.id);
    dialog.setAttribute("aria-describedby", body.id);
    actions.append(cancel, confirm);
    dialog.append(heading, body, actions);
    document.body.append(dialog);
    dialog.showModal();
    cancel.focus();
  });
}

function messageBoxText(value) {
  if (value === undefined || value === null) {
    return "";
  }
  return String(value);
}

function showMessageBox(title, message) {
  const serial = ++messageBoxSerial;
  const dialog = document.createElement("dialog");
  dialog.className = "message-box";
  const heading = document.createElement("h2");
  heading.className = "message-box-title";
  heading.id = `message-box-title-${serial}`;
  heading.textContent = title;
  const body = document.createElement("p");
  body.className = "message-box-body";
  body.id = `message-box-body-${serial}`;
  body.textContent = message;
  const ok = document.createElement("button");
  ok.type = "button";
  ok.className = "message-box-ok";
  ok.textContent = "OK";
  dialog.setAttribute("aria-labelledby", heading.id);
  dialog.setAttribute("aria-describedby", body.id);
  dialog.append(heading, body, ok);
  ok.addEventListener("click", () => dialog.close());
  dialog.addEventListener("close", () => dialog.remove());
  document.body.append(dialog);
  dialog.showModal();
  ok.focus();
}

export class NativeApi {
  constructor() {
    this.readyHandlers = [];
    this.keyHandlers = [];
    this.readyNotified = false;
    const cryptoInstance = new CryptoApi();
    Object.defineProperty(this, "http", {
      value: new HttpClient(),
      writable: false,
      enumerable: true,
    });
    Object.defineProperty(this, "file", {
      value: new FileApi(),
      writable: false,
      enumerable: true,
    });
    Object.defineProperty(this, "crypto", {
      value: cryptoInstance,
      writable: false,
      enumerable: true,
    });
    Object.defineProperty(this, "oauth", {
      value: new OauthBrowser(),
      writable: false,
      enumerable: true,
    });
    Object.defineProperty(this, "sound", {
      value: new SoundApi(),
      writable: false,
      enumerable: true,
    });
    this.encrypt = (plaintext, password) => cryptoInstance.encrypt(plaintext, password);
    this.decrypt = (ciphertext, password) => cryptoInstance.decrypt(ciphertext, password);
  }

  platform() {
    return "web";
  }

  onKey(handler) {
    if (typeof handler !== "function") {
      throw new Error("onKey requires a function.");
    }
    this.keyHandlers.push(handler);
  }

  onReady(handler) {
    if (typeof handler !== "function") {
      throw new Error("onReady requires a function.");
    }
    if (this.readyNotified) {
      handler();
      return;
    }
    this.readyHandlers.push(handler);
  }

  notifyReady() {
    if (this.readyNotified) return;
    this.readyNotified = true;
    const handlers = this.readyHandlers.splice(0, this.readyHandlers.length);
    const errors = [];
    for (const handler of handlers) {
      try {
        handler();
      } catch (error) {
        errors.push(error && error.message ? error.message : String(error));
      }
    }
    if (errors.length) {
      throw new Error(errors.join("\n"));
    }
  }

  setBusy(message) {
    setBusyMessage(message);
  }

  messageBox(title, message) {
    if (message === undefined) {
      showMessageBox("Message", messageBoxText(title));
      return;
    }
    const caption = messageBoxText(title);
    showMessageBox(caption === "" ? "Message" : caption, messageBoxText(message));
  }

  confirm(title, message, confirmLabel, cancelLabel) {
    const hasMessage = arguments.length > 1 && message !== undefined;
    const caption = hasMessage ? messageBoxText(title) : "Confirm";
    const body = hasMessage ? messageBoxText(message) : messageBoxText(title);
    const accept = messageBoxText(confirmLabel) || "OK";
    const decline = messageBoxText(cancelLabel) || "Cancel";
    return confirmChoice(caption === "" ? "Confirm" : caption, body, accept, decline);
  }
}
