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
COLOR_PATTERN = re.compile(r"#[0-9A-Fa-f]{6}")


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
        directories[:] = [name for name in directories if name != "build"]
        for filename in filenames:
            path = Path(directory) / filename
            if path.is_symlink() or path.suffix.lower() not in EXTENSIONS:
                continue
            resolved = path.resolve()
            if root != resolved and root not in resolved.parents:
                continue
            found.append((path.relative_to(root).as_posix(), resolved.read_bytes()))
    entry_name = f"{root.name}.mfproj"
    if not any(name == entry_name for name, _contents in found):
        raise SystemExit(f"Missing entry file {entry_name} in {project_dir}")
    found.sort(key=lambda item: item[0])
    return found


def deep_merge(target: dict, source: dict) -> None:
    for key, value in source.items():
        if key == "includes":
            continue
        if key == "scripts" and isinstance(value, list):
            target_scripts = target.setdefault("scripts", [])
            if not isinstance(target_scripts, list):
                continue
            for script in value:
                if script not in target_scripts:
                    target_scripts.append(script)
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
    scripts = config.get("scripts", [])
    if scripts is not None and not isinstance(scripts, list):
        raise SystemExit(f"scripts must be an array in {normalized}")
    declared = []
    for script in scripts or []:
        if not isinstance(script, str) or not script.strip():
            raise SystemExit(f"scripts must contain non-empty paths in {normalized}")
        parent = normalized.rpartition("/")[0]
        script_path = f"{parent}/{script}" if parent else script
        parts = []
        for segment in script_path.replace("\\", "/").split("/"):
            if segment in ("", "."):
                continue
            if segment == "..":
                if not parts:
                    raise SystemExit(f"Script path escapes the project: {script_path}")
                parts.pop()
            else:
                parts.append(segment)
        resolved = "/".join(parts)
        if not resolved.lower().endswith(".js"):
            raise SystemExit(f"Script files must be relative .js paths in {normalized}")
        if resolved not in declared:
            declared.append(resolved)
        if not (root / resolved).is_file():
            raise SystemExit(f"Missing script file: {resolved}")
    if declared:
        existing = merged.setdefault("scripts", [])
        merged_scripts = []
        for script in declared:
            if script not in merged_scripts:
                merged_scripts.append(script)
        for script in existing:
            if script not in merged_scripts:
                merged_scripts.append(script)
        merged["scripts"] = merged_scripts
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
        "package org.marino.starter\n\n",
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
    files = with_splash(project_dir, collect(project_dir))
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
