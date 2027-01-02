#!/usr/bin/env python3
"""Cook asset import files into imported/ before embed.

Authors place <file>.import.json beside a source. This tool writes
imported/<path> and imported/index.json. Authors do not edit imported/.
"""

import argparse
import hashlib
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

EXCLUDED_DIRS = {"build", "tests", "test", "imported", "imported.tmp"}
TEXT_IMPORTERS = {"mesh", "font"}
READY_IMPORTERS = {"texture", "audio", "atlas", "font", "mesh", "heightmap"}
MESH_STATIC = "Mesh import supports static glTF meshes."
GLTF_WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
SKIN_LIMIT = 64
IDENTITY_BIND = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
GLTF_BYTES = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}


def fail(message: str) -> None:
    raise SystemExit(message)


def relative_of(root: Path, path: Path) -> str:
    return path.resolve().relative_to(root).as_posix()


def load_json(path: Path, label: str) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        fail(f"{label} is not valid JSON: {error}")
    if not isinstance(value, dict):
        fail(f"{label} must contain a JSON object.")
    return value


def project_relative(root: Path, base_file: Path, raw: object, label: str) -> str:
    if not isinstance(raw, str) or not raw.strip():
        fail(f"{label} must be a non-empty path inside the project.")
    relative = raw.strip().replace("\\", "/")
    if relative.startswith("/") or (len(relative) >= 2 and relative[1] == ":"):
        fail(f"{label} must stay inside the project.")
    parent = relative_of(root, base_file.parent)
    combined = f"{parent}/{relative}" if parent else relative
    parts: list[str] = []
    for segment in combined.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            if not parts:
                fail(f"{label} must stay inside the project.")
            parts.pop()
        else:
            parts.append(segment)
    if not parts:
        fail(f"{label} must be a non-empty path inside the project.")
    return "/".join(parts)


def read_project_file(root: Path, relative: str, label: str) -> bytes:
    path = root.joinpath(*relative.split("/"))
    if not path.is_file():
        fail(f"{label} '{relative}' was not found.")
    resolved = path.resolve()
    if resolved != root and root not in resolved.parents:
        fail(f"{label} must stay inside the project.")
    return resolved.read_bytes()


