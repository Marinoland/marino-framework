#!/usr/bin/env python3
"""Read native components from a Marino Framework application entry file.

The entry file is <project>/<project>.mfproj. A component is compiled into the
application only when that file lists it. Included files cannot list
components.
"""

import argparse
import json
import sys
from pathlib import Path

CAPABILITIES = (
    "accelerometer",
    "ads",
    "crypto",
    "file",
    "graphics",
    "http",
    "oauth",
    "sound",
    "workspace",
    "net",
)
WEB_FILES = {
    "accelerometer": "accelerometer-api.js",
    "ads": "ads-api.js",
    "crypto": "crypto-api.js",
    "file": "file-api.js",
    "graphics": "graphics-api.js",
    "http": "http-client.js",
    "oauth": "oauth-browser.js",
    "sound": "sound-api.js",
    "workspace": "workspace-api.js",
    "net": "net-api.js",
}


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def load_json(path: Path, label: str) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        fail(f"{label} is not valid JSON: {error}")
    if not isinstance(value, dict):
        fail(f"{label} must contain a JSON object.")
    return value


def resolve_include(parent: str, include: str, label: str) -> str:
    include = include.replace("\\", "/")
    directory = parent.rpartition("/")[0]
    combined = f"{directory}/{include}" if directory else include
    parts: list[str] = []
    for segment in combined.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            if not parts:
                fail(f"{label} escapes the project: {include}")
            parts.pop()
        else:
            parts.append(segment)
    if not parts:
        fail(f"{label} is empty.")
    return "/".join(parts)


def reject_included_capabilities(project_dir: Path, relative: str, stack: set[str]) -> None:
    if relative in stack:
        fail(f"Configuration include cycle at: {relative}")
    path = project_dir / relative
    if not path.is_file():
        fail(f"Missing included file: {relative}")
    data = load_json(path, relative)
    includes = data.get("includes", [])
    if includes is None:
        includes = []
    if not isinstance(includes, list):
        return
    for include in includes:
        if not isinstance(include, str) or not include.strip():
            continue
        child = resolve_include(relative, include, f"Include path in {relative}")
        child_path = project_dir / child
        if not child_path.is_file():
            fail(f"Missing included file: {child}")
        included = load_json(child_path, child)
        if "components" in included:
            entry = project_dir.name + ".mfproj"
            fail(
                "components must be listed in the application entry file "
                f"({entry}), not in {child}."
            )
        reject_included_capabilities(project_dir, child, stack | {relative})


def read_capabilities(project_dir: Path) -> list[str]:
    root = project_dir.resolve()
    if not root.is_dir():
        fail(f"Project directory does not exist: {project_dir}")
    entry_name = f"{root.name}.mfproj"
    entry = root / entry_name
    if not entry.is_file():
        fail(f"Missing {entry_name} in {root}.")
    data = load_json(entry, entry_name)
    reject_included_capabilities(root, entry_name, set())
    if "components" not in data:
        return []
    value = data["components"]
    if not isinstance(value, list):
        fail(f"{entry_name}: components must be an array of component names.")
    selected: list[str] = []
    for item in value:
        if not isinstance(item, str) or item not in CAPABILITIES:
            names = ", ".join(CAPABILITIES)
            fail(f"{entry_name}: unknown component {item!r}. Expected one of: {names}.")
        if item in selected:
            fail(f"{entry_name}: component {item!r} is listed more than once.")
        selected.append(item)
    return [name for name in CAPABILITIES if name in selected]


def quality_shadows(project_dir: Path) -> bool:
    root = project_dir.resolve()
    entry_name = f"{root.name}.mfproj"
    entry = root / entry_name
    data = load_json(entry, entry_name)
    application = data.get("application")
    if not isinstance(application, dict):
        return True
    quality = application.get("quality")
    if quality is None:
        return True
    if not isinstance(quality, dict):
        fail(f"{entry_name}: application.quality must be an object.")
    if "shadows" not in quality:
        return True
    value = quality["shadows"]
    if not isinstance(value, bool):
        fail(f"{entry_name}: application.quality.shadows must be a boolean.")
    return value


