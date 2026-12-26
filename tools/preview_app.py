#!/usr/bin/env python3
"""Build a disposable preview of one UI file and delete it when it closes.

The preview project contains that file as the whole application. Included UI
is merged in, and every project JavaScript file is copied in. The preview runs
on the platform named by the caller,
which is the platform Studio itself is running on. Closing the preview removes
the temporary project.
"""

import argparse
import json
import os
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

PLATFORMS = ("linux", "windows", "android", "web")
APP_ID = "org.marino.preview"
HEARTBEAT = """<script>
setInterval(function () {
  fetch("/__marino/preview-ping", { cache: "no-store" }).catch(function () {});
}, 2000);
</script>
"""


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def framework_root() -> Path:
    env = os.environ.get("MARINO_FRAMEWORK_HOME", "").strip()
    if env:
        root = Path(env).resolve()
    else:
        root = Path(__file__).resolve().parent.parent
    build = root / "bin" / "marino"
    batch = root / "bin" / "marino.bat"
    if (root / "platform").is_dir() and (build.is_file() or batch.is_file()):
        return root
    fail("Set MARINO_FRAMEWORK_HOME to the Marino Framework directory.")
    raise AssertionError


def cache_dir() -> Path:
    if os.name == "nt":
        base = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData" / "Local"))
    else:
        base = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache"))
    path = base / "marino" / "previews"
    path.mkdir(parents=True, exist_ok=True)
    return path


def active_path() -> Path:
    return cache_dir() / "active.json"


def positive_int(value: object) -> bool:
    return isinstance(value, int) and not isinstance(value, bool) and value > 0


def normalize_relative(raw: object, label: str) -> str:
    if not isinstance(raw, str) or not raw.strip():
        fail(f"{label} must be a non-empty path inside the project.")
    relative = raw.strip().replace("\\", "/")
    if relative.startswith("/") or (len(relative) >= 2 and relative[1] == ":"):
        fail(f"{label} must be a path inside the project.")
    parts: list[str] = []
    for segment in relative.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            fail(f"{label} must stay inside the project.")
        parts.append(segment)
    if not parts:
        fail(f"{label} must be a non-empty path inside the project.")
    return "/".join(parts)


def resolve_project(raw: str) -> Path:
    text = raw.strip()
    if text == "~":
        text = str(Path.home())
    elif text.startswith("~/"):
        text = str(Path.home() / text[2:])
    path = Path(text).resolve()
    name = path.name
    if not path.is_dir() or not (path / f"{name}.mfproj").is_file():
        fail(f"Unknown project '{raw}'.")
    return path


def strip_javascript(value: object) -> object:
    if isinstance(value, list):
        return [strip_javascript(item) for item in value]
    if not isinstance(value, dict):
        return value
    cleaned = {}
    for key, item in value.items():
        cleaned[key] = strip_javascript(item)
    return cleaned


def uses_graphics(value: object) -> bool:
    if isinstance(value, dict):
        if value.get("type") == "graphics":
            return True
        return any(uses_graphics(item) for item in value.values())
    if isinstance(value, list):
        return any(uses_graphics(item) for item in value)
    return False


def referenced_control_ids(value: object, found: set[str]) -> None:
    if isinstance(value, dict):
        children = value.get("children")
        if isinstance(children, list):
            for child in children:
                if isinstance(child, str) and child:
                    found.add(child)
                elif isinstance(child, dict):
                    child_id = child.get("id")
                    if isinstance(child_id, str) and child_id:
                        found.add(child_id)
                    referenced_control_ids(child, found)
        for key, item in value.items():
            if key != "children":
                referenced_control_ids(item, found)
    elif isinstance(value, list):
        for item in value:
            referenced_control_ids(item, found)


def top_level_controls(controls: dict) -> list[str]:
    referenced: set[str] = set()
    referenced_control_ids(controls, referenced)
    return [key for key in controls if isinstance(key, str) and key and key not in referenced]


