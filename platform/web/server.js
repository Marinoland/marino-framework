import { keepListedName } from "./host-model.js";
import { assertWorkspaceSize, BINARY_MAX_BYTES } from "./workspace-limits.js";
import http from "node:http";
import { spawn } from "node:child_process";
import fs from "node:fs/promises";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const contentRoot = process.argv[2] ? path.resolve(process.argv[2]) : "";
const frameworkRoot = process.env.MARINO_FRAMEWORK_HOME
  ? path.resolve(process.env.MARINO_FRAMEWORK_HOME)
  : path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "..");
const contentTypes = {
  ".css": "text/css; charset=utf-8",
  ".html": "text/html; charset=utf-8",
  ".ico": "image/x-icon",
  ".js": "text/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".png": "image/png"
};
const host = process.env.HOST || "127.0.0.1";
const port = Number(process.env.PORT || 8080);
const TEXT_BODY = 12 * 1024 * 1024;
const BINARY_BODY = Math.ceil(BINARY_MAX_BYTES * 4 / 3) + 1024 * 1024;
const WORKSPACE_PREFIX = "/__marino/workspace";
const NAME_PATTERN = /^[A-Za-z0-9][A-Za-z0-9._-]*$/;
const IMPORT_EXTENSIONS = new Set(["png", "jpg", "jpeg", "gif", "wav", "js", "json", "mfproj", "ui", "scene", "component"]);
const STARTER_SCRIPT = [
  "var app = new function() {",
  "  this.start = function() {",
  "  };",
  "}();",
  "",
  "api.onReady(function() {",
  "  app.start();",
  "});",
  ""
].join("\n");

if (process.argv.length !== 3 || contentRoot === "") {
  console.error("Usage: node platform/web/server.js <build-directory>");
  process.exit(1);
}

if (!Number.isInteger(port) || port < 1 || port > 65535) {
  console.error("PORT must be an integer between 1 and 65535.");
  process.exit(1);
}

let previewLastPing = 0;
if (process.env.MARINO_PREVIEW === "1") {
  const opened = Date.now();
  const timer = setInterval(() => {
    const now = Date.now();
    if (previewLastPing === 0) {
      if (now - opened > 45000) process.exit(0);
      return;
    }
    if (now - previewLastPing > 7000) process.exit(0);
  }, 1000);
  if (typeof timer.unref === "function") timer.unref();
}

try {
  await fs.access(path.join(contentRoot, "payload.json"));
} catch {
  console.error(`No payload.json in ${contentRoot}.`);
  console.error("Build the web app with ./bin/marino build <project-path> web.");
  process.exit(1);
}

function fail(message) {
  const error = new Error(message);
  error.expose = true;
  return error;
}

function starterReadme(name) {
  return [
    `# ${name}`,
    "",
    `${name} is a Marino Framework application. The window is \`ui/${name}/${name}.ui\` and its behavior starts in \`ui/${name}/${name}.js\`.`,
    "",
    "## Building",
    "",
    "This repository describes the application. It does not contain a native toolkit. [Marino Framework](https://github.com/Marinoland/marino-framework) reads `" +
      name +
      ".mfproj` and builds the Linux, Windows, Android, and Web applications from these files. Clone that repository and set `MARINO_FRAMEWORK_HOME` to it.",
    "",
    "From the framework directory:",
    "",
    "```sh",
    `./bin/marino build "$HOME/code/marino_apps/${name}" linux`,
    `./bin/marino run "$HOME/code/marino_apps/${name}" linux`,
    "```",
    "",
    "Use `windows`, `android`, or `web` in place of `linux`. On Windows, run `bin\\marino.bat` with the same build or run action.",
    ""
  ].join("\n");
}

function starterProject(name) {
  return `${JSON.stringify({
    application: { id: `org.marino.${name}`, name },
    platforms: ["linux", "windows", "android", "web"],
    includes: [`ui/${name}/${name}.ui`]
  }, null, 2)}\n`;
}

function starterUi(name) {
  return `${JSON.stringify({
    ui: {
      window: {
        title: name,
        width: 800,
        height: 600,
        layout: {
          type: "vertical",
          spread: false,
          children: [{ id: "title", type: "label", text: name }]
        }
      },
      menus: []
    }
  }, null, 2)}\n`;
}