def read_player(project_dir: Path) -> dict | None:
    root = project_dir.resolve()
    entry_name = f"{root.name}.mfproj"
    data = load_json(root / entry_name, entry_name)
    player = data.get("player")
    if player is None:
        return None
    if not isinstance(player, dict):
        fail(f"{entry_name}: player must be an object.")
    scene = player.get("scene", "")
    if not isinstance(scene, str):
        fail(f"{entry_name}: player.scene must be a string.")
    for name in ("width", "height"):
        if name not in player:
            continue
        value = player[name]
        if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
            fail(f"{entry_name}: player.{name} must be a positive integer.")
    scenes = player.get("scenes")
    if scenes is not None:
        if not isinstance(scenes, list) or any(not isinstance(item, str) or item == "" for item in scenes):
            fail(f"{entry_name}: player.scenes must be an array of scene paths.")
        if scene not in scenes:
            fail(f"{entry_name}: player.scene must be in player.scenes.")
    grade = player.get("grade")
    if grade is not None:
        if not isinstance(grade, dict):
            fail(f"{entry_name}: player.grade must be an object.")
        contrast = grade.get("contrast", 1)
        saturate = grade.get("saturate", 1)
        brightness = grade.get("brightness", 0)
        if isinstance(contrast, bool) or not isinstance(contrast, (int, float)) or not contrast > 0:
            fail(f"{entry_name}: player.grade.contrast must be greater than 0.")
        if isinstance(saturate, bool) or not isinstance(saturate, (int, float)) or not saturate > 0:
            fail(f"{entry_name}: player.grade.saturate must be greater than 0.")
        if isinstance(brightness, bool) or not isinstance(brightness, (int, float)) or brightness < -1 or brightness > 1:
            fail(f"{entry_name}: player.grade.brightness must be from -1 through 1.")
    quality = player.get("quality")
    if quality is None:
        return player
    if not isinstance(quality, dict):
        fail(f"{entry_name}: player.quality must be an object.")
    if "shadows" in quality and not isinstance(quality["shadows"], bool):
        fail(f"{entry_name}: player.quality.shadows must be a boolean.")
    if "msaa" in quality:
        msaa = quality["msaa"]
        if isinstance(msaa, bool) or msaa not in (1, 2, 4):
            fail("msaa must be 1, 2, or 4.")
    if "grade" in quality and not isinstance(quality["grade"], bool):
        fail(f"{entry_name}: player.quality.grade must be a boolean.")
    return player


