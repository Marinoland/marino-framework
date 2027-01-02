import { workspaceCore, workspaceEditor } from "./workspace-hooks.js";
import "./workspace-transport.js";
import "./workspace-core.js";
import "./workspace-editor.js";

export class WorkspaceApi {
  projects() {
    return workspaceCore.projects();
  }

  list(project, path, hidden) {
    return workspaceCore.list(project, path, hidden);
  }

  read(project, path) {
    return workspaceCore.read(project, path);
  }

  readBytes(project, path) {
    return workspaceCore.readBytes(project, path);
  }

  write(project, path, text) {
    return workspaceCore.write(project, path, text);
  }

  writeBytes(project, path, data) {
    return workspaceCore.writeBytes(project, path, data);
  }

  remove(project, path) {
    return workspaceCore.remove(project, path);
  }

  mkdir(project, path) {
    return workspaceCore.mkdir(project, path);
  }

  rename(project, from, to) {
    return workspaceCore.rename(project, from, to);
  }

  create(name) {
    return workspaceCore.create(name);
  }

  build(project, platform, onOutput) {
    return workspaceEditor.build(project, platform, onOutput);
  }

  run(project, platform, onOutput) {
    return workspaceEditor.run(project, platform, onOutput);
  }

  stop(project, platform, onOutput) {
    return workspaceEditor.stop(project, platform, onOutput);
  }

  preview(project, uiPath, onOutput) {
    return workspaceEditor.preview(project, uiPath, onOutput);
  }

  importFile(project, directory) {
    return workspaceEditor.importFile(project, directory);
  }
}