async function isDirectory(directory) {
  try {
    return (await fs.stat(directory)).isDirectory();
  } catch {
    return false;
  }
}

let appsRootPromise = null;

function appsRoot() {
  if (!appsRootPromise) {
    appsRootPromise = findAppsRoot().catch((error) => {
      appsRootPromise = null;
      throw error;
    });
  }
  return appsRootPromise;
}

async function findAppsRoot() {
  const env = process.env.MARINO_APPS;
  if (env && env.trim() !== "") {
    if (!(await isDirectory(env))) throw fail("Workspace is unavailable.");
    return path.resolve(env);
  }

  const root = path.join(os.homedir(), "code", "marino_apps");
  await fs.mkdir(root, { recursive: true });
  return root;
}

function projectName(value) {
  const name = typeof value === "string" ? value.trim() : "";
  if (name === "") throw fail("A project name is required.");
  if (!NAME_PATTERN.test(name)) throw fail("Project name must be a single path segment.");
  return name;
}

function relativePath(value, allowEmpty) {
  const raw = value == null ? "" : String(value).trim();
  if (raw === "") {
    if (allowEmpty) return "";
    throw fail("A file path is required.");
  }
  if (raw.startsWith("/") || raw.startsWith("\\") || /^[A-Za-z]:/.test(raw)) {
    throw fail("Path escapes the workspace.");
  }
  const parts = [];
  for (const segment of raw.replaceAll("\\", "/").split("/")) {
    if (segment === "" || segment === ".") continue;
    if (segment === "..") throw fail("Path escapes the workspace.");
    parts.push(segment);
  }
  if (parts.length === 0) {
    if (allowEmpty) return "";
    throw fail("A file path is required.");
  }
  return parts.join("/");
}

function lexicalInside(root, candidate) {
  const relative = path.relative(path.resolve(root), path.resolve(candidate));
  return relative === "" || (!relative.startsWith(`..${path.sep}`) && relative !== ".." && !path.isAbsolute(relative));
}

async function realInside(root, candidate) {
  if (!lexicalInside(root, candidate)) throw fail("Path escapes the workspace.");
  let current = path.resolve(candidate);
  const suffix = [];
  while (true) {
    try {
      const real = await fs.realpath(current);
      const combined = path.resolve(real, ...suffix);
      const realRoot = await fs.realpath(root);
      if (!lexicalInside(realRoot, combined)) throw fail("Path escapes the workspace.");
      return combined;
    } catch (error) {
      if (error.expose) throw error;
      if (error.code !== "ENOENT") throw error;
      const parent = path.dirname(current);
      if (parent === current) throw fail("Path escapes the workspace.");
      suffix.unshift(path.basename(current));
      current = parent;
    }
  }
}

async function projectDirectory(value, requireEntry = true) {
  let input = typeof value === "string" ? value.trim() : "";
  if (input === "") throw fail("A project path is required.");
  if (input.startsWith("~/")) input = path.join(os.homedir(), input.slice(2));
  const isPath = path.isAbsolute(input) || input.includes("/") || input.includes("\\");
  const dir = path.resolve(isPath ? input : path.join(await appsRoot(), input));
  const name = path.basename(dir);
  if (!NAME_PATTERN.test(name)) throw fail("Project directory name is invalid.");
  if (requireEntry) {
    try {
      if (!(await fs.stat(path.join(dir, `${name}.mfproj`))).isFile()) {
        throw fail(`Unknown project '${input}'.`);
      }
    } catch (error) {
      if (error.expose) throw error;
      throw fail(`Unknown project '${input}'.`);
    }
  }
  return dir;
}

function assertSize(size, binary) {
  try {
    assertWorkspaceSize(size, binary === true);
  } catch (error) {
    throw fail(error.message);
  }
}

function decodeBase64(data) {
  const clean = String(data ?? "").replace(/\s+/g, "");
  if (clean.length % 4 === 1 || !/^[A-Za-z0-9+/]*={0,2}$/.test(clean)) {
    throw fail("The file data is not valid base64.");
  }
  return Buffer.from(clean, "base64");
}

