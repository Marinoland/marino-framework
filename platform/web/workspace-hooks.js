/* Document, editor, and transport methods. The unit modules replace these stubs. */

function missing(message) {
  return () => Promise.reject(new Error(message));
}

export const workspaceTransport = {
  call: missing("Workspace transport is not in this build."),
  streamCall: missing("Workspace transport is not in this build."),
  query() {
    return "";
  },
  workspaceError(message) {
    return new Error(message || "Workspace is unavailable.");
  },
};

const documents = missing("Workspace documents are not in this build.");
export const workspaceCore = {
  projects: documents,
  list: documents,
  read: documents,
  readBytes: documents,
  write: documents,
  writeBytes: documents,
  remove: documents,
  mkdir: documents,
  rename: documents,
  create: documents,
};

const editor = missing("Workspace editor is not in this build.");
export const workspaceEditor = {
  build: editor,
  run: editor,
  stop: editor,
  preview: editor,
  importFile: editor,
};
