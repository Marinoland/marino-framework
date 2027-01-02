#!/usr/bin/env python3
"""Embed project files as obfuscated bytes.

The transform is symmetric XOR obfuscation, not encryption. A reader with the
binary can still recover the bytes. It keeps the project files out of the
build directory and out of a plain `strings` dump.

KEY must match platform/web/resource-codec.js. Native decoders read the key
from the generated source, which this script emits.
"""

import argparse
import base64
import html
import json
import os
import re
import sys
from pathlib import Path

KEY = bytes((
    0x6F, 0xA3, 0x19, 0xC4, 0x57, 0xE8, 0x2B, 0x91,
    0xD0, 0x44, 0x7E, 0x13, 0xB6, 0x08, 0xF5, 0x6A,
))
EXTENSIONS = {".mfproj", ".ui", ".json", ".js", ".scene", ".component"}
IMAGE_EXTENSIONS = {".jpg", ".jpeg", ".png", ".gif"}
RESOURCE_EXTENSIONS = IMAGE_EXTENSIONS | {".wav"}
EXCLUDED_DIRS = {"build", "tests", "test"}
COLOR_PATTERN = re.compile(r"#[0-9A-Fa-f]{6}")


def is_excluded_script(relative_path: str) -> bool:
    normalized = relative_path.replace("\\", "/").strip("/")
    parts = normalized.split("/")
    for part in parts[:-1]:
        if part.lower() in EXCLUDED_DIRS:
            return True
    name = parts[-1].lower()
    return name.endswith(".test.js") or name.endswith(".spec.js")


def obfuscate(data: bytes) -> bytes:
    output = bytearray(len(data))
    for index, value in enumerate(data):
        mask = KEY[index % len(KEY)] ^ ((index * 13 + 7) & 0xFF)
        output[index] = value ^ mask
    return bytes(output)


def collect(project_dir: Path) -> list[tuple[str, bytes]]:
    root = project_dir.resolve()
    if not root.is_dir():
        raise SystemExit(f"Project directory does not exist: {project_dir}")
    found = []
    for directory, directories, filenames in os.walk(root):
        directories[:] = [
            name for name in directories
            if name.lower() not in EXCLUDED_DIRS
        ]
        for filename in filenames:
            path = Path(directory) / filename
            if path.is_symlink() or path.suffix.lower() not in EXTENSIONS:
                continue
            relative = path.relative_to(root).as_posix()
            if path.suffix.lower() == ".js" and is_excluded_script(relative):
                continue
            resolved = path.resolve()
            if root != resolved and root not in resolved.parents:
                continue
            found.append((relative, resolved.read_bytes()))
    entry_name = f"{root.name}.mfproj"
    if not any(name == entry_name for name, _contents in found):
        raise SystemExit(f"Missing entry file {entry_name} in {project_dir}")
    found.sort(key=lambda item: item[0])
    return found


def deep_merge(target: dict, source: dict) -> None:
    for key, value in source.items():
        if key == "includes" or key == "scripts":
            continue
        if isinstance(value, dict) and isinstance(target.get(key), dict):
            deep_merge(target[key], value)
        else:
            target[key] = value


def load_merged(root: Path, relative: str, stack: set[str]) -> dict:
    normalized = relative.replace("\\", "/").strip("/")
    if normalized in stack:
        raise SystemExit(f"Configuration include cycle at: {normalized}")
    path = root / normalized
    if not path.is_file():
        raise SystemExit(f"Missing included file: {normalized}")
    try:
        config = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        raise SystemExit(f"{normalized} is not valid JSON: {error}")
    if not isinstance(config, dict):
        raise SystemExit(f"{normalized} must contain a JSON object.")
    merged: dict = {}
    for include in config.get("includes", []):
        if not isinstance(include, str):
            raise SystemExit(f"Include path must be a string in {normalized}.")
        include = include.replace("\\", "/")
        parent = normalized.rpartition("/")[0]
        include_path = f"{parent}/{include}" if parent else include
        parts: list[str] = []
        for segment in include_path.split("/"):
            if segment in ("", "."):
                continue
            if segment == "..":
                if not parts:
                    raise SystemExit(f"Include path escapes the project: {include_path}")
                parts.pop()
            else:
                parts.append(segment)
        included = load_merged(root, "/".join(parts), stack | {normalized})
        deep_merge(merged, included)
    deep_merge(merged, {key: value for key, value in config.items() if key not in ("includes", "scripts")})
    return merged