async function locateFile(project, filePath, mustExist) {
  const dir = await projectDirectory(project);
  const rel = relativePath(filePath, false);
  const full = await realInside(dir, path.join(dir, rel));
  let stat = null;
  try {
    stat = await fs.stat(full);
  } catch (error) {
    if (error.code !== "ENOENT") throw error;
  }
  if (stat?.isDirectory()) throw fail("That path is a directory.");
  if (mustExist && !stat) throw fail("File not found.");
  return { full, relative: rel };
}

async function listProjects() {
  const root = await appsRoot();
  let names;
  try {
    names = await fs.readdir(root);
  } catch {
    throw fail("Workspace is unavailable.");
  }
  const projects = [];
  for (const name of names) {
    if (!NAME_PATTERN.test(name)) continue;
    try {
      const stat = await fs.stat(path.join(root, name, `${name}.mfproj`));
      if (stat.isFile()) projects.push(path.resolve(root, name));
    } catch {
      // Directories without an entry file are not projects.
    }
  }
  projects.sort();
  return { projects };
}

async function listDirectory(project, directory, hidden) {
  const dir = await projectDirectory(project);
  const rel = relativePath(directory, true);
  const full = await realInside(dir, rel === "" ? dir : path.join(dir, rel));
  let stat;
  try {
    stat = await fs.stat(full);
  } catch (error) {
    if (error.code === "ENOENT") throw fail("File not found.");
    throw error;
  }
  if (!stat.isDirectory()) throw fail("File not found.");
  const names = await fs.readdir(full);
  const entries = [];
  for (const name of names) {
    if (!keepListedName(name, hidden === true)) continue;
    let childStat;
    try {
      childStat = await fs.stat(path.join(full, name));
    } catch {
      continue;
    }
    if (childStat.isDirectory()) entries.push({ name, directory: true, size: 0 });
    else if (childStat.isFile()) entries.push({ name, directory: false, size: childStat.size });
  }
  entries.sort((left, right) => {
    if (left.directory !== right.directory) return left.directory ? -1 : 1;
    if (left.name < right.name) return -1;
    if (left.name > right.name) return 1;
    return 0;
  });
  return { entries };
}

async function readText(project, filePath) {
  const located = await locateFile(project, filePath, true);
  const stat = await fs.stat(located.full);
  assertSize(stat.size, false);
  return { text: await fs.readFile(located.full, "utf8") };
}

async function readBytes(project, filePath) {
  const located = await locateFile(project, filePath, true);
  const data = await fs.readFile(located.full);
  assertSize(data.length, true);
  return { data: data.toString("base64") };
}

async function writeText(body) {
  const located = await locateFile(body.project, body.path, false);
  const text = typeof body.text === "string" ? body.text : "";
  assertSize(Buffer.byteLength(text), false);
  await fs.mkdir(path.dirname(located.full), { recursive: true });
  await fs.writeFile(located.full, text);
  return { ok: true, path: located.relative };
}

async function writeBytes(body) {
  const located = await locateFile(body.project, body.path, false);
  const bytes = decodeBase64(body.data);
  assertSize(bytes.length, true);
  await fs.mkdir(path.dirname(located.full), { recursive: true });
  await fs.writeFile(located.full, bytes);
  return { ok: true, path: located.relative };
}

