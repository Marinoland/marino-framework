import { workspaceEditor, workspaceTransport } from "./workspace-hooks.js";

const PREFIX = "/__marino/workspace";
const IMPORT_ACCEPT = ".png,.jpg,.jpeg,.gif,.wav,.js,.json,.mfproj,.ui,.scene,.component";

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

workspaceEditor.build = function build(project, platform, onOutput) {
  return workspaceTransport.streamCall(`${PREFIX}/build`, {
    project,
    platform: platform == null ? "" : String(platform)
  }, onOutput);
};

workspaceEditor.run = function run(project, platform, onOutput) {
  return workspaceTransport.streamCall(`${PREFIX}/run`, {
    project,
    platform: platform == null ? "" : String(platform)
  }, onOutput);
};

workspaceEditor.stop = function stop(project, platform, onOutput) {
  return workspaceTransport.streamCall(`${PREFIX}/stop`, {
    project,
    platform: platform == null ? "" : String(platform)
  }, onOutput);
};

workspaceEditor.preview = function preview(project, uiPath, onOutput) {
  return workspaceTransport.streamCall(`${PREFIX}/preview`, {
    project,
    path: uiPath == null ? "" : String(uiPath)
  }, onOutput);
};

workspaceEditor.importFile = function importFile(project, directory) {
  return pickImport().then((picked) => {
    if (!picked || picked.canceled) return { ok: false, canceled: true };
    if (picked.error) throw workspaceTransport.workspaceError(picked.error);
    return workspaceTransport.call("POST", `${PREFIX}/import`, {
      project,
      directory: directory == null ? "" : String(directory),
      name: picked.name,
      data: picked.data
    });
  });
};
