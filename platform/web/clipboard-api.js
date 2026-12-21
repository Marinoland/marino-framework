function unavailable(method) {
  return new Error(`clipboard.${method} is unavailable.`);
}

function hostNavigator(nav) {
  if (nav !== undefined) return nav;
  return typeof navigator === "undefined" ? null : navigator;
}

export async function writeClipboard(text, nav, doc) {
  if (typeof text !== "string") {
    throw new Error("clipboard.write requires a string.");
  }
  const host = hostNavigator(nav);
  if (host && host.clipboard && typeof host.clipboard.writeText === "function") {
    await host.clipboard.writeText(text);
    return;
  }
  const documentHost = doc === undefined ? (typeof document === "undefined" ? null : document) : doc;
  if (documentHost && typeof documentHost.execCommand === "function" && documentHost.body) {
    const area = documentHost.createElement("textarea");
    area.value = text;
    area.setAttribute("readonly", "");
    area.style.position = "fixed";
    area.style.left = "-1000px";
    documentHost.body.append(area);
    area.select();
    let copied = false;
    try {
      copied = documentHost.execCommand("copy") === true;
    } catch {
      copied = false;
    }
    area.remove();
    if (copied) return;
  }
  throw unavailable("write");
}

export async function readClipboard(nav) {
  const host = hostNavigator(nav);
  if (host && host.clipboard && typeof host.clipboard.readText === "function") {
    const text = await host.clipboard.readText();
    return typeof text === "string" ? text : "";
  }
  throw unavailable("read");
}

export class ClipboardApi {
  write(text) {
    return writeClipboard(text);
  }

  read() {
    return readClipboard();
  }
}