async function renameEntry(body) {
  const dir = await projectDirectory(body.project);
  const fromRel = relativePath(body.from, false);
  const toRel = relativePath(body.to, false);
  const fromFull = await realInside(dir, path.join(dir, fromRel));
  const toFull = await realInside(dir, path.join(dir, toRel));
  if (fromRel === toRel) return { ok: true, path: toRel };
  let fromStat;
  try {
    fromStat = await fs.lstat(fromFull);
  } catch (error) {
    if (error.code === "ENOENT") throw fail("File not found.");
    throw error;
  }
  let sameFile = false;
  try {
    const toStat = await fs.lstat(toFull);
    sameFile = fromStat.dev === toStat.dev && fromStat.ino === toStat.ino;
    if (!sameFile) throw fail("That file already exists.");
  } catch (error) {
    if (error.expose) throw error;
    if (error.code !== "ENOENT") throw error;
  }
  const fromPrefix = fromFull.endsWith(path.sep) ? fromFull : fromFull + path.sep;
  if (!sameFile && toFull.startsWith(fromPrefix)) throw fail("The new path is inside the old path.");
  await fs.mkdir(path.dirname(toFull), { recursive: true });
  if (sameFile) {
    const temp = `${toFull}.marino-rename`;
    await fs.rename(fromFull, temp);
    await fs.rename(temp, toFull);
  } else {
    await fs.rename(fromFull, toFull);
  }
  return { ok: true, path: toRel, directory: fromStat.isDirectory() };
}

async function makeDirectory(body) {
  const dir = await projectDirectory(body.project);
  const rel = relativePath(body.path, false);
  const full = await realInside(dir, path.join(dir, rel));
  try {
    await fs.lstat(full);
    throw fail("That file already exists.");
  } catch (error) {
    if (error.expose) throw error;
    if (error.code !== "ENOENT") throw error;
  }
  try {
    await fs.mkdir(full, { recursive: true });
  } catch (error) {
    if (error.code === "EEXIST") throw fail("That file already exists.");
    throw fail("Workspace is unavailable.");
  }
  return { ok: true, path: rel };
}

async function removeEntry(body) {
  const dir = await projectDirectory(body.project);
  const rel = relativePath(body.path, false);
  const full = await realInside(dir, path.join(dir, rel));
  let stat;
  try {
    stat = await fs.lstat(full);
  } catch (error) {
    if (error.code === "ENOENT") throw fail("File not found.");
    throw error;
  }
  if (stat.isDirectory()) {
    const children = await fs.readdir(full);
    if (children.length > 0) throw fail("Directory is not empty.");
    await fs.rmdir(full);
  } else {
    await fs.unlink(full);
  }
  return { ok: true };
}

async function createProject(body) {
  const name = projectName(body.name);
  const dir = await projectDirectory(name, false);
  try {
    await fs.mkdir(dir);
  } catch (error) {
    if (error.code === "EEXIST") throw fail("Project already exists.");
    throw error;
  }
  await fs.mkdir(path.join(dir, "ui", name), { recursive: true });
  await fs.mkdir(path.join(dir, "assets"));
  await fs.writeFile(path.join(dir, `${name}.mfproj`), starterProject(name));
  await fs.writeFile(path.join(dir, "ui", name, `${name}.ui`), starterUi(name));
  await fs.writeFile(path.join(dir, "ui", name, `${name}.js`), STARTER_SCRIPT);
  await fs.writeFile(path.join(dir, "README.md"), starterReadme(name));
  return { ok: true, path: dir };
}

function assetName(value) {
  if (typeof value !== "string") throw fail("Path escapes the workspace.");
  const name = path.posix.basename(value.trim().replaceAll("\\", "/"));
  if (
    name === "" ||
    name === "." ||
    name === ".." ||
    name.startsWith(".") ||
    name !== value.trim().replaceAll("\\", "/")
  ) {
    throw fail("Path escapes the workspace.");
  }
  return name;
}

async function importAsset(body) {
  const name = assetName(body.name);
  const extension = name.includes(".") ? name.slice(name.lastIndexOf(".") + 1).toLowerCase() : "";
  if (!IMPORT_EXTENSIONS.has(extension)) throw fail("That file type cannot be imported.");
  const bytes = decodeBase64(body.data);
  assertSize(bytes.length, true);
  const dir = await projectDirectory(body.project);
  const folderRel = relativePath(body.directory ?? "", true);
  const folder = await realInside(dir, folderRel === "" ? dir : path.join(dir, folderRel));
  await fs.mkdir(folder, { recursive: true });
  if (!(await fs.stat(folder)).isDirectory()) throw fail("File not found.");
  const dest = await realInside(dir, path.join(folder, name));
  try {
    await fs.stat(dest);
    throw fail("Asset already exists.");
  } catch (error) {
    if (error.expose) throw error;
    if (error.code !== "ENOENT") throw error;
  }
  try {
    await fs.writeFile(dest, bytes, { flag: "wx" });
  } catch (error) {
    if (error.code === "EEXIST") throw fail("Asset already exists.");
    throw error;
  }
  return {
    ok: true,
    canceled: false,
    name,
    path: folderRel === "" ? name : `${folderRel}/${name}`
  };
}