def png_chunk(tag: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_png(width: int, height: int, rgba: bytes) -> bytes:
    if len(rgba) != width * height * 4:
        fail("PNG size does not match its pixels.")
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(rgba[y * stride:(y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", zlib.compress(bytes(raw)))
        + png_chunk(b"IEND", b"")
    )


def paeth(left: int, up: int, up_left: int) -> int:
    estimate = left + up - up_left
    distance_left = abs(estimate - left)
    distance_up = abs(estimate - up)
    distance_up_left = abs(estimate - up_left)
    if distance_left <= distance_up and distance_left <= distance_up_left:
        return left
    if distance_up <= distance_up_left:
        return up
    return up_left


def read_png(data: bytes, label: str) -> tuple[int, int, bytes]:
    if len(data) < 8 or data[:8] != b"\x89PNG\r\n\x1a\n":
        fail(f"{label} is not a PNG.")
    offset = 8
    width = height = 0
    color = 0
    depth = 0
    interlace = 0
    compressed = b""
    while offset + 8 <= len(data):
        length = struct.unpack(">I", data[offset:offset + 4])[0]
        tag = data[offset + 4:offset + 8]
        start = offset + 8
        chunk = data[start:start + length]
        if len(chunk) != length:
            fail(f"{label} is not a PNG.")
        offset = start + length + 4
        if tag == b"IHDR":
            if length < 13:
                fail(f"{label} is not a PNG.")
            width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", chunk[:13])
        elif tag == b"IDAT":
            compressed += chunk
        elif tag == b"IEND":
            break
    if width < 1 or height < 1 or interlace != 0 or depth != 8 or color not in (0, 2, 4, 6):
        fail(f"{label} is not an 8-bit PNG.")
    channels = {0: 1, 2: 3, 4: 2, 6: 4}[color]
    try:
        raw = zlib.decompress(compressed)
    except zlib.error:
        fail(f"{label} is not a PNG.")
    stride = width * channels
    expected = height * (stride + 1)
    if len(raw) < expected:
        fail(f"{label} is not a PNG.")
    rows: list[bytearray] = []
    cursor = 0
    for _y in range(height):
        kind = raw[cursor]
        cursor += 1
        filt = raw[cursor:cursor + stride]
        cursor += stride
        if len(filt) != stride or kind > 4:
            fail(f"{label} is not a PNG.")
        row = bytearray(stride)
        prior = rows[-1] if rows else bytearray(stride)
        for index, value in enumerate(filt):
            left = row[index - channels] if index >= channels else 0
            up = prior[index]
            up_left = prior[index - channels] if index >= channels else 0
            if kind == 0:
                decoded = value
            elif kind == 1:
                decoded = value + left
            elif kind == 2:
                decoded = value + up
            elif kind == 3:
                decoded = value + ((left + up) // 2)
            else:
                decoded = value + paeth(left, up, up_left)
            row[index] = decoded & 0xFF
        rows.append(row)
    rgba = bytearray(width * height * 4)
    for y, row in enumerate(rows):
        for x in range(width):
            source = x * channels
            target = (y * width + x) * 4
            if color == 6:
                rgba[target:target + 4] = row[source:source + 4]
            elif color == 2:
                rgba[target:target + 3] = row[source:source + 3]
                rgba[target + 3] = 255
            elif color == 0:
                rgba[target:target + 3] = (row[source],) * 3
                rgba[target + 3] = 255
            else:
                rgba[target:target + 3] = (row[source],) * 3
                rgba[target + 3] = row[source + 1]
    return width, height, bytes(rgba)


def positive_number(value: object, message: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not (value > 0) or value != value:
        fail(message)
    return float(value)


def texture_settings(document: dict, source_label: str) -> dict:
    filtering = document.get("filter", "linear")
    if filtering not in ("linear", "nearest"):
        fail("filter must be linear or nearest.")
    wrap = document.get("wrap", "clamp")
    if wrap not in ("clamp", "repeat"):
        fail("wrap must be clamp or repeat.")
    pixels = document.get("pixelsPerUnit", 1)
    pixels_per_unit = positive_number(pixels, "pixelsPerUnit must be a positive number.")
    sprites = document.get("sprites", [])
    if not isinstance(sprites, list):
        fail("sprites must be an array.")
    return {
        "filter": filtering,
        "wrap": wrap,
        "pixelsPerUnit": pixels_per_unit,
        "sprites": sprites,
        "source": source_label,
    }


def sprite_records(sprites: list, width: int, height: int, source_label: str) -> list[dict]:
    records = []
    names: set[str] = set()
    for sprite in sprites:
        if not isinstance(sprite, dict) or not isinstance(sprite.get("name"), str) or sprite["name"] == "":
            fail("A sprite needs a name.")
        name = sprite["name"]
        if name in names:
            fail(f"Sprite '{name}' is listed twice.")
        names.add(name)
        try:
            x = int(sprite["x"])
            y = int(sprite["y"])
            sw = int(sprite["width"])
            sh = int(sprite["height"])
        except (KeyError, TypeError, ValueError):
            fail(f"Sprite '{name}' has a bad rectangle.")
        if sw <= 0 or sh <= 0 or x < 0 or y < 0 or x + sw > width or y + sh > height:
            fail(f"Sprite '{name}' is outside '{source_label}'.")
        pivot_x = sprite.get("pivotX", 0.5)
        pivot_y = sprite.get("pivotY", 0.5)
        if isinstance(pivot_x, bool) or not isinstance(pivot_x, (int, float)):
            fail("pivotX must be a number.")
        if isinstance(pivot_y, bool) or not isinstance(pivot_y, (int, float)):
            fail("pivotY must be a number.")
        records.append({
            "name": name,
            "u0": x / width,
            "v0": y / height,
            "u1": (x + sw) / width,
            "v1": (y + sh) / height,
            "pivotX": float(pivot_x),
            "pivotY": float(pivot_y),
            "x": x,
            "y": y,
            "width": sw,
            "height": sh,
        })
    return records


def cook_texture(root: Path, import_path: Path, document: dict, output_rel: str) -> tuple[dict, list[tuple[str, bytes]]]:
    source_rel = project_relative(root, import_path, document.get("source"), "Import source")
    source = read_project_file(root, source_rel, "Import source")
    settings = texture_settings(document, source_rel)
    if not source.startswith(b"\x89PNG"):
        fail(f"Import source '{source_rel}' is not a PNG.")
    width, height, _pixels = read_png(source, source_rel)
    sprites = sprite_records(settings["sprites"], width, height, source_rel)
    meta = {
        "width": width,
        "height": height,
        "filter": settings["filter"],
        "wrap": settings["wrap"],
        "pixelsPerUnit": settings["pixelsPerUnit"],
        "sprites": [
            {
                "name": sprite["name"],
                "u0": sprite["u0"],
                "v0": sprite["v0"],
                "u1": sprite["u1"],
                "v1": sprite["v1"],
                "pivotX": sprite["pivotX"],
                "pivotY": sprite["pivotY"],
            }
            for sprite in sprites
        ],
    }
    digest = hashlib.sha256(source + import_path.read_bytes()).hexdigest()
    entry = {
        "path": output_rel,
        "importer": "texture",
        "source": source_rel,
        "hash": digest,
    }
    files = [
        (output_rel, source),
        (output_rel + ".json", json.dumps(meta, indent=2).encode("utf-8") + b"\n"),
    ]
    return entry, files


def parse_wav(data: bytes, label: str) -> tuple[int, int, bytes]:
    if len(data) < 12 or data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        fail(f"Audio '{label}' must be PCM WAV.")
    offset = 12
    fmt = None
    samples = None
    while offset + 8 <= len(data):
        tag = data[offset:offset + 4]
        size = struct.unpack("<I", data[offset + 4:offset + 8])[0]
        payload = data[offset + 8:offset + 8 + size]
        if len(payload) != size:
            fail(f"Audio '{label}' must be PCM WAV.")
        if tag == b"fmt ":
            fmt = payload
        elif tag == b"data":
            samples = payload
        offset += 8 + size + (size & 1)
    if fmt is None or samples is None or len(fmt) < 16:
        fail(f"Audio '{label}' must be PCM WAV.")
    audio_format, channels, rate, _byte_rate, _block, bits = struct.unpack("<HHIIHH", fmt[:16])
    if audio_format != 1 or channels not in (1, 2) or rate <= 0 or bits not in (8, 16):
        fail(f"Audio '{label}' must be PCM WAV.")
    if bits == 16:
        if len(samples) % (channels * 2) != 0:
            fail(f"Audio '{label}' must be PCM WAV.")
        pcm = samples
        frames = len(samples) // (channels * 2)
    else:
        if len(samples) % channels != 0:
            fail(f"Audio '{label}' must be PCM WAV.")
        frames = len(samples) // channels
        converted = bytearray()
        for value in samples:
            sample = (value - 128) << 8
            converted.extend(struct.pack("<h", sample))
        pcm = bytes(converted)
    return rate, channels, pcm if frames == len(pcm) // (channels * 2) else pcm


def cook_audio(root: Path, import_path: Path, document: dict, output_rel: str) -> tuple[dict, list[tuple[str, bytes]]]:
    source_rel = project_relative(root, import_path, document.get("source"), "Import source")
    source = read_project_file(root, source_rel, "Import source")
    rate, channels, pcm = parse_wav(source, source_rel)
    frames = len(pcm) // (channels * 2)
    meta = {"rate": rate, "channels": channels, "frames": frames}
    pcm_rel = output_rel + ".pcm"
    digest = hashlib.sha256(source + import_path.read_bytes()).hexdigest()
    entry = {
        "path": pcm_rel,
        "importer": "audio",
        "source": source_rel,
        "hash": digest,
    }
    files = [
        (pcm_rel, pcm),
        (output_rel + ".json", json.dumps(meta, indent=2).encode("utf-8") + b"\n"),
    ]
    return entry, files


def shelf_pack(rects: list[dict], max_size: int, padding: int, label: str) -> tuple[int, int]:
    ordered = sorted(rects, key=lambda item: (-item["height"], -item["width"]))
    shelves: list[dict] = []
    for rect in ordered:
        placed = False
        for shelf in shelves:
            if shelf["x"] + rect["width"] <= max_size and rect["height"] <= shelf["height"]:
                rect["px"] = shelf["x"]
                rect["py"] = shelf["y"]
                shelf["x"] += rect["width"] + padding
                placed = True
                break
        if placed:
            continue
        y = 0 if not shelves else shelves[-1]["y"] + shelves[-1]["height"] + padding
        if rect["width"] > max_size or y + rect["height"] > max_size:
            fail(f"Atlas '{label}' does not fit in {max_size}.")
        rect["px"] = 0
        rect["py"] = y
        shelves.append({"x": rect["width"] + padding, "y": y, "height": rect["height"]})
    if not ordered:
        return 1, 1
    width = max(rect["px"] + rect["width"] for rect in ordered)
    height = max(rect["py"] + rect["height"] for rect in ordered)
    return width, height


def blit(canvas: bytearray, canvas_width: int, image: bytes, image_width: int, image_height: int,
         sx: int, sy: int, sw: int, sh: int, dx: int, dy: int) -> None:
    for row in range(sh):
        for col in range(sw):
            source = ((sy + row) * image_width + (sx + col)) * 4
            target = ((dy + row) * canvas_width + (dx + col)) * 4
            canvas[target:target + 4] = image[source:source + 4]


def texture_image(root: Path, import_dir: Path, raw: str) -> tuple[str, dict, bytes, int, int]:
    if raw.endswith(".import.json"):
        relative = project_relative(root, import_dir, raw, "textures")
        path = root.joinpath(*relative.split("/"))
        document = load_json(path, relative)
        if document.get("importer") != "texture":
            fail(f"Atlas texture '{relative}' must use the texture importer.")
        source_rel = project_relative(root, path, document.get("source"), "Import source")
        source = read_project_file(root, source_rel, "Import source")
        settings = texture_settings(document, source_rel)
    else:
        source_rel = project_relative(root, import_dir, raw, "textures")
        source = read_project_file(root, source_rel, "Import source")
        settings = texture_settings({}, source_rel)
        document = {}
    if not source.startswith(b"\x89PNG"):
        fail(f"Import source '{source_rel}' is not a PNG.")
    width, height, pixels = read_png(source, source_rel)
    settings["sprites"] = sprite_records(settings["sprites"], width, height, source_rel)
    settings["document"] = document
    return source_rel, settings, pixels, width, height


def cook_atlas(root: Path, import_path: Path, document: dict, output_rel: str) -> tuple[dict, list[tuple[str, bytes]]]:
    textures = document.get("textures")
    if not isinstance(textures, list) or not textures or not all(isinstance(item, str) for item in textures):
        fail("textures must be an array of paths.")
    max_size = document.get("maxSize", 2048)
    if isinstance(max_size, bool) or not isinstance(max_size, int) or max_size not in (256, 512, 1024, 2048, 4096):
        fail("maxSize must be a power of two from 256 to 4096.")
    padding = document.get("padding", 1)
    if isinstance(padding, bool) or not isinstance(padding, int) or padding < 0 or padding > 8:
        fail("padding must be an integer from 0 through 8.")
    label = relative_of(root, import_path)
    rects = []
    hashed = b""
    first_source = ""
    for raw in textures:
        source_rel, settings, pixels, width, height, = texture_image(root, import_path, raw)
        hashed += pixels
        if first_source == "":
            first_source = source_rel
        crops = settings["sprites"] or [{
            "name": Path(source_rel).stem,
            "x": 0,
            "y": 0,
            "width": width,
            "height": height,
            "pivotX": 0.5,
            "pivotY": 0.5,
        }]
        for sprite in crops:
            rects.append({
                "name": sprite["name"],
                "source": source_rel,
                "pixels": pixels,
                "imageWidth": width,
                "imageHeight": height,
                "x": sprite["x"],
                "y": sprite["y"],
                "width": sprite["width"],
                "height": sprite["height"],
                "pivotX": sprite.get("pivotX", 0.5),
                "pivotY": sprite.get("pivotY", 0.5),
                "filter": settings["filter"],
                "wrap": settings["wrap"],
            })
    names = [rect["name"] for rect in rects]
    if len(names) != len(set(names)):
        fail("Atlas sprite names must be unique.")
    canvas_width, canvas_height = shelf_pack(rects, max_size, padding, label)
    canvas = bytearray(canvas_width * canvas_height * 4)
    png_rel = output_rel if output_rel.endswith(".png") else output_rel + ".png"
    table = {}
    sprites = []
    for rect in rects:
        blit(
            canvas, canvas_width, rect["pixels"], rect["imageWidth"], rect["imageHeight"],
            rect["x"], rect["y"], rect["width"], rect["height"], rect["px"], rect["py"],
        )
        uv = {
            "u0": rect["px"] / canvas_width,
            "v0": rect["py"] / canvas_height,
            "u1": (rect["px"] + rect["width"]) / canvas_width,
            "v1": (rect["py"] + rect["height"]) / canvas_height,
        }
        record = {"name": rect["name"], **uv, "pivotX": rect["pivotX"], "pivotY": rect["pivotY"]}
        sprites.append(record)
        table[f"{rect['source']}#{rect['name']}"] = uv
        table[f"{png_rel}#{rect['name']}"] = uv
    meta = {
        "width": canvas_width,
        "height": canvas_height,
        "filter": "linear",
        "wrap": "clamp",
        "sprites": sprites,
        "table": table,
    }
    digest = hashlib.sha256(hashed + import_path.read_bytes()).hexdigest()
    entry = {
        "path": png_rel,
        "importer": "atlas",
        "source": first_source,
        "hash": digest,
    }
    json_rel = (output_rel if output_rel.endswith(".png") else png_rel) + ".json"
    files = [
        (png_rel, write_png(canvas_width, canvas_height, bytes(canvas))),
        (json_rel, json.dumps(meta, indent=2).encode("utf-8") + b"\n"),
    ]
    return entry, files


def cmap_format4(cmap: bytes, offset: int, code: int) -> int:
    if offset + 14 > len(cmap):
        return 1
    seg_count = struct.unpack(">H", cmap[offset + 6:offset + 8])[0] // 2
    end_at = offset + 14
    start_at = end_at + seg_count * 2 + 2
    delta_at = start_at + seg_count * 2
    id_at = delta_at + seg_count * 2
    if id_at + seg_count * 2 > len(cmap):
        return 1
    for index in range(seg_count):
        end = struct.unpack(">H", cmap[end_at + index * 2:end_at + index * 2 + 2])[0]
        if code > end:
            continue
        start = struct.unpack(">H", cmap[start_at + index * 2:start_at + index * 2 + 2])[0]
        if code < start:
            return 0
        delta = struct.unpack(">h", cmap[delta_at + index * 2:delta_at + index * 2 + 2])[0]
        span = struct.unpack(">H", cmap[id_at + index * 2:id_at + index * 2 + 2])[0]
        if span == 0:
            return (code + delta) & 0xFFFF
        pos = id_at + index * 2 + span + (code - start) * 2
        if pos + 2 > len(cmap):
            return 0
        glyph = struct.unpack(">H", cmap[pos:pos + 2])[0]
        if glyph == 0:
            return 0
        return (glyph + delta) & 0xFFFF
    return 0


def cmap_format12(cmap: bytes, offset: int, code: int) -> int:
    if offset + 16 > len(cmap):
        return 1
    groups = struct.unpack(">I", cmap[offset + 12:offset + 16])[0]
    for index in range(groups):
        base = offset + 16 + index * 12
        if base + 12 > len(cmap):
            return 1
        start, end, glyph = struct.unpack(">III", cmap[base:base + 12])
        if start <= code <= end:
            return glyph + (code - start)
    return 0


def cmap_glyph(data: bytes, code: int) -> int:
    if len(data) < 12:
        return 1
    tables = struct.unpack(">H", data[4:6])[0]
    cmap_off = None
    cmap_len = 0
    for index in range(tables):
        start = 12 + index * 16
        if start + 16 > len(data):
            return 1
        tag, _checksum, offset, length = struct.unpack(">4sIII", data[start:start + 16])
        if tag == b"cmap":
            cmap_off = offset
            cmap_len = length
            break
    if cmap_off is None or cmap_off + 4 > len(data):
        return 1
    cmap = data[cmap_off:cmap_off + cmap_len]
    count = struct.unpack(">H", cmap[2:4])[0]
    best = None
    rank = -1
    ranks = {(3, 10): 4, (0, 4): 3, (3, 1): 2, (0, 3): 1}
    for index in range(count):
        base = 4 + index * 8
        if base + 8 > len(cmap):
            return 1
        platform, encoding, offset = struct.unpack(">HHI", cmap[base:base + 8])
        score = ranks.get((platform, encoding), 0)
        if score > rank:
            rank = score
            best = offset
    if best is None or best + 2 > len(cmap):
        return 1
    fmt = struct.unpack(">H", cmap[best:best + 2])[0]
    if fmt == 4:
        return cmap_format4(cmap, best, code)
    if fmt == 12:
        return cmap_format12(cmap, best, code)
    return 1


def cook_font(root: Path, import_path: Path, document: dict, output_rel: str) -> tuple[dict, list[tuple[str, bytes]]]:
    from PIL import Image, ImageDraw, ImageFont
    source_rel = project_relative(root, import_path, document.get("source"), "Import source")
    if not source_rel.lower().endswith((".ttf", ".otf")):
        fail(f"Font '{source_rel}' must be a TTF or OTF.")
    source = read_project_file(root, source_rel, "Import source")
    size = document.get("size", 32)
    if isinstance(size, bool) or not isinstance(size, int) or size <= 0:
        fail("size must be a positive integer.")
    characters = document.get("characters", "".join(chr(code) for code in range(32, 127)))
    if not isinstance(characters, str):
        fail("characters must be a string.")
    font_file = root.joinpath(*source_rel.split("/"))
    try:
        face = ImageFont.truetype(str(font_file), size)
    except OSError:
        fail(f"Font '{source_rel}' could not be read.")
    ascent, descent = face.getmetrics()
    line_height = int(ascent + descent)
    seen: set[str] = set()
    packed: list[dict] = []
    kept: list[dict] = []
    for char in characters:
        if char in seen:
            continue
        seen.add(char)
        if cmap_glyph(source, ord(char)) == 0:
            continue
        bbox = face.getbbox(char)
        width = max(0, int(bbox[2] - bbox[0]))
        height = max(0, int(bbox[3] - bbox[1]))
        record = {
            "char": char,
            "advance": float(face.getlength(char)),
            "width": width,
            "height": height,
            "offsetX": int(bbox[0]),
            "offsetY": int(bbox[1]),
        }
        kept.append(record)
        if width <= 0 or height <= 0:
            continue
        plate = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        ImageDraw.Draw(plate).text((-bbox[0], -bbox[1]), char, font=face, fill=(255, 255, 255, 255))
        packed.append({**record, "pixels": plate.tobytes()})
    label = relative_of(root, import_path)
    if packed:
        canvas_width, canvas_height = shelf_pack(packed, 4096, 1, label)
    else:
        canvas_width, canvas_height = 1, 1
    canvas = bytearray(canvas_width * canvas_height * 4)
    placed = {item["char"]: item for item in packed}
    for item in packed:
        blit(canvas, canvas_width, item["pixels"], item["width"], item["height"], 0, 0, item["width"], item["height"], item["px"], item["py"])
    glyphs = {}
    for record in kept:
        item = placed.get(record["char"])
        if item is None:
            uv = {"u0": 0, "v0": 0, "u1": 0, "v1": 0}
        else:
            uv = {
                "u0": item["px"] / canvas_width,
                "v0": item["py"] / canvas_height,
                "u1": (item["px"] + item["width"]) / canvas_width,
                "v1": (item["py"] + item["height"]) / canvas_height,
            }
        glyphs[record["char"]] = {
            **uv,
            "width": record["width"],
            "height": record["height"],
            "advance": record["advance"],
            "offsetX": record["offsetX"],
            "offsetY": record["offsetY"],
        }
    meta = {"size": size, "lineHeight": line_height, "glyphs": glyphs}
    png_rel = output_rel + ".png"
    digest = hashlib.sha256(source + import_path.read_bytes()).hexdigest()
    entry = {
        "path": png_rel,
        "importer": "font",
        "source": source_rel,
        "hash": digest,
    }
    files = [
        (png_rel, write_png(canvas_width, canvas_height, bytes(canvas))),
        (output_rel + ".json", json.dumps(meta, indent=2).encode("utf-8") + b"\n"),
    ]
    return entry, files


def gltf_file(root: Path, base: Path, uri: str, label: str) -> Path:
    if not isinstance(uri, str) or uri == "" or uri.startswith("data:") or "\\" in uri:
        fail(MESH_STATIC)
    if uri.startswith("/") or (len(uri) >= 2 and uri[1] == ":"):
        fail(f"Mesh '{label}' must stay inside the project.")
    target = (base.parent / uri).resolve()
    try:
        target.relative_to(root.resolve())
    except ValueError:
        fail(f"Mesh '{label}' must stay inside the project.")
    return target


def gltf_numbers(blob: bytes, document: dict, index: int, label: str) -> list[float]:
    accessor = document["accessors"][index]
    view = document["bufferViews"][accessor["bufferView"]]
    kind = accessor.get("type")
    width = GLTF_WIDTH.get(kind)
    component = accessor.get("componentType")
    size = GLTF_BYTES.get(component)
    if width is None or size is None:
        fail(MESH_STATIC)
    count = accessor.get("count")
    if not isinstance(count, int) or count < 0:
        fail(MESH_STATIC)
    start = int(view.get("byteOffset") or 0) + int(accessor.get("byteOffset") or 0)
    stride = int(view.get("byteStride") or 0)
    packed = width * size
    if stride == 0:
        stride = packed
    values: list[float] = []
    for item in range(count):
        offset = start + item * stride
        if offset < 0 or offset + packed > len(blob):
            fail(f"Mesh '{label}' is not a complete glTF buffer.")
        for channel in range(width):
            cursor = offset + channel * size
            raw = blob[cursor:cursor + size]
            if component == 5126:
                values.append(struct.unpack("<f", raw)[0])
            elif component in (5121, 5120):
                values.append(float(raw[0] if component == 5121 else struct.unpack("<b", raw)[0]))
            elif component == 5123:
                values.append(float(struct.unpack("<H", raw)[0]))
            elif component == 5122:
                values.append(float(struct.unpack("<h", raw)[0]))
            else:
                values.append(float(struct.unpack("<I", raw)[0]))
    return values


def baked_nav(position: list, indices: list, nav: dict) -> bytes:
    triangles = []
    usable = len(indices) - (len(indices) % 3)
    for start in range(0, usable, 3):
        triangle = []
        for offset in range(3):
            index = indices[start + offset]
            triangle.append({
                "x": float(position[index * 3]),
                "y": float(position[index * 3 + 1]),
                "z": float(position[index * 3 + 2]),
            })
        triangles.append(triangle)
    settings = {}
    for key in ("cell", "height", "radius", "slope", "step"):
        if key in nav:
            settings[key] = nav[key]
    web = Path(__file__).resolve().parent.parent / "platform" / "web"
    script = (
        "import { bakeNav } from './graphics-tilemap.js';\n"
        "import fs from 'node:fs';\n"
        "const input = JSON.parse(fs.readFileSync(0, 'utf8'));\n"
        "const baked = bakeNav(input.triangles, input.settings);\n"
        "const polygons = baked.polygons.map((item) => ({\n"
        "  indices: item.indices, neighbors: item.neighbors, center: item.center\n"
        "}));\n"
        "process.stdout.write(JSON.stringify({ cell: baked.cell, radius: baked.radius, polygons }) + '\\n');\n"
    )
    result = subprocess.run(
        ["node", "--input-type=module", "-e", script],
        input=json.dumps({"triangles": triangles, "settings": settings}).encode("utf-8"),
        cwd=web,
        capture_output=True,
        check=False,
    )
    if result.returncode != 0:
        detail = result.stderr.decode("utf-8", "replace").strip() or "Nav bake failed."
        fail(detail)
    return result.stdout


def cook_mesh(root: Path, path: Path, document: dict, stem: str) -> tuple[dict, list[tuple[str, bytes]]]:
    source = document.get("source")
    if not isinstance(source, str) or source.strip() == "":
        fail(f"{relative_of(root, path)} source must be a non-empty path inside the project.")
    gltf_rel = project_relative(root, path, source, f"{relative_of(root, path)} source")
    gltf_path = root.joinpath(*gltf_rel.split("/"))
    if not gltf_path.is_file():
        fail(f"Import source '{gltf_rel}' was not found.")
    gltf = load_json(gltf_path, gltf_rel)
    version = gltf.get("asset", {}).get("version") if isinstance(gltf.get("asset"), dict) else None
    if not isinstance(version, str) or not version.startswith("2"):
        fail(MESH_STATIC)
    if gltf.get("extensionsUsed") or gltf.get("extensionsRequired"):
        fail(MESH_STATIC)
    meshes = gltf.get("meshes")
    if not isinstance(meshes, list) or not meshes or not isinstance(meshes[0], dict):
        fail(f"Mesh '{gltf_rel}' has no POSITION.")
    mesh = meshes[0]
    if mesh.get("weights"):
        fail(MESH_STATIC)
    primitives = mesh.get("primitives")
    if not isinstance(primitives, list) or not primitives or not isinstance(primitives[0], dict):
        fail(f"Mesh '{gltf_rel}' has no POSITION.")
    primitive = primitives[0]
    if primitive.get("targets") or primitive.get("extensions"):
        fail(MESH_STATIC)
    attributes = primitive.get("attributes")
    if not isinstance(attributes, dict) or "POSITION" not in attributes:
        fail(f"Mesh '{gltf_rel}' has no POSITION.")
    buffers = gltf.get("buffers")
    if not isinstance(buffers, list) or not buffers:
        fail(MESH_STATIC)
    blobs: list[bytes] = []
    for item in buffers:
        if not isinstance(item, dict) or not isinstance(item.get("uri"), str):
            fail(MESH_STATIC)
        blob_path = gltf_file(root, gltf_path, item["uri"], gltf_rel)
        if not blob_path.is_file():
            fail(f"Import source '{relative_of(root, blob_path)}' was not found.")
        blobs.append(blob_path.read_bytes())

    position = gltf_numbers(blobs[gltf["bufferViews"][gltf["accessors"][attributes["POSITION"]]["bufferView"]]["buffer"]], gltf, attributes["POSITION"], gltf_rel)
    if len(position) % 3 != 0 or len(position) < 3:
        fail(f"Mesh '{gltf_rel}' has no POSITION.")
    vertex_count = len(position) // 3
    if vertex_count > 65535:
        fail(f"Mesh '{gltf_rel}' exceeds 65535 vertices.")
    normals = None
    if "NORMAL" in attributes:
        normals = gltf_numbers(blobs[gltf["bufferViews"][gltf["accessors"][attributes["NORMAL"]]["bufferView"]]["buffer"]], gltf, attributes["NORMAL"], gltf_rel)
        if len(normals) != vertex_count * 3:
            fail(MESH_STATIC)
    uvs = None
    if "TEXCOORD_0" in attributes:
        uvs = gltf_numbers(blobs[gltf["bufferViews"][gltf["accessors"][attributes["TEXCOORD_0"]]["bufferView"]]["buffer"]], gltf, attributes["TEXCOORD_0"], gltf_rel)
        if len(uvs) != vertex_count * 2:
            fail(MESH_STATIC)
    if "indices" in primitive:
        raw = gltf_numbers(blobs[gltf["bufferViews"][gltf["accessors"][primitive["indices"]]["bufferView"]]["buffer"]], gltf, primitive["indices"], gltf_rel)
        indices = [int(item) for item in raw]
    else:
        indices = list(range(vertex_count))
    flags = 1 if normals is not None else 0
    body = bytearray(b"MMSH")
    body += struct.pack("<IIII", 1, vertex_count, len(indices), flags)
    mins = [position[0], position[1], position[2]]
    maxs = [position[0], position[1], position[2]]
    for vertex in range(vertex_count):
        xyz = position[vertex * 3:vertex * 3 + 3]
        for axis in range(3):
            mins[axis] = min(mins[axis], xyz[axis])
            maxs[axis] = max(maxs[axis], xyz[axis])
        body += struct.pack("<3f", xyz[0], xyz[1], xyz[2])
        if normals is not None:
            body += struct.pack("<3f", normals[vertex * 3], normals[vertex * 3 + 1], normals[vertex * 3 + 2])
        if uvs is None:
            body += struct.pack("<2f", 0.0, 0.0)
        else:
            body += struct.pack("<2f", uvs[vertex * 2], uvs[vertex * 2 + 1])
    for index in indices:
        if index < 0 or index > 65535:
            fail(f"Mesh '{gltf_rel}' exceeds 65535 vertices.")
        body += struct.pack("<H", index)
    skin = read_skin(gltf, blobs, gltf_rel, vertex_count, attributes)
    clips = read_skin_clips(gltf, blobs, gltf_rel)
    meta: dict = {"bounds": {"min": mins, "max": maxs}}
    if skin is not None:
        meta["skin"] = skin
    material_index = primitive.get("material", 0 if gltf.get("materials") else None)
    materials = gltf.get("materials") if isinstance(gltf.get("materials"), list) else []
    if isinstance(material_index, int) and 0 <= material_index < len(materials):
        material = materials[material_index]
        pbr = material.get("pbrMetallicRoughness") if isinstance(material, dict) else None
        texture = pbr.get("baseColorTexture") if isinstance(pbr, dict) else None
        if isinstance(texture, dict) and isinstance(texture.get("index"), int):
            textures = gltf.get("textures") if isinstance(gltf.get("textures"), list) else []
            images = gltf.get("images") if isinstance(gltf.get("images"), list) else []
            chosen = textures[texture["index"]] if 0 <= texture["index"] < len(textures) else None
            source_index = chosen.get("source") if isinstance(chosen, dict) else None
            image = images[source_index] if isinstance(source_index, int) and 0 <= source_index < len(images) else None
            uri = image.get("uri") if isinstance(image, dict) else None
            if isinstance(uri, str) and uri != "":
                meta["albedo"] = relative_of(root, gltf_file(root, gltf_path, uri, gltf_rel))
    digest = hashlib.sha256(body).hexdigest()
    entry = {"path": stem + ".mesh", "importer": "mesh", "source": gltf_rel, "hash": digest}
    files = [
        (stem + ".mesh", bytes(body)),
        (stem + ".json", json.dumps(meta).encode("utf-8") + b"\n"),
    ]
    nav = document.get("nav")
    if nav is not None:
        label = relative_of(root, path)
        if not isinstance(nav, dict):
            fail(f"{label}: nav must be an object.")
        if nav.get("walkable") is True:
            files.append((stem + ".nav", baked_nav(position, indices, nav)))
    if clips is not None:
        files.append((stem + ".clip.json", json.dumps(clips).encode("utf-8") + b"\n"))
    return entry, files


def bone_name(gltf: dict, index: object, ordinal: int) -> str:
    nodes = gltf.get("nodes") if isinstance(gltf.get("nodes"), list) else []
    node = nodes[index] if isinstance(index, int) and 0 <= index < len(nodes) and isinstance(nodes[index], dict) else None
    if isinstance(node, dict) and isinstance(node.get("name"), str) and node["name"] != "":
        return node["name"]
    return f"bone{ordinal}"


def read_skin(gltf: dict, blobs: list[bytes], label: str, vertex_count: int, attributes: dict) -> dict | None:
    skins = gltf.get("skins")
    if not skins:
        return None
    if not isinstance(skins, list) or not isinstance(skins[0], dict):
        fail(MESH_STATIC)
    skin = skins[0]
    joints = skin.get("joints")
    if not isinstance(joints, list) or not joints:
        fail(MESH_STATIC)
    if len(joints) > SKIN_LIMIT:
        fail(f"Skin '{label}' exceeds 64 bones.")
    bones = []
    inverse = None
    accessor = skin.get("inverseBindMatrices")
    if isinstance(accessor, int):
        view = gltf["bufferViews"][gltf["accessors"][accessor]["bufferView"]]
        inverse = gltf_numbers(blobs[view["buffer"]], gltf, accessor, label)
        if len(inverse) != len(joints) * 16:
            fail(MESH_STATIC)
    for ordinal, joint in enumerate(joints):
        start = ordinal * 16
        bones.append({
            "name": bone_name(gltf, joint, ordinal),
            "inverseBind": inverse[start:start + 16] if inverse is not None else list(IDENTITY_BIND),
        })
    if "JOINTS_0" in attributes and "WEIGHTS_0" in attributes:
        joint_view = gltf["bufferViews"][gltf["accessors"][attributes["JOINTS_0"]]["bufferView"]]
        weight_view = gltf["bufferViews"][gltf["accessors"][attributes["WEIGHTS_0"]]["bufferView"]]
        raw_joints = gltf_numbers(blobs[joint_view["buffer"]], gltf, attributes["JOINTS_0"], label)
        raw_weights = gltf_numbers(blobs[weight_view["buffer"]], gltf, attributes["WEIGHTS_0"], label)
        if len(raw_joints) != vertex_count * 4 or len(raw_weights) != vertex_count * 4:
            fail(MESH_STATIC)
    else:
        raw_joints = []
        raw_weights = []
        for _vertex in range(vertex_count):
            raw_joints.extend((0, 0, 0, 0))
            raw_weights.extend((1, 0, 0, 0))
    packed_joints = []
    packed_weights = []
    for vertex in range(vertex_count):
        four = [int(raw_joints[vertex * 4 + channel]) for channel in range(4)]
        weight = [raw_weights[vertex * 4 + channel] for channel in range(4)]
        total = sum(weight)
        if total > 0:
            weight = [item / total for item in weight]
        else:
            weight = [1, 0, 0, 0]
        packed_joints.append(four)
        packed_weights.append(weight)
    return {"bones": bones, "joints": packed_joints, "weights": packed_weights}


def quat_euler(x: float, y: float, z: float, w: float) -> tuple[float, float, float]:
    sin_roll = 2 * (w * x + y * z)
    cos_roll = 1 - 2 * (x * x + y * y)
    roll = math.degrees(math.atan2(sin_roll, cos_roll))
    pitch_sin = max(-1.0, min(1.0, 2 * (w * y - z * x)))
    pitch = math.degrees(math.asin(pitch_sin))
    sin_yaw = 2 * (w * z + x * y)
    cos_yaw = 1 - 2 * (y * y + z * z)
    yaw = math.degrees(math.atan2(sin_yaw, cos_yaw))
    return roll, pitch, yaw


def read_skin_clips(gltf: dict, blobs: list[bytes], label: str) -> dict | None:
    animations = gltf.get("animations")
    if not animations:
        return None
    if not isinstance(animations, list) or not isinstance(animations[0], dict):
        fail(MESH_STATIC)
    animation = animations[0]
    channels = animation.get("channels")
    samplers = animation.get("samplers")
    if not isinstance(channels, list) or not isinstance(samplers, list):
        fail(MESH_STATIC)
    tracks = []
    length = 0.0
    for channel in channels:
        if not isinstance(channel, dict):
            fail(MESH_STATIC)
        target = channel.get("target")
        sampler_index = channel.get("sampler")
        if not isinstance(target, dict) or not isinstance(sampler_index, int) or not 0 <= sampler_index < len(samplers):
            fail(MESH_STATIC)
        sampler = samplers[sampler_index]
        if not isinstance(sampler, dict):
            fail(MESH_STATIC)
        path = target.get("path")
        node = target.get("node")
        if path not in ("translation", "rotation", "scale"):
            continue
        times_view = gltf["bufferViews"][gltf["accessors"][sampler["input"]]["bufferView"]]
        values_view = gltf["bufferViews"][gltf["accessors"][sampler["output"]]["bufferView"]]
        times = gltf_numbers(blobs[times_view["buffer"]], gltf, sampler["input"], label)
        values = gltf_numbers(blobs[values_view["buffer"]], gltf, sampler["output"], label)
        name = bone_name(gltf, node, node if isinstance(node, int) else 0)
        length = max(length, max(times) if times else 0)
        if path == "translation":
            letters = ("x", "y", "z")
            width = 3
        elif path == "scale":
            letters = ("scaleX", "scaleY", "scaleZ")
            width = 3
        else:
            letters = ("rotationX", "rotationY", "rotationZ")
            width = 4
        series = {letter: [] for letter in letters}
        for index, time in enumerate(times):
            if path == "rotation":
                euler = quat_euler(
                    values[index * 4],
                    values[index * 4 + 1],
                    values[index * 4 + 2],
                    values[index * 4 + 3],
                )
                for letter, value in zip(letters, euler):
                    series[letter].append({"time": time, "value": value})
            else:
                for offset, letter in enumerate(letters):
                    series[letter].append({"time": time, "value": values[index * width + offset]})
        for letter in letters:
            tracks.append({"path": f"bone:{name}.{letter}", "keys": series[letter]})
    if length <= 0:
        length = 1
    return {"length": length, "tracks": tracks}


def output_stem(import_rel: str) -> str:
    suffix = ".import.json"
    if not import_rel.endswith(suffix):
        fail(f"{import_rel} is not an import file.")
    return import_rel[:-len(suffix)]


def cook_one(root: Path, path: Path) -> tuple[dict, list[tuple[str, bytes]]]:
    import_rel = relative_of(root, path)
    document = load_json(path, import_rel)
    importer = document.get("importer")
    if not isinstance(importer, str) or importer == "":
        fail(f"Importer '' is not available yet.")
    if importer not in READY_IMPORTERS:
        fail(f"Importer '{importer}' is not available yet.")
    stem = output_stem(import_rel)
    if importer == "texture":
        return cook_texture(root, path, document, stem)
    if importer == "audio":
        return cook_audio(root, path, document, stem)
    if importer == "font":
        return cook_font(root, path, document, stem)
    if importer == "mesh":
        return cook_mesh(root, path, document, stem)
    if importer == "heightmap":
        return cook_heightmap(root, path, document, stem)
    return cook_atlas(root, path, document, stem)


def sample_luma(rgba: bytes, width: int, height: int, u: float, v: float) -> float:
    x = u * (width - 1)
    y = v * (height - 1)
    x0 = max(0, min(width - 1, int(math.floor(x))))
    y0 = max(0, min(height - 1, int(math.floor(y))))
    x1 = min(x0 + 1, width - 1)
    y1 = min(y0 + 1, height - 1)
    tx = x - x0
    ty = y - y0

    def luma(px: int, py: int) -> float:
        index = (py * width + px) * 4
        return rgba[index] / 255

    return (
        luma(x0, y0) * (1 - tx) * (1 - ty)
        + luma(x1, y0) * tx * (1 - ty)
        + luma(x0, y1) * (1 - tx) * ty
        + luma(x1, y1) * tx * ty
    )


def cook_heightmap(root: Path, path: Path, document: dict, stem: str) -> tuple[dict, list[tuple[str, bytes]]]:
    label = relative_of(root, path)
    source = document.get("source")
    if not isinstance(source, str) or source.strip() == "":
        fail(f"{label} source must be a non-empty path inside the project.")
    image_rel = project_relative(root, path, source, f"{label} source")
    image_path = root.joinpath(*image_rel.split("/"))
    if not image_path.is_file():
        fail(f"Import source '{image_rel}' was not found.")
    width, height, rgba = read_png(image_path.read_bytes(), image_rel)
    size = document.get("size")
    rise = document.get("height")
    columns = document.get("columns")
    if isinstance(size, bool) or not isinstance(size, (int, float)) or not size > 0:
        fail(f"{label}: size must be greater than 0.")
    if isinstance(rise, bool) or not isinstance(rise, (int, float)) or not rise > 0:
        fail(f"{label}: height must be greater than 0.")
    if isinstance(columns, bool) or not isinstance(columns, int) or columns < 2 or columns > 256:
        fail(f"{label}: columns must be from 2 through 256.")
    samples = []
    for row in range(columns):
        for col in range(columns):
            u = col / (columns - 1)
            v = row / (columns - 1)
            samples.append(sample_luma(rgba, width, height, u, v) * float(rise))

    def height_at(col: int, row: int) -> float:
        col = max(0, min(columns - 1, col))
        row = max(0, min(columns - 1, row))
        return samples[row * columns + col]

    span = float(size) / (columns - 1)
    positions: list[float] = []
    normals: list[float] = []
    for row in range(columns):
        for col in range(columns):
            slope_x = (height_at(col + 1, row) - height_at(col - 1, row)) / (2 * span)
            slope_z = (height_at(col, row + 1) - height_at(col, row - 1)) / (2 * span)
            length = math.sqrt(slope_x * slope_x + 1 + slope_z * slope_z) or 1
            positions.extend((col * span, height_at(col, row), row * span))
            normals.extend((-slope_x / length, 1 / length, -slope_z / length))
    indices: list[int] = []
    for row in range(columns - 1):
        for col in range(columns - 1):
            index = row * columns + col
            indices.extend((
                index, index + 1, index + columns,
                index + columns, index + 1, index + columns + 1,
            ))
    vertex_count = columns * columns
    body = bytearray(b"MMSH")
    body += struct.pack("<IIII", 1, vertex_count, len(indices), 1)
    for vertex in range(vertex_count):
        body += struct.pack("<3f", positions[vertex * 3], positions[vertex * 3 + 1], positions[vertex * 3 + 2])
        body += struct.pack("<3f", normals[vertex * 3], normals[vertex * 3 + 1], normals[vertex * 3 + 2])
        body += struct.pack("<2f", 0.0, 0.0)
    for index in indices:
        body += struct.pack("<H", index)
    mins = [min(positions[0::3]), min(positions[1::3]), min(positions[2::3])]
    maxs = [max(positions[0::3]), max(positions[1::3]), max(positions[2::3])]
    meta = {"bounds": {"min": mins, "max": maxs}, "positions": positions, "indices": indices}
    digest = hashlib.sha256(body).hexdigest()
    entry = {"path": stem + ".mesh", "importer": "heightmap", "source": image_rel, "hash": digest}
    collider = {"type": "mesh3d", "mesh": stem + ".mesh", "motion": "static"}
    files = [
        (stem + ".mesh", bytes(body)),
        (stem + ".json", json.dumps(meta).encode("utf-8") + b"\n"),
        (stem + ".mesh3d.json", json.dumps(collider).encode("utf-8") + b"\n"),
    ]
    return entry, files


def ray_hit_ground(positions: list[float], indices: list[int], origin: tuple[float, float, float], direction: tuple[float, float, float]) -> float | None:
    length = math.sqrt(direction[0] ** 2 + direction[1] ** 2 + direction[2] ** 2)
    if length <= 0:
        return None
    direction = (direction[0] / length, direction[1] / length, direction[2] / length)
    best = None
    for start in range(0, len(indices) - 2, 3):
        triangle = []
        for offset in range(3):
            index = indices[start + offset] * 3
            triangle.append((positions[index], positions[index + 1], positions[index + 2]))
        ab = tuple(triangle[1][axis] - triangle[0][axis] for axis in range(3))
        ac = tuple(triangle[2][axis] - triangle[0][axis] for axis in range(3))
        p = (
            direction[1] * ac[2] - direction[2] * ac[1],
            direction[2] * ac[0] - direction[0] * ac[2],
            direction[0] * ac[1] - direction[1] * ac[0],
        )
        det = ab[0] * p[0] + ab[1] * p[1] + ab[2] * p[2]
        if abs(det) < 1e-8:
            continue
        inv = 1 / det
        tvec = tuple(origin[axis] - triangle[0][axis] for axis in range(3))
        u = (tvec[0] * p[0] + tvec[1] * p[1] + tvec[2] * p[2]) * inv
        if u < 0 or u > 1:
            continue
        q = (
            tvec[1] * ab[2] - tvec[2] * ab[1],
            tvec[2] * ab[0] - tvec[0] * ab[2],
            tvec[0] * ab[1] - tvec[1] * ab[0],
        )
        v = (direction[0] * q[0] + direction[1] * q[1] + direction[2] * q[2]) * inv
        if v < 0 or u + v > 1:
            continue
        distance = (ac[0] * q[0] + ac[1] * q[1] + ac[2] * q[2]) * inv
        if distance < 0:
            continue
        if best is None or distance < best:
            best = distance
    return best


def discover(root: Path) -> list[Path]:
    found = []
    for directory, dirnames, filenames in os.walk(root):
        dirnames[:] = [name for name in dirnames if name.lower() not in EXCLUDED_DIRS]
        for filename in filenames:
            if filename.endswith(".import.json"):
                found.append(Path(directory) / filename)
    found.sort()
    return found


def cook_project(project_dir: Path) -> list[dict]:
    root = project_dir.resolve()
    if not root.is_dir():
        fail(f"Project directory does not exist: {project_dir}")
    staging = root / "imported.tmp"
    if staging.exists():
        shutil.rmtree(staging)
    staging.mkdir()
    entries = []
    try:
        for path in discover(root):
            entry, files = cook_one(root, path)
            entries.append(entry)
            for relative, data in files:
                target = staging.joinpath(*relative.split("/"))
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
        index = json.dumps(entries, indent=2).encode("utf-8") + b"\n"
        (staging / "index.json").write_bytes(index)
    except Exception:
        shutil.rmtree(staging, ignore_errors=True)
        raise
    final = root / "imported"
    if final.exists():
        shutil.rmtree(final)
    staging.rename(final)
    return entries


def write_silent_wav(rate: int, frames: int) -> bytes:
    data = b"\x00\x00" * frames
    fmt = struct.pack("<HHIIHH", 1, 1, rate, rate * 2, 2, 16)
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(data)) + data
    return b"RIFF" + struct.pack("<I", 4 + len(body)) + body


def self_test() -> None:
    import tempfile
    sample = write_png(64, 64, b"\x00" * (64 * 64 * 4))
    width, height, pixels = read_png(sample, "sample")
    if (width, height, len(pixels)) != (64, 64, 64 * 64 * 4):
        fail("PNG round-trip lost its size.")
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary) / "demo"
        (root / "assets").mkdir(parents=True)
        (root / "demo.mfproj").write_text("{}\n", encoding="utf-8")
        (root / "assets" / "hero.png").write_bytes(sample)
        import_path = root / "assets" / "hero.png.import.json"
        import_path.write_text(json.dumps({
            "source": "hero.png",
            "importer": "texture",
            "sprites": [{"name": "head", "x": 0, "y": 0, "width": 32, "height": 32}],
        }), encoding="utf-8")
        first = cook_project(root)
        meta = json.loads((root / "imported" / "assets" / "hero.png.json").read_text(encoding="utf-8"))
        sprite = meta["sprites"][0]
        if [sprite["u0"], sprite["v0"], sprite["u1"], sprite["v1"]] != [0, 0, 0.5, 0.5]:
            fail(f"sprite UV was {sprite}")
        if meta["filter"] != "linear" or meta["wrap"] != "clamp":
            fail("texture defaults were not linear and clamp")
        second = cook_project(root)
        if first != second or first[0]["hash"] != second[0]["hash"]:
            fail("the same bytes changed the import hash")
        missing = root / "assets" / "gone.png.import.json"
        missing.write_text(json.dumps({"source": "gone.png", "importer": "texture"}), encoding="utf-8")
        try:
            cook_project(root)
        except SystemExit as error:
            if str(error) != "Import source 'assets/gone.png' was not found.":
                raise
        else:
            fail("a missing source was accepted")
        missing.unlink()
        red = write_png(32, 32, b"\xff\x00\x00\xff" * (32 * 32))
        blue = write_png(32, 32, b"\x00\x00\xff\xff" * (32 * 32))
        (root / "assets" / "red.png").write_bytes(red)
        (root / "assets" / "blue.png").write_bytes(blue)
        (root / "assets" / "pack.atlas.import.json").write_text(json.dumps({
            "importer": "atlas",
            "textures": ["red.png", "blue.png"],
        }), encoding="utf-8")
        cook_project(root)
        atlas = json.loads((root / "imported" / "assets" / "pack.atlas.png.json").read_text(encoding="utf-8"))
        left = atlas["table"]["assets/red.png#red"]
        right = atlas["table"]["assets/blue.png#blue"]
        separated = left["u1"] <= right["u0"] or left["v1"] <= right["v0"] or right["u1"] <= left["u0"] or right["v1"] <= left["v0"]
        if not separated:
            fail(f"atlas rects overlap: {left} {right}")
        huge = write_png(300, 300, b"\x00" * (300 * 300 * 4))
        (root / "assets" / "huge.png").write_bytes(huge)
        (root / "assets" / "pack.atlas.import.json").write_text(json.dumps({
            "importer": "atlas",
            "textures": ["huge.png"],
            "maxSize": 256,
        }), encoding="utf-8")
        try:
            cook_project(root)
        except SystemExit as error:
            if str(error) != "Atlas 'assets/pack.atlas.import.json' does not fit in 256.":
                raise
        else:
            fail("an oversized atlas was accepted")
        (root / "assets" / "pack.atlas.import.json").unlink()
        (root / "assets" / "jump.wav").write_bytes(write_silent_wav(22050, 22050))
        (root / "assets" / "jump.wav.import.json").write_text(json.dumps({
            "source": "jump.wav",
            "importer": "audio",
        }), encoding="utf-8")
        cook_project(root)
        audio = json.loads((root / "imported" / "assets" / "jump.wav.json").read_text(encoding="utf-8"))
        if audio != {"rate": 22050, "channels": 1, "frames": 22050}:
            fail(f"audio cook was {audio}")
        pcm = (root / "imported" / "assets" / "jump.wav.pcm").read_bytes()
        if len(pcm) != 22050 * 2:
            fail("pcm byte count does not match 22050 frames")
        (root / "assets" / "jump.wav.import.json").unlink()
        face = Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")
        if not face.is_file():
            fail("the font self-test needs DejaVu Sans on the system and does not commit a font")
        (root / "assets" / "ui.ttf").write_bytes(face.read_bytes())
        (root / "assets" / "ui.ttf.import.json").write_text(json.dumps({
            "source": "ui.ttf",
            "importer": "font",
            "size": 32,
            "characters": "A \u0378",
        }), encoding="utf-8")
        cook_project(root)
        font_meta = json.loads((root / "imported" / "assets" / "ui.ttf.json").read_text(encoding="utf-8"))
        glyph = font_meta["glyphs"].get("A")
        if glyph is None or not (glyph["advance"] > 0):
            fail(f"glyph A advance was {glyph}")
        for name in ("u0", "v0", "u1", "v1"):
            if not (0 <= glyph[name] <= 1):
                fail(f"glyph A {name} was {glyph[name]}")
        if glyph["u1"] <= glyph["u0"] or glyph["v1"] <= glyph["v0"]:
            fail(f"glyph A UV was empty: {glyph}")
        if "\u0378" in font_meta["glyphs"]:
            fail("a missing glyph was packed")
        (root / "assets" / "ui.ttf.import.json").unlink()
        fixture = Path(__file__).resolve().parent / "fixtures"
        (root / "assets" / "triangle.gltf").write_bytes((fixture / "triangle.gltf").read_bytes())
        (root / "assets" / "triangle.bin").write_bytes((fixture / "triangle.bin").read_bytes())
        (root / "assets" / "triangle.gltf.import.json").write_text(json.dumps({
            "source": "triangle.gltf",
            "importer": "mesh",
        }), encoding="utf-8")
        cook_project(root)
        cooked = (root / "imported" / "assets" / "triangle.gltf.mesh").read_bytes()
        magic, version, vertices, index_count, flags = struct.unpack_from("<4sIIII", cooked, 0)
        if magic != b"MMSH" or version != 1 or vertices != 3 or index_count != 3 or flags != 0:
            fail(f"mesh header was {magic!r} {version} {vertices} {index_count} {flags}")
        px, py, pz = struct.unpack_from("<3f", cooked, 20)
        if abs(px) > 1e-6 or abs(py) > 1e-6 or abs(pz) > 1e-6:
            fail(f"mesh position was {px} {py} {pz}")
        bounds = json.loads((root / "imported" / "assets" / "triangle.gltf.json").read_text(encoding="utf-8"))
        if bounds["bounds"]["max"][0] != 1 or bounds["bounds"]["max"][1] != 1:
            fail(f"mesh bounds were {bounds}")
        square = baked_nav(
            [0, 0, 0, 4, 0, 0, 0, 0, 4, 4, 0, 4],
            [0, 1, 2, 2, 1, 3],
            {"walkable": True, "cell": 0.3, "radius": 0.4, "slope": 45},
        )
        baked = json.loads(square)
        if not isinstance(baked.get("polygons"), list) or len(baked["polygons"]) < 1:
            fail(f"nav bake was {baked}")
        (root / "assets" / "triangle.gltf.import.json").write_text(json.dumps({
            "source": "triangle.gltf",
            "importer": "mesh",
            "nav": {"walkable": True, "cell": 0.3, "radius": 0.4, "slope": 45},
        }), encoding="utf-8")
        cook_project(root)
        nav_file = json.loads((root / "imported" / "assets" / "triangle.gltf.nav").read_text(encoding="utf-8"))
        if not isinstance(nav_file.get("polygons"), list):
            fail(f"cooked nav was {nav_file}")
        skinned = json.loads((fixture / "triangle.gltf").read_text(encoding="utf-8"))
        skinned["skins"] = [{"joints": [0]}]
        (root / "assets" / "triangle.gltf").write_text(json.dumps(skinned), encoding="utf-8")
        cook_project(root)
        skin_meta = json.loads((root / "imported" / "assets" / "triangle.gltf.json").read_text(encoding="utf-8"))
        bones = skin_meta.get("skin", {}).get("bones")
        if not isinstance(bones, list) or len(bones) != 1 or len(bones[0].get("inverseBind", [])) != 16:
            fail(f"skin cook was {skin_meta}")
        morph = json.loads((fixture / "triangle.gltf").read_text(encoding="utf-8"))
        morph["meshes"][0]["primitives"][0]["targets"] = [{"POSITION": 0}]
        (root / "assets" / "triangle.gltf").write_text(json.dumps(morph), encoding="utf-8")
        try:
            cook_project(root)
        except SystemExit as error:
            if str(error) != "Mesh import supports static glTF meshes.":
                raise
        else:
            fail("a morph target was accepted")
        (root / "assets" / "triangle.gltf").write_bytes((fixture / "triangle.gltf").read_bytes())
        (root / "ground.png").write_bytes(write_png(2, 2, bytes([255, 255, 255, 255] * 4)))
        (root / "ground.png.import.json").write_text(json.dumps({
            "source": "ground.png",
            "importer": "heightmap",
            "size": 2,
            "height": 3,
            "columns": 2,
        }), encoding="utf-8")
        cook_project(root)
        ground = json.loads((root / "imported" / "ground.png.json").read_text(encoding="utf-8"))
        if abs(max(ground["positions"][1::3]) - 3) > 1e-4:
            fail(f"heightmap peak was {ground}")
        distance = ray_hit_ground(ground["positions"], ground["indices"], (1, 10, 1), (0, -1, 0))
        if distance is None or abs(distance - 7) > 1e-3:
            fail(f"heightmap ray was {distance}")
        collider = json.loads((root / "imported" / "ground.png.mesh3d.json").read_text(encoding="utf-8"))
        if collider.get("motion") != "static" or collider.get("type") != "mesh3d":
            fail(f"heightmap collider was {collider}")
    print("cook_assets self-test passed")


def main() -> None:
    if "--self-test" in sys.argv:
        self_test()
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-dir", required=True, type=Path)
    args = parser.parse_args()
    cook_project(args.project_dir)


if __name__ == "__main__":
    main()
