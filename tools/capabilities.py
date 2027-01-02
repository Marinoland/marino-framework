#!/usr/bin/env python3
"""Read native components from a Marino Framework application entry file.

The entry file is <project>/<project>.mfproj. A component is compiled into the
application only when that file lists it. Included files cannot list
components.
"""

import argparse
import json
import re
import shutil
import sys
from pathlib import Path

CAPABILITIES = (
    "accelerometer",
    "ads",
    "audio-core",
    "crypto",
    "file",
    "file-picker",
    "graphics",
    "graphics-assets",
    "graphics-audio",
    "graphics-fx",
    "graphics-motion",
    "graphics-physics2d",
    "graphics-physics3d",
    "graphics-snapshot",
    "graphics-tilemap",
    "graphics-ui",
    "http",
    "oauth",
    "sound",
    "workspace",
    "workspace-core",
    "workspace-editor",
    "workspace-transport",
    "net",
)
WEB_FILES = {
    "accelerometer": "accelerometer-api.js",
    "ads": "ads-api.js",
    "audio-core": "sound-mixer.js",
    "crypto": "crypto-api.js",
    "file": "file-api.js",
    "file-picker": "file-picker.js",
    "graphics": "graphics-api.js",
    "graphics-assets": "graphics-assets.js",
    "graphics-audio": "graphics-audio.js",
    "graphics-fx": "graphics-fx.js",
    "graphics-motion": "graphics-motion.js",
    "graphics-physics2d": "graphics-physics2d.js",
    "graphics-physics3d": "graphics-physics3d.js",
    "graphics-snapshot": "graphics-snapshot.js",
    "graphics-tilemap": "graphics-tilemap.js",
    "graphics-ui": "graphics-ui.js",
    "http": "http-client.js",
    "oauth": "oauth-browser.js",
    "sound": "sound-api.js",
    "workspace": "workspace-api.js",
    "workspace-core": "workspace-core.js",
    "workspace-editor": "workspace-editor.js",
    "workspace-transport": "workspace-transport.js",
    "net": "net-api.js",
}
WEB_PAGE = "index.html"
GENERATED_WEB_MODULE = "capability-modules.js"
WEB_SCHEMA = "graphics-components.json"
OPTIONAL_WEB_IMPORTS = {
    "file-picker": 'import "./file-picker.js";',
    "graphics-assets": 'import "./graphics-assets.js";',
    "graphics-fx": 'import "./graphics-fx.js";',
    "graphics-motion": 'import "./graphics-motion.js";',
    "graphics-physics2d": 'import "./graphics-physics2d.js";',
    "graphics-physics3d": 'import "./graphics-physics3d.js";',
    "graphics-snapshot": 'import "./graphics-snapshot.js";',
    "graphics-tilemap": 'import "./graphics-tilemap.js";',
    "workspace-core": 'import "./workspace-core.js";',
    "workspace-editor": 'import "./workspace-editor.js";',
    "workspace-transport": 'import "./workspace-transport.js";',
}
# Side-effect imports of optional units. world-model.js also rewrites the schema path.
STRIP_WEB_FILES = ("world-model.js", "file-api.js", "workspace-api.js")
# Source units selected when graphics and the named component are both on.
# A graphics build that excludes the name compiles none of that component's units.
# Camera and sprite projection stays on graphics; these lists are the optional units.
COMPONENT_UNITS = {
    "graphics-assets": {
        "linux": ["graphics_mesh_assets.inc"],
        "windows": ["GraphicsMeshAssets.cs", "GraphicsMaterials.cs"],
        "android": ["GraphicsAssets.kt"],
        "web": ["graphics-assets.js"],
    },
    "graphics-snapshot": {
        "linux": ["graphics_snapshot.inc"],
        "windows": ["GraphicsPool.cs", "GraphicsSnapshot.cs"],
        "android": ["GraphicsSnapshot.kt"],
        "web": ["graphics-snapshot.js"],
    },
    "file": {
        "linux": ["file_client.c"],
        "windows": ["FileApi.cs"],
        "android": ["FileApi.kt"],
        "web": ["file-api.js", "file-hooks.js"],
    },
    "file-picker": {
        "linux": [],
        "windows": ["FilePicker.cs"],
        "android": ["FilePicker.kt"],
        "web": ["file-picker.js"],
    },
    "workspace": {
        "linux": ["workspace_client.c"],
        "windows": ["WorkspaceApi.cs"],
        "android": ["WorkspaceApi.kt"],
        "web": ["workspace-api.js", "workspace-hooks.js"],
    },
    "workspace-core": {
        "linux": [],
        "windows": ["WorkspaceCore.cs"],
        "android": ["WorkspaceCore.kt"],
        "web": ["workspace-core.js"],
    },
    "workspace-editor": {
        "linux": [],
        "windows": ["WorkspaceEditor.cs"],
        "android": ["WorkspaceEditor.kt"],
        "web": ["workspace-editor.js"],
    },
    "workspace-transport": {
        "linux": [],
        "windows": ["WorkspaceTransport.cs"],
        "android": ["WorkspaceTransport.kt"],
        "web": ["workspace-transport.js"],
    },
}
# Linux children share the parent translation unit. The named macro must guard
# that child's entry points inside the parent file.
LINUX_UNIT_GUARDS = {
    "file-picker": ("file_client.c", "MARINO_CAP_FILE_PICKER"),
    "workspace-core": ("workspace_client.c", "MARINO_CAP_WORKSPACE_CORE"),
    "workspace-editor": ("workspace_client.c", "MARINO_CAP_WORKSPACE_EDITOR"),
    "workspace-transport": ("workspace_client.c", "MARINO_CAP_WORKSPACE_TRANSPORT"),
}
# A child unit is compiled only when its parent is selected too.
# Linux file and workspace children share the parent .c file and are gated by
# MARINO_CAP_* macros inside it. The matrix check treats that shared file as
# the parent's unit and requires the child's macro guard.
UNIT_PARENTS = {
    "file-picker": "file",
    "graphics-assets": "graphics",
    "graphics-fx": "graphics",
    "graphics-motion": "graphics",
    "graphics-physics2d": "graphics",
    "graphics-physics3d": "graphics",
    "graphics-snapshot": "graphics",
    "graphics-tilemap": "graphics",
    "workspace-core": "workspace",
    "workspace-editor": "workspace",
    "workspace-transport": "workspace",
}
SPEC_RE = re.compile(r"""(?:\bfrom|\bimport)\s*(?:\(\s*)?["']([^"']+)["']""")
HTML_REF_RE = re.compile(r"""\b(?:src|href)\s*=\s*["']([^"']+)["']""", re.I)
CSS_URL_RE = re.compile(r"""url\(\s*["']?([^"')]+)["']?\s*\)""", re.I)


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
    excluded: list[str] = []
    for item in value:
        if isinstance(item, str) and item.startswith("-"):
            name = item[1:]
            if name not in CAPABILITIES:
                names = ", ".join(CAPABILITIES)
                fail(f"{entry_name}: unknown component {item!r}. Expected one of: {names}.")
            if name in excluded:
                fail(f"{entry_name}: component {item!r} is listed more than once.")
            if name in selected:
                fail(f"{entry_name}: component {name!r} is both listed and excluded.")
            excluded.append(name)
            continue
        if not isinstance(item, str) or item not in CAPABILITIES:
            names = ", ".join(CAPABILITIES)
            fail(f"{entry_name}: unknown component {item!r}. Expected one of: {names}.")
        if item in selected:
            fail(f"{entry_name}: component {item!r} is listed more than once.")
        if item in excluded:
            fail(f"{entry_name}: component {item!r} is both listed and excluded.")
        selected.append(item)

    def imply(name: str) -> None:
        if name not in selected and name not in excluded:
            selected.append(name)

    if "graphics" in selected:
        imply("graphics-assets")
        imply("graphics-audio")
        imply("graphics-fx")
        imply("graphics-motion")
        imply("graphics-physics2d")
        imply("graphics-physics3d")
        imply("graphics-snapshot")
        imply("graphics-tilemap")
        imply("graphics-ui")
    if ("sound" in selected or "graphics-audio" in selected) and "audio-core" not in excluded:
        imply("audio-core")
    if "workspace" in selected:
        imply("workspace-core")
        imply("workspace-editor")
        imply("workspace-transport")
    return [name for name in CAPABILITIES if name in selected]