function readBody(request, binary) {
  const limit = binary ? BINARY_BODY : TEXT_BODY;
  const message = binary ? "File is larger than 64 MB." : "File is larger than 8 MB.";
  return new Promise((resolve, reject) => {
    const chunks = [];
    let size = 0;
    let failed = false;
    request.on("data", (chunk) => {
      if (failed) return;
      size += chunk.length;
      if (size > limit) {
        failed = true;
        reject(fail(message));
        request.destroy();
        return;
      }
      chunks.push(chunk);
    });
    request.on("end", () => {
      if (!failed) resolve(Buffer.concat(chunks));
    });
    request.on("error", (error) => {
      if (!failed) {
        failed = true;
        reject(error);
      }
    });
  });
}

async function jsonBody(request, binary) {
  const raw = await readBody(request, binary === true);
  try {
    const value = JSON.parse(raw.toString("utf8") || "{}");
    if (value === null || typeof value !== "object" || Array.isArray(value)) {
      throw fail("Workspace is unavailable.");
    }
    return value;
  } catch (error) {
    if (error.expose) throw error;
    throw fail("Workspace is unavailable.");
  }
}

const BUILD_PLATFORMS = new Set(["linux", "windows", "android", "web"]);
let buildRunning = false;
let buildChild = null;

function platformName(value) {
  const name = typeof value === "string" ? value.trim() : "";
  if (name === "") throw fail("A platform is required.");
  if (!BUILD_PLATFORMS.has(name)) {
    throw fail("Platform must be linux, windows, android, or web.");
  }
  return name;
}

function textTail(text, limit) {
  const value = String(text ?? "");
  return value.length <= limit ? value : value.slice(value.length - limit);
}

function commandFailure(label, output) {
  const trimmed = String(output ?? "").trim();
  if (trimmed === "") return label;
  return `${label}\n${textTail(trimmed, 1500)}`;
}

function joinOutput(first, second) {
  const left = String(first ?? "");
  const right = String(second ?? "");
  if (left === "") return right;
  if (right === "") return left;
  return left.endsWith("\n") ? left + right : `${left}\n${right}`;
}

async function commandEnv(stripServerPort) {
  const env = { ...process.env };
  const home = process.env.HOME || "";
  if (home !== "") {
    const dotnet = path.join(home, ".dotnet");
    try {
      const stat = await fs.stat(dotnet);
      const current = env.PATH || "";
      const parts = current === "" ? [] : current.split(path.delimiter);
      if (stat.isDirectory() && !parts.includes(dotnet)) {
        env.PATH = current === "" ? dotnet : `${dotnet}${path.delimiter}${current}`;
      }
    } catch {
      // A Windows toolchain is optional for the other platforms.
    }
  }
  if (stripServerPort && String(env.PORT || "") === String(port)) {
    delete env.PORT;
  }
  return env;
}

async function runCommand(repo, script, args, labels) {
  const env = await commandEnv(labels.stripServerPort === true);
  return new Promise((resolve, reject) => {
    const child = spawn(script, args, {
      cwd: repo,
      env
    });
    buildChild = child;
    let settled = false;
    let output = "";
    const finish = (error, value) => {
      if (settled) return;
      settled = true;
      if (buildChild === child) buildChild = null;
      if (error) reject(error);
      else resolve(value);
    };
    const take = (chunk) => {
      const text = chunk.toString("utf8");
      output += text;
      if (output.length > 200000) output = output.slice(output.length - 200000);
      if (typeof labels.onChunk === "function" && text !== "") {
        try {
          labels.onChunk(text);
        } catch {
          // A listener must not stop the command.
        }
      }
    };
    child.stdout.on("data", take);
    child.stderr.on("data", take);
    child.on("error", () => finish(fail(labels.unavailable)));
    child.on("close", (code) => {
      if (code === 0) finish(null, output);
      else finish(fail(commandFailure(labels.failed, output)));
    });
  });
}

