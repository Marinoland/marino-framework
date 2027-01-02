import { listHidden } from "./host-model.js";
import { workspaceCore, workspaceTransport } from "./workspace-hooks.js";

const PREFIX = "/__marino/workspace";

workspaceCore.projects = function projects() {
  return workspaceTransport.call("GET", `${PREFIX}/projects`).then((payload) => payload.projects);
};

workspaceCore.list = function list(project, path, hidden) {
  let showHidden = false;
  try {
    showHidden = listHidden(hidden);
  } catch (error) {
    return Promise.reject(error);
  }
  const params = { project, path };
  if (showHidden) params.hidden = "1";
  return workspaceTransport.call("GET", `${PREFIX}/list?${workspaceTransport.query(params)}`).then((payload) => payload.entries);
};

workspaceCore.read = function read(project, path) {
  return workspaceTransport.call("GET", `${PREFIX}/read?${workspaceTransport.query({ project, path })}`).then((payload) => payload.text);
};

workspaceCore.readBytes = function readBytes(project, path) {
  return workspaceTransport.call("GET", `${PREFIX}/read-bytes?${workspaceTransport.query({ project, path })}`).then((payload) => payload.data);
};

workspaceCore.write = function write(project, path, text) {
  return workspaceTransport.call("POST", `${PREFIX}/write`, {
    project,
    path,
    text: text == null ? "" : String(text)
  });
};

workspaceCore.writeBytes = function writeBytes(project, path, data) {
  return workspaceTransport.call("POST", `${PREFIX}/write-bytes`, {
    project,
    path,
    data: data == null ? "" : String(data)
  });
};

workspaceCore.remove = function remove(project, path) {
  return workspaceTransport.call("POST", `${PREFIX}/remove`, { project, path });
};

workspaceCore.mkdir = function mkdir(project, path) {
  return workspaceTransport.call("POST", `${PREFIX}/mkdir`, { project, path });
};

workspaceCore.rename = function rename(project, from, to) {
  return workspaceTransport.call("POST", `${PREFIX}/rename`, { project, from, to });
};

workspaceCore.create = function create(name) {
  return workspaceTransport.call("POST", `${PREFIX}/create`, { name });
};