def cap_symbol(name: str) -> str:
    return name.upper().replace("-", "_")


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
        lines.append(f"#define MARINO_CAP_{cap_symbol(name)} {enabled}")
    lines.append("#endif")
    return "\n".join(lines) + "\n"


def cmake_text(capabilities: list[str]) -> str:
    lines = ["# Generated from the application entry file. Do not edit."]
    for name in CAPABILITIES:
        state = "ON" if name in capabilities else "OFF"
        lines.append(f"set(MARINO_CAP_{cap_symbol(name)} {state})")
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
    if "file" in capabilities and "file-picker" in capabilities:
        fields.append("    private val filePicker = installFilePicker()")
    if "graphics-ui" in capabilities:
        connects.append("        GraphicsUi.install()")
    if "graphics" in capabilities and "graphics-assets" in capabilities:
        fields.append("    private val graphicsAssets = installGraphicsAssets()")
    if "graphics" in capabilities and "graphics-fx" in capabilities:
        fields.append("    private val graphicsFx = installGraphicsFx()")
    if "graphics" in capabilities and "graphics-motion" in capabilities:
        fields.append("    private val graphicsMotion = installGraphicsMotion()")
    if "graphics" in capabilities and "graphics-physics2d" in capabilities:
        fields.append("    private val graphicsPhysics2d = installGraphicsPhysics2d()")
    if "graphics" in capabilities and "graphics-physics3d" in capabilities:
        fields.append("    private val graphicsPhysics3d = installGraphicsPhysics3d()")
    if "graphics" in capabilities and "graphics-snapshot" in capabilities:
        fields.append("    private val graphicsSnapshot = installGraphicsSnapshot()")
    if "graphics" in capabilities and "graphics-tilemap" in capabilities:
        fields.append("    private val graphicsTilemap = installGraphicsTilemap()")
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
    if "workspace" in capabilities and "workspace-core" in capabilities:
        fields.append("    private val workspaceCore = installWorkspaceCore()")
    if "workspace" in capabilities and "workspace-editor" in capabilities:
        fields.append("    private val workspaceEditor = installWorkspaceEditor()")
    if "workspace" in capabilities and "workspace-transport" in capabilities:
        fields.append("    private val workspaceTransport = installWorkspaceTransport()")
    if "workspace" in capabilities:
        fields.append("    val workspace = WorkspaceApi(activity)")
        attaches.append("        workspace.attach(scope)")
    if "workspace" in capabilities and "graphics" in capabilities:
        fields.append("    val playRealm = PlayRealmApi(activity, graphics)")
    graphics_enabled = "true" if "graphics" in capabilities else "false"
    graphics_ui_enabled = "true" if "graphics-ui" in capabilities else "false"
    body = [
        "// Generated from the application entry file. Do not edit.",
        "package com.marinoland.framework",
        "",
        "import org.mozilla.javascript.Scriptable",
        "",
        "internal object MarinoCapabilities {",
        f"    const val graphics = {graphics_enabled}",
        f"    const val graphicsUi = {graphics_ui_enabled}",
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
    if "graphics-audio" in capabilities:
        imports.append('import "./graphics-audio.js";')
    if "graphics-ui" in capabilities:
        imports.append('import "./graphics-ui.js";')
    if "graphics" in capabilities:
        imports.append('import { GraphicsApi } from "./graphics-api.js";')
        graphics_mixer = "soundInstance.mixer" if "sound" in capabilities else "null"
        statements.extend([
            "  Object.defineProperty(api, \"graphics\", {",
            f"    value: new GraphicsApi(api.resources, {graphics_mixer}),",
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
        sound_statements = [
            "  const soundInstance = new SoundApi(api.resources);",
            "  Object.defineProperty(api, \"sound\", {",
            "    value: soundInstance,",
            "    writable: false,",
            "    enumerable: true,",
            "  });",
        ]
        if "graphics" in capabilities:
            statements[0:0] = sound_statements
        else:
            statements.extend(sound_statements)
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


def web_source_dir() -> Path:
    return Path(__file__).resolve().parent.parent / "platform" / "web"


def web_schema_source() -> Path:
    return Path(__file__).resolve().parent.parent / WEB_SCHEMA


def excluded_web_output(name: str) -> bool:
    return (
        name == "server.js"
        or name == "world-fixture.js"
        or name.endswith(".test.js")
        or name == "fixtures"
        or name.startswith("fixtures/")
    )


def normalize_web_spec(importer: str, spec: str) -> str:
    spec = spec.replace("\\", "/")
    if spec == WEB_SCHEMA or spec.endswith("/" + WEB_SCHEMA):
        return WEB_SCHEMA
    parts: list[str] = []
    parent = Path(importer).parent
    if str(parent) not in ("", "."):
        parts.extend(parent.parts)
    for segment in spec.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            if not parts:
                fail(f"{importer} import escapes platform/web: {spec}")
            parts.pop()
        else:
            parts.append(segment)
    if not parts:
        fail(f"{importer} import is empty: {spec}")
    return "/".join(parts)


def local_web_reference(value: str) -> bool:
    if value.startswith(("#", "//")):
        return False
    return ":" not in value.split("/")[0]


def strip_physics_imports(text: str, capabilities: list[str]) -> str:
    kept = []
    for line in text.splitlines(keepends=True):
        sentence = line.strip()
        if any(sentence == spec and name not in capabilities for name, spec in OPTIONAL_WEB_IMPORTS.items()):
            continue
        kept.append(line)
    return "".join(kept)


def references_in(name: str, text: str) -> list[str]:
    if name.endswith(".js"):
        specs = [spec for spec in SPEC_RE.findall(text) if spec.startswith(".")]
    elif name.endswith(".html"):
        specs = [spec for spec in HTML_REF_RE.findall(text) if local_web_reference(spec)]
    elif name.endswith(".css"):
        specs = [spec for spec in CSS_URL_RE.findall(text) if local_web_reference(spec)]
    else:
        return []
    return [normalize_web_spec(name, spec) for spec in specs]


def reachable_web_files(capabilities: list[str]) -> set[str]:
    """Files the page reaches from index.html for the selected components.

    Tests, fixtures, world-fixture.js, server.js, and modules that nothing in
    that chain imports are left out. capability-modules.js is generated later.
    """
    source = web_source_dir()
    keep: set[str] = set()
    queue = [WEB_PAGE]
    seen: set[str] = set()
    while queue:
        name = queue.pop()
        if name in seen:
            continue
        seen.add(name)
        if excluded_web_output(name):
            fail(f"Web runtime reaches a file the build must not ship: {name}")
        if name == GENERATED_WEB_MODULE:
            for capability in capabilities:
                queue.append(WEB_FILES[capability])
            continue
        if name == WEB_SCHEMA:
            keep.add(name)
            continue
        path = source / name
        if not path.is_file():
            fail(f"Missing web file imported by the runtime: {name}")
        keep.add(name)
        text = path.read_text(encoding="utf-8")
        if name in STRIP_WEB_FILES:
            text = strip_physics_imports(text, capabilities)
        queue.extend(references_in(name, text))
    return keep


def apply_web_dir(directory: Path, capabilities: list[str]) -> None:
    source_web = web_source_dir()
    if directory.resolve() == source_web.resolve():
        fail("--web-dir must be the build output, not platform/web.")
    directory.mkdir(parents=True, exist_ok=True)
    keep = reachable_web_files(capabilities)
    fixtures = directory / "fixtures"
    if fixtures.exists():
        shutil.rmtree(fixtures)
    for path in source_web.iterdir():
        if not path.is_file():
            continue
        dest = directory / path.name
        if path.name not in keep and dest.is_file():
            dest.unlink()
    schema_out = directory / WEB_SCHEMA
    if WEB_SCHEMA not in keep and schema_out.is_file():
        schema_out.unlink()
    for name in sorted(keep):
        dest = directory / name
        if name == WEB_SCHEMA:
            shutil.copyfile(web_schema_source(), dest)
            continue
        source = source_web / name
        if name in STRIP_WEB_FILES:
            text = strip_physics_imports(source.read_text(encoding="utf-8"), capabilities)
            if name == "world-model.js":
                text = text.replace(
                    "../../graphics-components.json",
                    "./graphics-components.json",
                )
            dest.write_text(text, encoding="utf-8")
            continue
        shutil.copyfile(source, dest)
    write_text(directory / GENERATED_WEB_MODULE, web_module_text(capabilities))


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
        help="Copy the web files reached from index.html for the selected components.",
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