async function requireScript(repo, name, missingMessage) {
  const script = path.join(repo, name);
  try {
    const stat = await fs.stat(script);
    if (!stat.isFile()) throw fail(missingMessage);
  } catch (error) {
    if (error.expose) throw error;
    throw fail(missingMessage);
  }
  return script;
}

const STREAMED = Symbol("streamed");

function writeNdjson(response, value) {
  response.write(`${JSON.stringify(value)}\n`);
}

async function serveCommand(response, body, mode) {
  const isRun = mode === "run";
  const isStop = mode === "stop";
  const isPreview = mode === "preview";
  const project = await projectDirectory(typeof body.project === "string" ? body.project : "");
  const platform = isPreview ? "web" : platformName(body.platform);
  const uiPath = isPreview ? relativePath(body.path, false) : "";
  if (isPreview && !uiPath.toLowerCase().endsWith(".ui")) throw fail("Select an interface.");
  const repo = frameworkRoot;
  const buildScript = isStop || isPreview
    ? null
    : await requireScript(repo, "bin/marino", "Build is unavailable.");
  const runScript = isRun || isStop
    ? await requireScript(repo, "bin/marino", "Run is unavailable.")
    : null;
  const previewScript = isPreview
    ? await requireScript(repo, "bin/marino", "Preview is unavailable.")
    : null;
  if (buildRunning) throw fail("A build is already running.");
  buildRunning = true;
  let started = false;
  const send = (value) => writeNdjson(response, value);
  try {
    response.writeHead(200, {
      "Content-Type": "application/x-ndjson; charset=utf-8",
      "Cache-Control": "no-store"
    });
    started = true;
    if (response.socket) response.socket.setNoDelay(true);
    const onChunk = (text) => {
      try {
        send({ type: "chunk", text });
      } catch {
        // The browser can go away while the command is still running.
      }
    };
    let output = "";
    if (isPreview) {
      output = await runCommand(repo, previewScript, ["preview", "web", project, uiPath], {
        unavailable: "Preview is unavailable.",
        failed: "Preview failed.",
        onChunk
      });
    } else if (!isStop) {
      const built = await runCommand(repo, buildScript, ["build", project, platform, "--no-serve"], {
        unavailable: "Build is unavailable.",
        failed: "Build failed.",
        onChunk
      });
      output = built;
    }
    if (isRun) {
      const launched = await runCommand(repo, runScript, ["run", project, platform, "--detach"], {
        unavailable: "Run is unavailable.",
        failed: "Run failed.",
        stripServerPort: true,
        onChunk
      });
      output = joinOutput(output, launched);
    }
    if (isStop) {
      output = await runCommand(repo, runScript, ["run", project, platform, "--stop"], {
        unavailable: "Run is unavailable.",
        failed: "Stop failed.",
        onChunk
      });
    }
    send({
      type: "result",
      ok: true,
      project,
      platform,
      output: textTail(output, 8000)
    });
  } catch (error) {
    if (!started) {
      throw error;
    }
    const message = error && error.expose
      ? error.message
      : (isPreview ? "Preview failed." : isStop ? "Stop failed." : isRun ? "Run failed." : "Build failed.");
    try {
      send({ type: "error", message });
    } catch {
      // The client is already gone.
    }
  } finally {
    buildRunning = false;
    if (started) response.end();
  }
}