def ensure_window(document: dict) -> None:
    ui = document.get("ui")
    if not isinstance(ui, dict):
        fail("This file has no interface.")
    ui.pop("splash", None)
    menus = ui.get("menus")
    if menus is None:
        ui["menus"] = []
    elif not isinstance(menus, list):
        fail("Menus must be a list.")
    controls = ui.get("controls") if isinstance(ui.get("controls"), dict) else {}
    window = ui.get("window")
    if not isinstance(window, dict):
        children = top_level_controls(controls)
        menus_only = not children and isinstance(menus, list) and len(menus) > 0
        if not children and not menus_only:
            fail("This file has no interface.")
        window = {
            "title": "Preview",
            "width": 800,
            "height": 600,
            "layout": {
                "type": "vertical",
                "spread": False,
                "children": children,
            },
        }
        if menus_only:
            window["status"] = True
        ui["window"] = window
    layout = window.get("layout")
    if not isinstance(layout, dict) or not isinstance(layout.get("children"), list):
        fail("This file has no window layout.")
    if not isinstance(window.get("title"), str):
        window["title"] = "Preview"
    if not positive_int(window.get("width")):
        window["width"] = 800
    if not positive_int(window.get("height")):
        window["height"] = 600


def prepare_document(project: Path, relative: str) -> dict:
    tools = Path(__file__).resolve().parent
    if str(tools) not in sys.path:
        sys.path.insert(0, str(tools))
    from embed_resources import load_merged

    merged = load_merged(project, relative, set())
    if not isinstance(merged, dict):
        fail("This file has no interface.")
    merged.pop("includes", None)
    merged.pop("resources", None)
    stripped = strip_javascript(merged)
    if not isinstance(stripped, dict) or not isinstance(stripped.get("ui"), dict):
        fail("This file has no interface.")
    document = {"ui": stripped["ui"]}
    ensure_window(document)
    return document


def copy_scenes(source: Path, project: Path, value: object) -> None:
    if isinstance(value, dict):
        scene = value.get("scene")
        if value.get("type") == "graphics" and isinstance(scene, str) and scene.strip():
            relative = normalize_relative(scene, "graphics.scene")
            src = (source / relative).resolve()
            root = source.resolve()
            if src.is_file() and (src == root or root in src.parents):
                dest = project.joinpath(*relative.split("/"))
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(src, dest)
        for item in value.values():
            copy_scenes(source, project, item)
    elif isinstance(value, list):
        for item in value:
            copy_scenes(source, project, item)


def copy_scripts(source: Path, project: Path) -> None:
    tools = Path(__file__).resolve().parent
    if str(tools) not in sys.path:
        sys.path.insert(0, str(tools))
    from embed_resources import EXCLUDED_DIRS, is_excluded_script

    root = source.resolve()
    for directory, directories, filenames in os.walk(root):
        directories[:] = [
            name for name in directories
            if name.lower() not in EXCLUDED_DIRS
        ]
        for filename in filenames:
            path = Path(directory) / filename
            if path.is_symlink() or path.suffix.lower() != ".js":
                continue
            relative = path.relative_to(root).as_posix()
            if is_excluded_script(relative):
                continue
            resolved = path.resolve()
            if resolved != root and root not in resolved.parents:
                continue
            dest = project.joinpath(*relative.split("/"))
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(resolved, dest)


def write_project(project: Path, document: dict, platform: str, source: Path) -> None:
    ui_dir = project / "ui"
    ui_dir.mkdir(parents=True, exist_ok=True)
    page = {"ui": document["ui"]}
    (ui_dir / "page.ui").write_text(json.dumps(page, indent=2) + "\n", encoding="utf-8")
    copy_scripts(source, project)
    entry = {
        "application": {
            "name": "Preview",
            "id": APP_ID,
            "description": "Preview",
        },
        "platforms": [platform],
        "includes": ["ui/page.ui"],
    }
    if uses_graphics(document):
        entry["components"] = ["graphics"]
    (project / "preview.mfproj").write_text(
        json.dumps(entry, indent=2) + "\n",
        encoding="utf-8",
    )
    copy_scenes(source, project, document)


def tool_command(root: Path, name: str) -> list[str]:
    if os.name == "nt":
        batch = root / "bin" / "marino.bat"
        if batch.is_file():
            comspec = os.environ.get("COMSPEC", "cmd.exe")
            return [comspec, "/d", "/c", str(batch), name]
    path = root / "bin" / "marino"
    if not path.is_file():
        fail("Preview is unavailable.")
    return [str(path), name]


