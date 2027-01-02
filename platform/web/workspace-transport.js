import { workspaceTransport } from "./workspace-hooks.js";

const PREFIX = "/__marino/workspace";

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

workspaceTransport.call = call;
workspaceTransport.streamCall = streamCall;
workspaceTransport.query = query;
workspaceTransport.workspaceError = workspaceError;
workspaceTransport.prefix = PREFIX;