def project_file(project_dir: Path, raw: object, label: str) -> Path:
    if not isinstance(raw, str) or not raw.strip():
        raise SystemExit(f"{label} must be a non-empty path inside the project.")
    relative = raw.strip().replace("\\", "/")
    if relative.startswith("/") or (len(relative) >= 2 and relative[1] == ":"):
        raise SystemExit(f"{label} must be a path inside the project.")
    parts: list[str] = []
    for segment in relative.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            raise SystemExit(f"{label} must stay inside the project.")
        parts.append(segment)
    if not parts:
        raise SystemExit(f"{label} must be a non-empty path inside the project.")
    path = project_dir.joinpath(*parts)
    if not path.is_file():
        raise SystemExit(f"{label} file not found: {'/'.join(parts)}")
    resolved = path.resolve()
    root = project_dir.resolve()
    if resolved != root and root not in resolved.parents:
        raise SystemExit(f"{label} must stay inside the project.")
    return path


def splash_image(project_dir: Path) -> tuple[str, bytes] | None:
    entry_name = f"{project_dir.name}.mfproj"
    if not (project_dir / entry_name).is_file():
        return None
    ui = load_merged(project_dir, entry_name, set()).get("ui")
    if not isinstance(ui, dict) or "splash" not in ui:
        return None
    splash = ui.get("splash")
    if not isinstance(splash, dict):
        raise SystemExit("splash must be an object.")
    if "duration" in splash:
        duration = splash.get("duration")
        if isinstance(duration, bool) or not isinstance(duration, int) or duration <= 0:
            raise SystemExit("splash.duration must be a positive integer.")
    color = splash.get("backgroundColor")
    if color is not None and (not isinstance(color, str) or COLOR_PATTERN.fullmatch(color) is None):
        raise SystemExit("splash.backgroundColor must be a #RRGGBB color.")
    path = project_file(project_dir, splash.get("image"), "splash.image")
    if path.suffix.lower() not in IMAGE_EXTENSIONS:
        raise SystemExit("splash.image must be a JPEG, PNG, or GIF file.")
    relative = path.resolve().relative_to(project_dir.resolve()).as_posix()
    return relative, path.read_bytes()


def listed_resources(project_dir: Path) -> list[tuple[str, bytes]]:
    entry_name = f"{project_dir.name}.mfproj"
    if not (project_dir / entry_name).is_file():
        return []
    resources = load_merged(project_dir, entry_name, set()).get("resources")
    if resources is None:
        return []
    if not isinstance(resources, list):
        raise SystemExit("resources must be an array of image paths.")
    found = []
    seen: set[str] = set()
    for raw in resources:
        path = project_file(project_dir, raw, "resources")
        if path.suffix.lower() not in RESOURCE_EXTENSIONS:
            raise SystemExit("resources must be JPEG, PNG, or GIF files, or a WAV file.")
        relative = path.resolve().relative_to(project_dir.resolve()).as_posix()
        if relative in seen:
            raise SystemExit(f"resources lists '{relative}' more than once.")
        seen.add(relative)
        found.append((relative, path.read_bytes()))
    return found


def add_embedded(files: list[tuple[str, bytes]], relative: str, data: bytes) -> None:
    if any(name == relative for name, _contents in files):
        return
    files.append((relative, data))


def with_splash(project_dir: Path, files: list[tuple[str, bytes]]) -> list[tuple[str, bytes]]:
    splash = splash_image(project_dir)
    if splash is not None:
        add_embedded(files, splash[0], splash[1])
    for relative, data in listed_resources(project_dir):
        add_embedded(files, relative, data)
    files.sort(key=lambda item: item[0])
    return files