async function dispatchWorkspace(request, url, response) {
  const route = url.pathname;
  const project = url.searchParams.get("project") ?? "";
  const filePath = url.searchParams.get("path") ?? "";
  if (request.method === "GET" && route === `${WORKSPACE_PREFIX}/projects`) return listProjects();
  if (request.method === "GET" && route === `${WORKSPACE_PREFIX}/list`) {
    return listDirectory(project, filePath, url.searchParams.get("hidden") === "1");
  }
  if (request.method === "GET" && route === `${WORKSPACE_PREFIX}/read`) return readText(project, filePath);
  if (request.method === "GET" && route === `${WORKSPACE_PREFIX}/read-bytes`) return readBytes(project, filePath);
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/write`) return writeText(await jsonBody(request));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/write-bytes`) return writeBytes(await jsonBody(request, true));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/remove`) return removeEntry(await jsonBody(request));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/mkdir`) return makeDirectory(await jsonBody(request));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/rename`) return renameEntry(await jsonBody(request));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/create`) return createProject(await jsonBody(request));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/import`) return importAsset(await jsonBody(request, true));
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/build`) {
    await serveCommand(response, await jsonBody(request), "build");
    return STREAMED;
  }
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/run`) {
    await serveCommand(response, await jsonBody(request), "run");
    return STREAMED;
  }
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/stop`) {
    await serveCommand(response, await jsonBody(request), "stop");
    return STREAMED;
  }
  if (request.method === "POST" && route === `${WORKSPACE_PREFIX}/preview`) {
    await serveCommand(response, await jsonBody(request), "preview");
    return STREAMED;
  }
  throw fail("Workspace is unavailable.");
}

function sendJson(response, status, payload) {
  const body = Buffer.from(JSON.stringify(payload));
  response.writeHead(status, {
    "Content-Type": "application/json; charset=utf-8",
    "Cache-Control": "no-store",
    "Content-Length": body.length
  });
  response.end(body);
}

function resolveRequestPath(pathname) {
  const relative = pathname === "/" ? "index.html" : pathname.replace(/^\/+/, "");
  if (relative === "" || relative.includes("\0")) {
    return null;
  }

  const filePath = path.resolve(contentRoot, relative);
  const relativePath = path.relative(contentRoot, filePath);
  if (
    relativePath === ".." ||
    relativePath.startsWith(`..${path.sep}`) ||
    path.isAbsolute(relativePath)
  ) {
    return null;
  }

  return filePath;
}

const server = http.createServer(async (request, response) => {
  let url;
  try {
    url = new URL(request.url, "http://localhost");
  } catch {
    response.writeHead(400);
    response.end();
    return;
  }

  if (process.env.MARINO_PREVIEW === "1" && url.pathname === "/__marino/preview-ping") {
    previewLastPing = Date.now();
    response.writeHead(204, { "Cache-Control": "no-store" });
    response.end();
    return;
  }

  if (url.pathname === WORKSPACE_PREFIX || url.pathname.startsWith(`${WORKSPACE_PREFIX}/`)) {
    try {
      const result = await dispatchWorkspace(request, url, response);
      if (result !== STREAMED) sendJson(response, 200, result);
    } catch (error) {
      const message = error && error.expose ? error.message : "Workspace is unavailable.";
      if (!error?.expose) console.error("Workspace request failed:", error);
      sendJson(response, message === "Workspace is unavailable." ? 500 : 400, { error: message });
    }
    return;
  }

  if (request.method !== "GET" && request.method !== "HEAD") {
    response.writeHead(405, { Allow: "GET, HEAD" });
    response.end();
    return;
  }

  let pathname;
  try {
    pathname = decodeURIComponent(url.pathname);
  } catch {
    response.writeHead(400);
    response.end();
    return;
  }

  const filePath = resolveRequestPath(pathname);
  if (filePath === null) {
    response.writeHead(404);
    response.end();
    return;
  }

  try {
    const contents = await fs.readFile(filePath);
    response.writeHead(200, {
      "Content-Type": contentTypes[path.extname(filePath)] || "application/octet-stream",
      "Cache-Control": "no-store",
      "Content-Length": contents.length
    });
    response.end(request.method === "HEAD" ? undefined : contents);
  } catch (error) {
    if (error.code === "ENOENT" || error.code === "EISDIR") {
      response.writeHead(404);
      response.end();
      return;
    }

    console.error(`Could not serve ${pathname}:`, error);
    response.writeHead(500);
    response.end();
  }
});

server.requestTimeout = 0;
process.on("exit", () => {
  if (buildChild) buildChild.kill("SIGTERM");
});

server.listen(port, host, () => {
  console.log(`marino web starter: http://${host}:${port}/`);
  console.log(`Serving ${contentRoot}`);
});
