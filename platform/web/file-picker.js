import { filePicker } from "./file-hooks.js";

filePicker.open = async function open(api, options = {}) {
  if (typeof window !== "undefined" && typeof window.showOpenFilePicker === "function") {
    try {
      const pickerOptions = {};
      if (Array.isArray(options.filters) && options.filters.length > 0) {
        pickerOptions.types = options.filters.map((filter) => {
          const exts = (filter.extensions || []).map((ext) =>
            ext.startsWith(".") ? ext : `.${ext}`
          );
          return {
            description: filter.name || "Supported files",
            accept: { "*/*": exts },
          };
        });
      }
      const [handle] = await window.showOpenFilePicker(pickerOptions);
      if (!handle) {
        return { ok: false, canceled: true };
      }
      const file = await handle.getFile();
      const content = await file.text();
      const handleId = `web-fh-${api.nextHandleId++}`;
      api.handleStore.set(handleId, handle);
      return {
        ok: true,
        canceled: false,
        name: file.name,
        content,
        path: null,
        handle: handleId,
      };
    } catch (error) {
      if (error.name === "AbortError") {
        return { ok: false, canceled: true };
      }
    }
  }

  return new Promise((resolve) => {
    const input = document.createElement("input");
    input.type = "file";
    input.style.display = "none";
    if (Array.isArray(options.filters) && options.filters.length > 0) {
      const acceptList = options.filters.flatMap((filter) =>
        (filter.extensions || []).map((ext) => (ext.startsWith(".") ? ext : `.${ext}`))
      );
      if (acceptList.length > 0) {
        input.accept = acceptList.join(",");
      }
    }

    input.addEventListener("change", async () => {
      const file = input.files?.[0];
      input.remove();
      if (!file) {
        resolve({ ok: false, canceled: true });
        return;
      }
      try {
        const content = await file.text();
        resolve({
          ok: true,
          canceled: false,
          name: file.name,
          content,
          path: null,
          handle: null,
        });
      } catch {
        resolve({ ok: false, canceled: false, error: "Failed to read file." });
      }
    });

    window.addEventListener(
      "focus",
      () => {
        setTimeout(() => {
          if (!input.files || input.files.length === 0) {
            input.remove();
            resolve({ ok: false, canceled: true });
          }
        }, 600);
      },
      { once: true }
    );

    document.body.appendChild(input);
    input.click();
  });
};

filePicker.save = async function save(api, options = {}) {
  const content = typeof options.content === "string" ? options.content : String(options.content ?? "");
  const handleId = options.handle;

  if (handleId && api.handleStore.has(handleId)) {
    try {
      const handle = api.handleStore.get(handleId);
      const writable = await handle.createWritable();
      await writable.write(content);
      await writable.close();
      return {
        ok: true,
        canceled: false,
        name: handle.name,
        path: null,
        handle: handleId,
      };
    } catch (error) {
      if (error.name === "AbortError") {
        return { ok: false, canceled: true };
      }
    }
  }

  return filePicker.saveAs(api, options);
};

filePicker.saveAs = async function saveAs(api, options = {}) {
  const content = typeof options.content === "string" ? options.content : String(options.content ?? "");
  const suggestedName = options.name || "untitled.txt";

  if (typeof window !== "undefined" && typeof window.showSaveFilePicker === "function") {
    try {
      const pickerOptions = { suggestedName };
      if (Array.isArray(options.filters) && options.filters.length > 0) {
        pickerOptions.types = options.filters.map((filter) => {
          const exts = (filter.extensions || []).map((ext) =>
            ext.startsWith(".") ? ext : `.${ext}`
          );
          return {
            description: filter.name || "Supported files",
            accept: { "*/*": exts },
          };
        });
      }
      const handle = await window.showSaveFilePicker(pickerOptions);
      const writable = await handle.createWritable();
      await writable.write(content);
      await writable.close();
      const handleId = `web-fh-${api.nextHandleId++}`;
      api.handleStore.set(handleId, handle);
      return {
        ok: true,
        canceled: false,
        name: handle.name,
        path: null,
        handle: handleId,
      };
    } catch (error) {
      if (error.name === "AbortError") {
        return { ok: false, canceled: true };
      }
    }
  }

  const blob = new Blob([content], { type: "text/plain;charset=utf-8" });
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = suggestedName;
  link.style.display = "none";
  document.body.appendChild(link);
  link.click();
  document.body.removeChild(link);
  setTimeout(() => URL.revokeObjectURL(url), 1000);
  return {
    ok: true,
    canceled: false,
    name: suggestedName,
    path: null,
    handle: null,
  };
};