def resolve_inside(base_dir: str, raw: str, label: str) -> str:
    if not isinstance(raw, str) or not raw.strip():
        raise SystemExit(f"{label} must be a non-empty path inside the project.")
    relative = raw.strip().replace("\\", "/")
    hash_at = relative.find("#")
    if hash_at >= 0:
        relative = relative[:hash_at]
    if relative.startswith("/") or (len(relative) >= 2 and relative[1] == ":"):
        raise SystemExit(f"{label} must stay inside the project.")
    combined = f"{base_dir}/{relative}" if base_dir else relative
    parts: list[str] = []
    for segment in combined.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            if not parts:
                raise SystemExit(f"{label} must stay inside the project.")
            parts.pop()
        else:
            parts.append(segment)
    if not parts:
        raise SystemExit(f"{label} must be a non-empty path inside the project.")
    return "/".join(parts)


def listed_scenes(files: list[tuple[str, bytes]]) -> set[str] | None:
    """Scene paths named by player.scenes. None means every scene stays."""
    for name, data in files:
        if "/" in name or not name.endswith(".mfproj"):
            continue
        try:
            document = json.loads(data.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            return None
        player = document.get("player") if isinstance(document, dict) else None
        if not isinstance(player, dict) or "scenes" not in player:
            return None
        scenes = player.get("scenes")
        if not isinstance(scenes, list) or not all(isinstance(item, str) for item in scenes):
            return None
        return set(scenes)
    return None


def with_reached(project_dir: Path, files: list[tuple[str, bytes]]) -> list[tuple[str, bytes]]:
    """Embed scene and component resources, including tilemap atlases."""
    root = project_dir.resolve()
    allowed = listed_scenes(files)
    if allowed is not None:
        files[:] = [
            item for item in files
            if not item[0].endswith(".scene") or item[0] in allowed
        ]
    by_name = {name: data for name, data in files}
    pending = [name for name in by_name if name.endswith(".scene") or name.endswith(".component")]
    seen: set[str] = set()

    def consider(relative: str, label: str, follow: bool) -> None:
        path = root.joinpath(*relative.split("/"))
        if not path.is_file():
            return
        resolved = path.resolve()
        if resolved != root and root not in resolved.parents:
            raise SystemExit(f"{label} must stay inside the project.")
        data = resolved.read_bytes()
        add_embedded(files, relative, data)
        by_name[relative] = data
        if follow and relative not in seen:
            pending.append(relative)
        for extra in (
            f"imported/{relative}",
            f"imported/{relative}.json",
            f"imported/{relative}.pcm",
        ):
            extra_path = root.joinpath(*extra.split("/"))
            if not extra_path.is_file():
                continue
            extra_resolved = extra_path.resolve()
            if extra_resolved != root and root not in extra_resolved.parents:
                raise SystemExit(f"{label} must stay inside the project.")
            add_embedded(files, extra, extra_resolved.read_bytes())

    def walk(node: object, base: str) -> None:
        if isinstance(node, dict):
            component = node.get("component")
            if isinstance(component, str):
                consider(resolve_inside(base, component, "component"), "component", True)
            image = node.get("image")
            if isinstance(image, str):
                consider(resolve_inside("", image, "image"), "image", False)
            material = node.get("material")
            if isinstance(material, str) and material:
                consider(resolve_inside("", material, "material"), "material", True)
            albedo = node.get("albedo")
            if ("shader" in node or current.endswith(".material.json")) and isinstance(albedo, str) and albedo:
                consider(resolve_inside("", albedo, "material albedo"), "material albedo", False)
            tileset = node.get("tileset")
            if node.get("type") == "tilemap" and isinstance(tileset, str) and tileset:
                consider(resolve_inside("", tileset, "tileset"), "tileset", True)
            clip = node.get("clip")
            if node.get("type") == "audio" and isinstance(clip, str) and clip.lower().endswith(".wav"):
                consider(resolve_inside("", clip, "audio clip"), "audio clip", False)
            font = node.get("font")
            if node.get("type") in ("text", "button") and isinstance(font, str) and font:
                font_path = resolve_inside("", font, "font")
                if font_path.lower().endswith(".json"):
                    consider(font_path, "font", False)
                    consider(font_path[:-5] + ".png", "font atlas", False)
                elif font_path.lower().endswith(".png"):
                    consider(font_path, "font atlas", False)
                    consider(font_path[:-4] + ".json", "font", False)
            atlas = node.get("atlas")
            if current.endswith((".tileset", ".tileset.json")) and isinstance(atlas, str) and atlas:
                consider(resolve_inside("", atlas, "atlas"), "atlas", False)
            for key in ("children", "objects", "components"):
                children = node.get(key)
                if isinstance(children, list):
                    for child in children:
                        walk(child, base)
        elif isinstance(node, list):
            for child in node:
                walk(child, base)

    while pending:
        current = pending.pop()
        if current in seen:
            continue
        seen.add(current)
        data = by_name.get(current)
        if data is None:
            continue
        try:
            document = json.loads(data.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as error:
            raise SystemExit(f"{current} is not valid JSON: {error}")
        walk(document, current.rpartition("/")[0])
    files.sort(key=lambda item: item[0])
    return files


def with_imported(project_dir: Path, files: list[tuple[str, bytes]]) -> list[tuple[str, bytes]]:
    root = project_dir.resolve()
    imported = root / "imported"
    if not imported.is_dir():
        return files
    for directory, dirnames, filenames in os.walk(imported):
        dirnames[:] = [name for name in dirnames if name.lower() not in EXCLUDED_DIRS]
        for filename in filenames:
            path = Path(directory) / filename
            if path.is_symlink():
                continue
            resolved = path.resolve()
            if resolved != root and root not in resolved.parents:
                continue
            add_embedded(files, resolved.relative_to(root).as_posix(), resolved.read_bytes())
    files.sort(key=lambda item: item[0])
    return files


def quote(value: str) -> str:
    escaped = value.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"'


def format_hex(data: bytes, indent: str, per_line: int = 12) -> str:
    if not data:
        return ""
    lines = []
    for start in range(0, len(data), per_line):
        chunk = ", ".join(f"0x{byte:02x}" for byte in data[start:start + per_line])
        lines.append(f"{indent}{chunk}")
    return ",\n".join(lines)


def kotlin_literal(value: int) -> str:
    if value > 127:
        return f"0x{value:02x}.toByte()"
    return f"0x{value:02x}"


def format_kotlin(data: bytes, indent: str, per_line: int = 12) -> str:
    if not data:
        return ""
    lines = []
    for start in range(0, len(data), per_line):
        chunk = ", ".join(kotlin_literal(byte) for byte in data[start:start + per_line])
        lines.append(f"{indent}{chunk}")
    return ",\n".join(lines)


def emit_c(files: list[tuple[str, bytes]]) -> str:
    parts = [
        "/* Generated by tools/embed_resources.py. Do not edit. */\n",
        '#include "embedded_resources.h"\n\n',
        "const unsigned char marino_embedded_key[16] = {\n",
        format_hex(KEY, "    "),
        "\n};\n\n",
    ]
    entries = []
    for index, (name, contents) in enumerate(files):
        encoded = obfuscate(contents)
        symbol = f"marino_resource_{index}"
        if encoded:
            parts.append(f"static const unsigned char {symbol}[] = {{\n")
            parts.append(format_hex(encoded, "    "))
            parts.append("\n};\n\n")
            entries.append(
                f'    {{ {quote(name)}, {symbol}, sizeof {symbol} }}')
        else:
            parts.append(f"static const unsigned char {symbol}[1] = {{ 0 }};\n\n")
            entries.append(f'    {{ {quote(name)}, {symbol}, 0 }}')
    parts.append("const MarinoEmbeddedResource marino_embedded_resources[] = {\n")
    parts.append(",\n".join(entries))
    parts.append(",\n    { NULL, NULL, 0 }\n};\n")
    return "".join(parts)


def emit_csharp(files: list[tuple[str, bytes]], project_name: str) -> str:
    parts = [
        "// Generated by tools/embed_resources.py. Do not edit.\n",
        "using System.Collections.Generic;\n\n",
        "namespace Marino.Windows;\n\n",
        "internal static class EmbeddedResourceData\n{\n",
        f"    internal const string ProjectName = {quote(project_name)};\n\n",
        "    internal static readonly byte[] Key = new byte[]\n    {\n",
        format_hex(KEY, "        "),
        "\n    };\n\n",
        "    internal static readonly Dictionary<string, byte[]> Files =\n",
        "        new Dictionary<string, byte[]>(System.StringComparer.Ordinal)\n        {\n",
    ]
    for name, contents in files:
        encoded = obfuscate(contents)
        parts.append(f"            [{quote(name)}] = new byte[]\n")
        if encoded:
            parts.append("            {\n")
            parts.append(format_hex(encoded, "                "))
            parts.append("\n            },\n")
        else:
            parts.append("            { },\n")
    parts.append("        };\n}\n")
    return "".join(parts)


def emit_kotlin(files: list[tuple[str, bytes]]) -> str:
    parts = [
        "// Generated by tools/embed_resources.py. Do not edit.\n",
        "package com.marinoland.framework\n\n",
        "import android.util.Base64\n\n",
        "internal object EmbeddedResourceData {\n",
        "    val key: ByteArray = byteArrayOf(\n",
        format_kotlin(KEY, "        "),
        "\n    )\n\n",
        "    val files: Map<String, ByteArray> by lazy {\n",
        "        mapOf(\n",
    ]
    for name, contents in files:
        encoded = obfuscate(contents)
        b64 = base64.b64encode(encoded).decode("ascii")
        parts.append(
            f"            {quote(name)} to Base64.decode({quote(b64)}, Base64.DEFAULT),\n"
        )
    parts.append("        )\n    }\n}\n")
    return "".join(parts)


def emit_json(files: list[tuple[str, bytes]], project_name: str) -> str:
    entry = f"{project_name}.mfproj"
    if not any(name == entry for name, _contents in files):
        raise SystemExit(f"Missing entry file {entry}")
    payload = {
        "entry": entry,
        "files": {
            name: base64.b64encode(obfuscate(contents)).decode("ascii")
            for name, contents in files
        },
    }
    return json.dumps(payload, separators=(",", ":"))


def emit_android_resource(files: list[tuple[str, bytes]], project_name: str) -> str:
    entry = f"{project_name}.mfproj"
    contents = {name: data for name, data in files}
    if entry not in contents:
        raise SystemExit(f"Missing entry file {entry}")

    def load(path: str, stack: set[str]) -> dict:
        normalized = path.replace("\\", "/").strip("/")
        if normalized in stack:
            raise SystemExit(f"Configuration include cycle at: {normalized}")
        if normalized not in contents:
            raise SystemExit(f"Missing included file: {normalized}")
        config = json.loads(contents[normalized].decode("utf-8"))
        merged = {}
        for include in config.get("includes", []):
            include = str(include).replace("\\", "/")
            parent = normalized.rpartition("/")[0]
            include_path = f"{parent}/{include}" if parent else include
            parts = []
            for segment in include_path.split("/"):
                if segment in ("", "."):
                    continue
                if segment == "..":
                    if not parts:
                        raise SystemExit(
                            f"Include path escapes the project: {include_path}")
                    parts.pop()
                else:
                    parts.append(segment)
            included = load("/".join(parts), stack | {normalized})
            merged.update(included)
        merged.update({key: value for key, value in config.items()
                       if key != "includes"})
        return merged

    application = load(entry, set()).get("application")
    if not isinstance(application, dict):
        raise SystemExit(f"{entry} must contain an application object.")
    name = application.get("name")
    if not isinstance(name, str) or not name.strip():
        raise SystemExit(f"{entry} application.name must be a non-empty string.")
    escaped = html.escape(name.strip(), quote=True)
    return (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        "<resources>\n"
        f'    <string name="app_name">{escaped}</string>\n'
        "</resources>\n"
    )


def self_test() -> None:
    import tempfile
    sample = b'{"title":"Sample Title","id":"org.marino.sample"}'
    encoded = obfuscate(sample)
    if obfuscate(encoded) != sample:
        raise SystemExit("obfuscation is not symmetric")
    if sample in encoded or b"Sample Title" in encoded or b"org.marino.sample" in encoded:
        raise SystemExit("plaintext survived obfuscation")
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary) / "sample"
        root.mkdir()
        image = b"\xff\xd8splash-bytes"
        (root / "logo.jpg").write_bytes(image)
        (root / "unused.png").write_bytes(b"png")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
            "ui": {
                "splash": {
                    "image": "logo.jpg",
                    "duration": 1500,
                    "backgroundColor": "#101622",
                }
            },
        }), encoding="utf-8")
        files = with_splash(root, collect(root))
        names = [name for name, _contents in files]
        if names != ["logo.jpg", "sample.mfproj"]:
            raise SystemExit(f"splash image was not embedded alone: {names}")
        payload = json.loads(emit_json(files, "sample"))
        decoded = obfuscate(base64.b64decode(payload["files"]["logo.jpg"]))
        if decoded != image:
            raise SystemExit("splash image did not round-trip")
        (root / "sample.mfproj").write_text(
            json.dumps({"application": {"name": "Sample"}, "ui": {}}),
            encoding="utf-8")
        plain = [name for name, _contents in with_splash(root, collect(root))]
        if plain != ["sample.mfproj"]:
            raise SystemExit(f"image was embedded without a splash: {plain}")
        (root / "sample.mfproj").write_text(json.dumps({
            "ui": {"splash": {"image": "../logo.jpg"}}
        }), encoding="utf-8")
        try:
            with_splash(root, collect(root))
        except SystemExit as error:
            if "splash.image" not in str(error):
                raise
        else:
            raise SystemExit("splash path escape was accepted")
        (root / "hero.png").write_bytes(b"\x89PNG hero")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
            "resources": ["hero.png"],
        }), encoding="utf-8")
        listed = [name for name, _contents in with_splash(root, collect(root))]
        if listed != ["hero.png", "sample.mfproj"]:
            raise SystemExit(f"listed image was not embedded alone: {listed}")
        (root / "notes.txt").write_bytes(b"notes")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
            "resources": ["notes.txt"],
        }), encoding="utf-8")
        try:
            with_splash(root, collect(root))
        except SystemExit as error:
            if "JPEG, PNG, or GIF" not in str(error):
                raise
        else:
            raise SystemExit("a non-image resource was accepted")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
            "resources": ["hero.png", "hero.png"],
        }), encoding="utf-8")
        try:
            with_splash(root, collect(root))
        except SystemExit as error:
            if "more than once" not in str(error):
                raise
        else:
            raise SystemExit("a repeated resource was accepted")
        (root / "sample.mfproj").write_text(json.dumps({
            "resources": ["../logo.jpg"]
        }), encoding="utf-8")
        try:
            with_splash(root, collect(root))
        except SystemExit as error:
            if "resources" not in str(error):
                raise
        else:
            raise SystemExit("resource path escape was accepted")
        (root / "app.js").write_text("function app() {}\n", encoding="utf-8")
        (root / "app.test.js").write_text("throw new Error('test');\n", encoding="utf-8")
        (root / "app.spec.js").write_text("throw new Error('spec');\n", encoding="utf-8")
        (root / "tests").mkdir()
        (root / "tests" / "helper.js").write_text("throw new Error('tests');\n", encoding="utf-8")
        (root / "test").mkdir()
        (root / "test" / "unit.js").write_text("throw new Error('test dir');\n", encoding="utf-8")
        js_names = [name for name, _data in collect(root) if name.endswith(".js")]
        if js_names != ["app.js"]:
            raise SystemExit(f"test scripts were not excluded: {js_names}")
        (root / "assets").mkdir()
        (root / "assets" / "hero.png").write_bytes(b"\x89PNG hero")
        (root / "level.scene").write_text(json.dumps({
            "objects": [{
                "id": "pawn",
                "components": [{"type": "sprite", "image": "assets/hero.png"}],
            }],
        }), encoding="utf-8")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
        }), encoding="utf-8")
        reached = [name for name, _contents in with_reached(root, with_splash(root, collect(root)))]
        if "assets/hero.png" not in reached or "level.scene" not in reached:
            raise SystemExit(f"scene image was not embedded: {reached}")
        (root / "assets" / "tiles.png").write_bytes(b"\x89PNG tiles")
        (root / "ground.tileset.json").write_text(json.dumps({
            "atlas": "assets/tiles.png", "tiles": [{"id": 1, "frame": "grass", "solid": True}],
        }), encoding="utf-8")
        (root / "level.scene").write_text(json.dumps({
            "objects": [{"id": "map", "components": [{"type": "tilemap", "tileset": "ground.tileset.json"}]}],
        }), encoding="utf-8")
        reached = [name for name, _contents in with_reached(root, with_splash(root, collect(root)))]
        if "assets/tiles.png" not in reached:
            raise SystemExit(f"tileset atlas was not embedded: {reached}")
        (root / "assets" / "sound.wav").write_bytes(b"RIFF audio")
        (root / "level.scene").write_text(json.dumps({
            "objects": [{"id": "speaker", "components": [{"type": "audio", "clip": "assets/sound.wav"}]}],
        }), encoding="utf-8")
        reached = [name for name, _contents in with_reached(root, with_splash(root, collect(root)))]
        if "assets/sound.wav" not in reached:
            raise SystemExit(f"component audio was not embedded: {reached}")
        (root / "assets" / "ui.font.json").write_text(json.dumps({"glyphs": {}}), encoding="utf-8")
        (root / "assets" / "ui.font.png").write_bytes(b"font atlas")
        (root / "level.scene").write_text(json.dumps({
            "objects": [{"id": "label", "components": [{"type": "text", "font": "assets/ui.font.json"}]}],
        }), encoding="utf-8")
        reached = [name for name, _contents in with_reached(root, with_splash(root, collect(root)))]
        if "assets/ui.font.json" not in reached or "assets/ui.font.png" not in reached:
            raise SystemExit(f"component font was not embedded: {reached}")
        (root / "level.scene").write_text(json.dumps({
            "objects": [{"id": "pawn", "components": [{"type": "sprite", "image": "assets/hero.png"}]}],
        }), encoding="utf-8")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
            "resources": ["assets/hero.png"],
        }), encoding="utf-8")
        once = [name for name, _contents in with_reached(root, with_splash(root, collect(root)))]
        if once.count("assets/hero.png") != 1:
            raise SystemExit(f"scene image was embedded twice: {once}")
        (root / "extra.scene").write_text(json.dumps({"objects": []}), encoding="utf-8")
        (root / "secret.scene").write_text(json.dumps({"objects": []}), encoding="utf-8")
        (root / "sample.mfproj").write_text(json.dumps({
            "application": {"name": "Sample"},
            "player": {
                "scene": "level.scene",
                "scenes": ["level.scene", "extra.scene"],
            },
        }), encoding="utf-8")
        listed = [name for name, _contents in with_reached(root, with_splash(root, collect(root)))]
        if "level.scene" not in listed or "extra.scene" not in listed or "secret.scene" in listed:
            raise SystemExit(f"scene list was not applied: {listed}")
        (root / "level.scene").write_text(json.dumps({
            "objects": [{"id": "pawn", "image": "../hero.png"}],
        }), encoding="utf-8")
        try:
            with_reached(root, with_splash(root, collect(root)))
        except SystemExit as error:
            if "image must stay inside the project" not in str(error):
                raise
        else:
            raise SystemExit("scene image escape was accepted")
    print("embed_resources self-test passed")


def main() -> None:
    if "--self-test" in sys.argv:
        self_test()
        return

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--platform", required=True,
        choices=("c", "csharp", "kotlin", "json", "android"))
    parser.add_argument("--project-dir", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    project_dir = args.project_dir.resolve()
    from cook_assets import cook_project
    cook_project(project_dir)
    files = with_imported(
        project_dir,
        with_reached(project_dir, with_splash(project_dir, collect(project_dir))),
    )
    project_name = project_dir.name
    emitters = {
        "c": lambda: emit_c(files),
        "csharp": lambda: emit_csharp(files, project_name),
        "kotlin": lambda: emit_kotlin(files),
        "json": lambda: emit_json(files, project_name),
        "android": lambda: emit_android_resource(files, project_name),
    }
    rendered = emitters[args.platform]()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(rendered, encoding="utf-8")


if __name__ == "__main__":
    main()