def write_text(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def header_text(capabilities: list[str]) -> str:
    lines = [
        "/* Generated from the application entry file. Do not edit. */",
        "#ifndef MARINO_CAPABILITIES_H",
        "#define MARINO_CAPABILITIES_H",
    ]
    for name in CAPABILITIES:
        enabled = 1 if name in capabilities else 0
        lines.append(f"#define MARINO_CAP_{name.upper()} {enabled}")
    lines.append("#endif")
    return "\n".join(lines) + "\n"


def cmake_text(capabilities: list[str]) -> str:
    lines = ["# Generated from the application entry file. Do not edit."]
    for name in CAPABILITIES:
        state = "ON" if name in capabilities else "OFF"
        lines.append(f"set(MARINO_CAP_{name.upper()} {state})")
    return "\n".join(lines) + "\n"


def lines_text(capabilities: list[str]) -> str:
    if not capabilities:
        return ""
    return "\n".join(capabilities) + "\n"


def kotlin_text(capabilities: list[str]) -> str:
    fields = []
    attaches = []
    methods = []
    connects = []
    if "crypto" in capabilities:
        fields.append("    val crypto = CryptoApi()")
        attaches.append("        crypto.attach(scope)")
        methods.append(
            "    fun encrypt(plaintext: Any?, password: Any?): Any = "
            "crypto.encrypt(plaintext, password)"
        )
        methods.append(
            "    fun decrypt(ciphertext: Any?, password: Any?): Any = "
            "crypto.decrypt(ciphertext, password)"
        )
    if "file" in capabilities:
        fields.append("    val file = FileApi(activity)")
        attaches.append("        file.attach(scope)")
    if "graphics" in capabilities:
        fields.append("    val graphics = GraphicsApi(activity)")
        attaches.append("        graphics.attach(scope)")
        connects.append("        activity.attachGraphics(graphics)")
    if "http" in capabilities:
        fields.append("    val http = HttpClientApi()")
        attaches.append("        http.attach(scope)")
    if "oauth" in capabilities:
        fields.append("    val oauth = OauthApi(activity)")
        attaches.append("        oauth.attach(scope)")
        connects.append("        activity.attachOauth(oauth)")
    if "sound" in capabilities:
        fields.append("    val sound = SoundApi()")
    if "net" in capabilities:
        fields.append("    val net = NetApi()")
        attaches.append("        net.attach(scope)")
    if "accelerometer" in capabilities:
        fields.append("    val accelerometer = AccelerometerApi(activity)")
        attaches.append("        accelerometer.attach(scope)")
        attaches.append("        input.attachSensor { accelerometer.sample() }")
        connects.append("        activity.attachAccelerometer(accelerometer)")
    if "ads" in capabilities:
        fields.append("    val ads = AdsApi(activity)")
        connects.append("        activity.attachAds(ads)")
    if "workspace" in capabilities:
        fields.append("    val workspace = WorkspaceApi(activity)")
        attaches.append("        workspace.attach(scope)")
    graphics_enabled = "true" if "graphics" in capabilities else "false"
    body = [
        "// Generated from the application entry file. Do not edit.",
        "package org.marino.starter",
        "",
        "import org.mozilla.javascript.Scriptable",
        "",
        "internal object MarinoCapabilities {",
        f"    const val graphics = {graphics_enabled}",
        "}",
        "",
        "internal class EnabledNativeApi(activity: MainActivity) : NativeApi(activity) {",
    ]
    if fields:
        body.append("\n".join(fields))
        body.append("")
    if methods:
        body.append("\n".join(methods))
        body.append("")
    body.append("    override fun attach(scope: Scriptable) {")
    body.append("        super.attach(scope)")
    body.extend(attaches)
    body.append("    }")
    body.append("")
    body.append("    @Suppress(\"UNUSED_PARAMETER\")")
    body.append("    internal fun connect(activity: MainActivity) {")
    body.extend(connects)
    body.append("    }")
    body.append("}")
    body.append("")
    return "\n".join(body)


def web_module_text(capabilities: list[str]) -> str:
    imports = []
    statements = []
    if "crypto" in capabilities:
        imports.append('import { CryptoApi } from "./crypto-api.js";')
        statements.extend([
            "  const cryptoInstance = new CryptoApi();",
            "  Object.defineProperty(api, \"crypto\", {",
            "    value: cryptoInstance,",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
            "  api.encrypt = (plaintext, password) => cryptoInstance.encrypt(plaintext, password);",
            "  api.decrypt = (ciphertext, password) => cryptoInstance.decrypt(ciphertext, password);",
        ])
    if "file" in capabilities:
        imports.append('import { FileApi } from "./file-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"file\", {",
            "    value: new FileApi(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "graphics" in capabilities:
        imports.append('import { GraphicsApi } from "./graphics-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"graphics\", {",
            "    value: new GraphicsApi(api.resources),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "http" in capabilities:
        imports.append('import { HttpClient } from "./http-client.js";')
        statements.extend([
            "  Object.defineProperty(api, \"http\", {",
            "    value: new HttpClient(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "oauth" in capabilities:
        imports.append('import { OauthBrowser } from "./oauth-browser.js";')
        statements.extend([
            "  Object.defineProperty(api, \"oauth\", {",
            "    value: new OauthBrowser(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "sound" in capabilities:
        imports.append('import { SoundApi } from "./sound-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"sound\", {",
            "    value: new SoundApi(api.resources),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "net" in capabilities:
        imports.append('import { NetApi } from "./net-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"net\", {",
            "    value: new NetApi(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "accelerometer" in capabilities:
        imports.append('import { AccelerometerApi } from "./accelerometer-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"accelerometer\", {",
            "    value: new AccelerometerApi(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "ads" in capabilities:
        imports.append('import { AdsApi } from "./ads-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"ads\", {",
            "    value: new AdsApi(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    if "workspace" in capabilities:
        imports.append('import { WorkspaceApi } from "./workspace-api.js";')
        statements.extend([
            "  Object.defineProperty(api, \"workspace\", {",
            "    value: new WorkspaceApi(),",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ])
    names = ", ".join(json.dumps(name) for name in capabilities)
    lines = ["// Generated from the application entry file. Do not edit."]
    lines.extend(imports)
    if imports:
        lines.append("")
    lines.append(f"export const enabledCapabilities = [{names}];")
    lines.append("")
    lines.append("export function installCapabilities(api) {")
    lines.extend(statements)
    lines.append("}")
    lines.append("")
    return "\n".join(lines)


def apply_web_dir(directory: Path, capabilities: list[str]) -> None:
    source_web = Path(__file__).resolve().parent.parent / "platform" / "web"
    if directory.resolve() == source_web.resolve():
        fail("--web-dir must be the build output, not platform/web.")
    enabled = {WEB_FILES[name] for name in capabilities}
    for filename in WEB_FILES.values():
        path = directory / filename
        if filename not in enabled and path.is_file():
            path.unlink()
    write_text(directory / "capability-modules.js", web_module_text(capabilities))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-dir", required=True, type=Path)
    parser.add_argument("--lines", type=Path, help="Write one capability name per line.")
    parser.add_argument("--header", type=Path, help="Write the C capability header.")
    parser.add_argument("--cmake", type=Path, help="Write CMake set() commands.")
    parser.add_argument("--kotlin", type=Path, help="Write EnabledNativeApi.kt.")
    parser.add_argument(
        "--web-dir",
        type=Path,
        help="Write capability-modules.js and remove web modules that are not listed.",
    )
    args = parser.parse_args()
    capabilities = read_capabilities(args.project_dir)
    quality_shadows(args.project_dir)
    read_player(args.project_dir)
    wrote = False
    if args.lines is not None:
        write_text(args.lines, lines_text(capabilities))
        wrote = True
    if args.header is not None:
        write_text(args.header, header_text(capabilities))
        wrote = True
    if args.cmake is not None:
        write_text(args.cmake, cmake_text(capabilities))
        wrote = True
    if args.kotlin is not None:
        write_text(args.kotlin, kotlin_text(capabilities))
        wrote = True
    if args.web_dir is not None:
        apply_web_dir(args.web_dir, capabilities)
        wrote = True
    if not wrote:
        sys.stdout.write(lines_text(capabilities))


if __name__ == "__main__":
    main()
