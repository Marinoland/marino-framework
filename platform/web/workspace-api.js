import { listHidden } from "./host-model.js";

const PREFIX = "/__marino/workspace";
const IMPORT_ACCEPT = ".png,.jpg,.jpeg,.gif,.wav,.js,.json,.mfproj,.ui,.scene,.component";

function workspaceError(message) {
  return new Error(message || "Workspace is unavailable.");
}

async function call(method, route, body) {
  let response;
  try {
    response = await fetch(route, {
      method,
      headers: body === undefined ? undefined : { "Content-Type": "application/json" },
      body: body === undefined ? undefined : JSON.stringify(body),
      cache: "no-store"
    });
  } catch {
    throw workspaceError("Workspace is unavailable.");
  }

  let payload = null;
  try {
    payload = await response.json();
  } catch {
    payload = null;
  }
  if (!response.ok) {
    const message = payload && typeof payload.error === "string"
      ? payload.error
      : "Workspace is unavailable.";
    throw workspaceError(message);
  }
  return payload;
}

async function streamCall(route, body, onOutput) {
  let response;
  try {
    response = await fetch(route, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
      cache: "no-store"
    });
  } catch {
    throw workspaceError("Workspace is unavailable.");
  }

  const type = response.headers.get("content-type") || "";
  if (type.indexOf("application/x-ndjson") === -1 || !response.body) {
    let payload = null;
    try {
      payload = await response.json();
    } catch {
      payload = null;
    }
    if (!response.ok) {
      const message = payload && typeof payload.error === "string"
        ? payload.error
        : "Workspace is unavailable.";
      throw workspaceError(message);
    }
    return payload;
  }

  const reader = response.body.getReader();
  const decoder = new TextDecoder();
  let pending = "";
  let result = null;
  let failed = null;
  while (true) {
    const step = await reader.read();
    if (step.done) break;
    pending += decoder.decode(step.value, { stream: true });
    let newline = pending.indexOf("\n");
    while (newline >= 0) {
      const line = pending.slice(0, newline).replace(/\r$/, "");
      pending = pending.slice(newline + 1);
      newline = pending.indexOf("\n");
      if (line.trim() === "") continue;
      let message;
      try {
        message = JSON.parse(line);
      } catch {
        continue;
      }
      if (message.type === "chunk") {
        if (typeof onOutput === "function") {
          try {
            onOutput(message.text == null ? "" : String(message.text));
          } catch {
            // The page listener must not hide the command result.
          }
        }
      } else if (message.type === "result") {
        result = {
          ok: message.ok === true,
          project: message.project,
          platform: message.platform,
          output: typeof message.output === "string" ? message.output : ""
        };
      } else if (message.type === "error") {
        failed = workspaceError(
          typeof message.message === "string" ? message.message : "Workspace is unavailable."
        );
      }
    }
  }
  if (failed) throw failed;
  if (!result) throw workspaceError("Workspace is unavailable.");
  return result;
}

function query(params) {
  const search = new URLSearchParams();
  Object.keys(params).forEach((key) => {
    const value = params[key];
    search.set(key, value == null ? "" : String(value));
  });
  return search.toString();
}

function toBase64(bytes) {
  let binary = "";
  const chunk = 0x8000;
  for (let index = 0; index < bytes.length; index += chunk) {
    const slice = bytes.subarray(index, index + chunk);
    binary += String.fromCharCode.apply(null, slice);
  }
  return btoa(binary);
}

function pickImport() {
  return new Promise((resolve) => {
    const input = document.createElement("input");
    input.type = "file";
    input.accept = IMPORT_ACCEPT;
    input.style.display = "none";
    let settled = false;

    function finish(result) {
      if (settled) return;
      settled = true;
      input.remove();
      resolve(result);
    }

    input.addEventListener("change", async () => {
      const file = input.files && input.files[0];
      if (!file) {
        finish({ ok: false, canceled: true });
        return;
      }
      try {
        const bytes = new Uint8Array(await file.arrayBuffer());
        finish({
          ok: true,
          canceled: false,
          name: file.name,
          data: toBase64(bytes)
        });
      } catch {
        finish({ ok: false, canceled: false, error: "Failed to read file." });
      }
    });

    window.addEventListener("focus", () => {
      setTimeout(() => {
        if (!settled && (!input.files || input.files.length === 0)) {
          finish({ ok: false, canceled: true });
        }
      }, 600);
    }, { once: true });

    document.body.appendChild(input);
    input.click();
  });
}

export class WorkspaceApi {
  projects() {
    return call("GET", `${PREFIX}/projects`).then((payload) => payload.projects);
  }

  list(project, path, hidden) {
    let showHidden = false;
    try {
      showHidden = listHidden(hidden);
    } catch (error) {
      return Promise.reject(error);
    }
    const params = { project, path };
    if (showHidden) params.hidden = "1";
    return call("GET", `${PREFIX}/list?${query(params)}`).then((payload) => payload.entries);
  }

  read(project, path) {
    return call("GET", `${PREFIX}/read?${query({ project, path })}`).then((payload) => payload.text);
  }

  readBytes(project, path) {
    return call("GET", `${PREFIX}/read-bytes?${query({ project, path })}`).then((payload) => payload.data);
  }

  write(project, path, text) {
    return call("POST", `${PREFIX}/write`, {
      project,
      path,
      text: text == null ? "" : String(text)
    });
  }

  writeBytes(project, path, data) {
    return call("POST", `${PREFIX}/write-bytes`, {
      project,
      path,
      data: data == null ? "" : String(data)
    });
  }

  remove(project, path) {
    return call("POST", `${PREFIX}/remove`, { project, path });
  }

  mkdir(project, path) {
    return call("POST", `${PREFIX}/mkdir`, { project, path });
  }

  rename(project, from, to) {
    return call("POST", `${PREFIX}/rename`, { project, from, to });
  }

  create(name) {
    return call("POST", `${PREFIX}/create`, { name });
  }

  build(project, platform, onOutput) {
    return streamCall(`${PREFIX}/build`, {
      project,
      platform: platform == null ? "" : String(platform)
    }, onOutput);
  }

  run(project, platform, onOutput) {
    return streamCall(`${PREFIX}/run`, {
      project,
      platform: platform == null ? "" : String(platform)
    }, onOutput);
  }

  stop(project, platform, onOutput) {
    return streamCall(`${PREFIX}/stop`, {
      project,
      platform: platform == null ? "" : String(platform)
    }, onOutput);
  }

  preview(project, uiPath, onOutput) {
    return streamCall(`${PREFIX}/preview`, {
      project,
      path: uiPath == null ? "" : String(uiPath)
    }, onOutput);
  }

  importFile(project, directory) {
    return pickImport().then((picked) => {
      if (!picked || picked.canceled) return { ok: false, canceled: true };
      if (picked.error) throw workspaceError(picked.error);
      return call("POST", `${PREFIX}/import`, {
        project,
        directory: directory == null ? "" : String(directory),
        name: picked.name,
        data: picked.data
      });
    });
  }
}