def stream(command: list[str], cwd: Path, env: dict[str, str] | None = None) -> int:
    process = subprocess.Popen(
        command,
        cwd=str(cwd),
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    assert process.stdout is not None
    for line in process.stdout:
        sys.stdout.write(line)
        sys.stdout.flush()
    return process.wait()


def pid_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    try:
        os.kill(pid, 0)
    except OSError:
        return False
    return True


def terminate_pid(pid: int, force: bool) -> None:
    if pid <= 0:
        return
    try:
        if os.name == "nt":
            args = ["taskkill", "/PID", str(pid), "/T"]
            if force:
                args.append("/F")
            subprocess.run(args, check=False, capture_output=True)
            return
        os.killpg(pid, signal.SIGKILL if force else signal.SIGTERM)
    except OSError:
        try:
            os.kill(pid, signal.SIGKILL if force else signal.SIGTERM)
        except OSError:
            return


def wait_dead(pid: int, seconds: float) -> None:
    deadline = time.time() + seconds
    while time.time() < deadline:
        if not pid_alive(pid):
            return
        time.sleep(0.1)


def read_active() -> dict | None:
    try:
        data = json.loads(active_path().read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return None
    return data if isinstance(data, dict) else None


def write_active(pid: int, cleanup: Path) -> None:
    active_path().write_text(
        json.dumps({"pid": pid, "cleanup": str(cleanup)}) + "\n",
        encoding="utf-8",
    )


def clear_active(pid: int) -> None:
    current = read_active()
    if not current or current.get("pid") != pid:
        return
    try:
        active_path().unlink()
    except OSError:
        return


def stop_previous() -> None:
    current = read_active()
    if not current:
        return
    pid = current.get("pid")
    cleanup = current.get("cleanup")
    if isinstance(pid, int):
        terminate_pid(pid, False)
        wait_dead(pid, 5)
        if pid_alive(pid):
            terminate_pid(pid, True)
            wait_dead(pid, 2)
    if isinstance(cleanup, str) and cleanup:
        shutil.rmtree(cleanup, ignore_errors=True)
    try:
        active_path().unlink()
    except OSError:
        return


def free_port() -> int:
    import socket

    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def install_heartbeat(project: Path) -> None:
    index = project / "build" / "web" / "index.html"
    if not index.is_file():
        fail("Preview build did not produce a web page.")
    text = index.read_text(encoding="utf-8")
    if "/__marino/preview-ping" in text:
        return
    if "</body>" in text:
        text = text.replace("</body>", HEARTBEAT + "</body>", 1)
    else:
        text += "\n" + HEARTBEAT
    index.write_text(text, encoding="utf-8")


def find_adb() -> str | None:
    found = shutil.which("adb")
    if found:
        return found
    roots = [
        os.environ.get("ANDROID_HOME", ""),
        os.environ.get("ANDROID_SDK_ROOT", ""),
        str(Path.home() / "Android" / "Sdk"),
    ]
    for root in roots:
        if not root:
            continue
        candidate = Path(root) / "platform-tools" / "adb"
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return str(candidate)
    return None


def android_running(adb: str, app_id: str) -> bool:
    result = subprocess.run(
        [adb, "shell", "pidof", app_id],
        check=False,
        capture_output=True,
        text=True,
    )
    return bool(result.stdout.strip())


def wait_android_closed() -> None:
    adb = find_adb()
    if not adb:
        return
    deadline = time.time() + 30
    seen = False
    while time.time() < deadline:
        if android_running(adb, APP_ID):
            seen = True
            break
        time.sleep(0.4)
    if seen:
        while android_running(adb, APP_ID):
            time.sleep(1)
    subprocess.run([adb, "uninstall", APP_ID], check=False, capture_output=True)


def watch(platform: str, project: Path, cleanup: Path, status_path: Path) -> None:
    root = framework_root()
    write_active(os.getpid(), cleanup)
    process: subprocess.Popen[str] | None = None
    log_path = cleanup / "run.log"
    log_path.parent.mkdir(parents=True, exist_ok=True)

    def stop_child(signum: int, frame: object) -> None:
        del signum, frame
        if process is not None and process.poll() is None:
            process.terminate()

    signal.signal(signal.SIGTERM, stop_child)
    signal.signal(signal.SIGINT, stop_child)
    env = os.environ.copy()
    if platform == "web":
        env["PORT"] = str(free_port())
        env["MARINO_PREVIEW"] = "1"
    log = log_path.open("w", encoding="utf-8")
    try:
        process = subprocess.Popen(
            tool_command(root, "run") + [str(project), platform],
            cwd=str(root),
            env=env,
            stdout=log,
            stderr=subprocess.STDOUT,
        )
        time.sleep(0.8)
        if process.poll() is not None and platform != "android":
            log.flush()
            detail = ""
            try:
                detail = log_path.read_text(encoding="utf-8", errors="replace")[-2000:]
            except OSError:
                detail = ""
            status_path.write_text("failed\n" + detail, encoding="utf-8")
            return
        status_path.write_text("running\n", encoding="utf-8")
        code = process.wait()
        if platform == "android":
            wait_android_closed()
        del code
    finally:
        log.close()
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
        shutil.rmtree(cleanup, ignore_errors=True)
        clear_active(os.getpid())


def launch(platform: str, project_text: str, ui_text: str) -> None:
    if platform not in PLATFORMS:
        fail("Platform must be linux, windows, android, or web.")
    source = resolve_project(project_text)
    relative = normalize_relative(ui_text, "UI file")
    if not relative.lower().endswith(".ui"):
        fail("Select an interface.")
    if not (source / relative).is_file():
        fail(f"File not found: {relative}")
    document = prepare_document(source, relative)
    root = framework_root()
    token = cache_dir() / f"p{os.getpid()}-{time.time_ns()}"
    dest = token / "preview"
    started = False
    try:
        write_project(dest, document, platform, source)
        code = stream(
            tool_command(root, "build") + [str(dest), platform, "--no-serve"],
            root,
        )
        if code != 0:
            fail("Preview failed.")
        if platform == "web":
            install_heartbeat(dest)
        stop_previous()
        status = cache_dir() / f"{token.name}.status"
        watcher = subprocess.Popen(
            [
                sys.executable,
                str(Path(__file__).resolve()),
                "--watch",
                "--platform",
                platform,
                "--project",
                str(dest),
                "--cleanup",
                str(token),
                "--status",
                str(status),
            ],
            start_new_session=True,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        write_active(watcher.pid, token)
        deadline = time.time() + 8
        state = ""
        while time.time() < deadline:
            if status.is_file():
                state = status.read_text(encoding="utf-8", errors="replace")
                break
            if watcher.poll() is not None:
                time.sleep(0.2)
                if status.is_file():
                    state = status.read_text(encoding="utf-8", errors="replace")
                break
            time.sleep(0.1)
        try:
            status.unlink()
        except OSError:
            pass
        if not state.startswith("running"):
            detail = state.split("\n", 1)[1].strip() if "\n" in state else ""
            if detail:
                print(detail, file=sys.stderr)
            fail("The preview closed immediately.")
        started = True
    finally:
        if not started:
            shutil.rmtree(token, ignore_errors=True)
    print("Preview started.")


def self_test() -> None:
    with __import__("tempfile").TemporaryDirectory() as temporary:
        root = Path(temporary)
        project = root / "sample"
        ui_dir = project / "ui" / "page"
        ui_dir.mkdir(parents=True)
        (project / "sample.mfproj").write_text("{}\n", encoding="utf-8")
        (ui_dir / "extra.js").write_text("function go() {}\n", encoding="utf-8")
        (ui_dir / "page.js").write_text("function save() {}\n", encoding="utf-8")
        (ui_dir / "extra.ui").write_text(
            json.dumps({
                "scripts": ["extra.js"],
                "ui": {
                    "controls": {
                        "extra": {
                            "id": "extra",
                            "type": "label",
                            "text": "Extra",
                            "actions": {"click": {"file": "extra.js", "function": "go()"}},
                        }
                    }
                },
            }) + "\n",
            encoding="utf-8",
        )
        (ui_dir / "page.ui").write_text(
            json.dumps({
                "scripts": ["page.js"],
                "includes": ["extra.ui"],
                "resources": ["assets/missing.png"],
                "ui": {
                    "splash": {"image": "assets/missing.png"},
                    "menus": [{
                        "label": "File",
                        "items": [{
                            "text": "Save",
                            "action": {"file": "page.js", "function": "save()"},
                        }],
                    }],
                },
            }) + "\n",
            encoding="utf-8",
        )
        (ui_dir / "extra.test.js").write_text("throw new Error('test');\n", encoding="utf-8")
        (project / "tests").mkdir()
        (project / "tests" / "hidden.js").write_text("throw new Error('hidden');\n", encoding="utf-8")
        document = prepare_document(project, "ui/page/page.ui")
        if "scripts" in document:
            fail("Script includes remained in the preview.")
        copied = root / "copied"
        copy_scripts(project, copied)
        copied_names = sorted(
            path.relative_to(copied).as_posix() for path in copied.rglob("*.js")
        )
        if copied_names != ["ui/page/extra.js", "ui/page/page.js"]:
            fail(f"Preview did not copy every application script: {copied_names}")
        text = json.dumps(document)
        if "splash" in text:
            fail("Splash remained in the preview.")
        window = document["ui"]["window"]
        children = window["layout"]["children"]
        if "extra" not in children or window["title"] != "Preview":
            fail("A fragment was not wrapped as the preview window.")
        if document["ui"]["menus"][0]["items"][0].get("text") != "Save":
            fail("Menu text was removed.")
        if document["ui"]["menus"][0]["items"][0].get("action", {}).get("function") != "save()":
            fail("A menu action was removed from the preview.")
        windowed = root / "windowed"
        window_dir = windowed / "ui"
        window_dir.mkdir(parents=True)
        (window_dir / "app.js").write_text("function init() {}\n", encoding="utf-8")
        (windowed / "windowed.mfproj").write_text("{}\n", encoding="utf-8")
        (window_dir / "app.ui").write_text(
            json.dumps({
                "scripts": ["app.js"],
                "ui": {
                    "window": {
                        "title": "Kept",
                        "width": 640,
                        "height": 480,
                        "layout": {
                            "type": "vertical",
                            "children": [{"id": "name", "type": "label", "text": "Hi"}],
                        },
                    }
                },
            }) + "\n",
            encoding="utf-8",
        )
        kept = prepare_document(windowed, "ui/app.ui")
        if kept["ui"]["window"]["title"] != "Kept" or kept["ui"]["window"]["width"] != 640:
            fail("An existing window was replaced.")
        if kept["ui"].get("menus") != []:
            fail("A window without menus was not given an empty menu bar.")
        bare_dir = root / "bare" / "ui"
        bare_dir.mkdir(parents=True)
        (root / "bare" / "bare.mfproj").write_text("{}\n", encoding="utf-8")
        (bare_dir / "page.ui").write_text(
            json.dumps({
                "ui": {
                    "controls": {
                        "root": {
                            "type": "group",
                            "children": ["child"],
                        },
                        "child": {"type": "label", "text": "Hi"},
                    }
                }
            }) + "\n",
            encoding="utf-8",
        )
        bare = prepare_document(root / "bare", "ui/page.ui")
        if bare["ui"].get("menus") != []:
            fail("A page without menus was not given an empty menu bar.")
        if bare["ui"]["window"]["layout"]["children"] != ["root"]:
            fail("A nested control was placed on the preview window.")
        menus_only = root / "menus-only" / "ui"
        menus_only.mkdir(parents=True)
        (root / "menus-only" / "menus-only.mfproj").write_text("{}\n", encoding="utf-8")
        (menus_only / "menus.ui").write_text(
            json.dumps({
                "ui": {
                    "menus": [{
                        "label": "File",
                        "items": [{"text": "Quit", "message": "Quit"}],
                    }],
                }
            }) + "\n",
            encoding="utf-8",
        )
        opened = prepare_document(root / "menus-only", "ui/menus.ui")
        preview_window = opened["ui"]["window"]
        if preview_window["title"] != "Preview" or preview_window.get("status") is not True:
            fail("A menu file was not opened as a preview window.")
        if preview_window["layout"]["children"] != []:
            fail("A menu preview gained controls.")
        if opened["ui"]["menus"][0]["items"][0]["text"] != "Quit":
            fail("Menu items were dropped from the preview.")
        try:
            prepare_document(project, "ui/missing.ui")
        except SystemExit:
            pass
        else:
            fail("A missing UI file was accepted.")
    print("preview self-test passed")


def main() -> None:
    parser = argparse.ArgumentParser(description="Build and run a disposable UI preview.")
    parser.add_argument("--platform", default="")
    parser.add_argument("--project", default="")
    parser.add_argument("--ui", default="")
    parser.add_argument("--cleanup", default="")
    parser.add_argument("--status", default="")
    parser.add_argument("--watch", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    platform = args.platform.strip()
    if args.watch:
        if platform not in PLATFORMS or not args.project or not args.cleanup or not args.status:
            fail("Preview is unavailable.")
        watch(platform, Path(args.project), Path(args.cleanup), Path(args.status))
        return
    if not platform or not args.project or not args.ui:
        fail("Preview is unavailable.")
    launch(platform, args.project, args.ui)


if __name__ == "__main__":
    main()
