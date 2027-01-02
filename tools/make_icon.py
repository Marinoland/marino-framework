#!/usr/bin/env python3
"""Turn application.icon into the icon files for one platform build.

The path is read from the project entry file, relative to that file's
directory. Projects that omit application.icon keep the platform default.
"""

import argparse
import io
import json
import os
import shutil
import struct
import sys
from pathlib import Path

LINUX_THEME_SIZES = (16, 22, 24, 32, 48, 64, 128, 256, 512)
LINUX_WINDOW_SIZES = (32, 48, 128, 256)
WEB_SIZES = (16, 32, 48, 64)
WINDOWS_SIZES = (16, 24, 32, 48, 64, 128, 256)
ANDROID_LEGACY = (
    ("mipmap-mdpi", 48),
    ("mipmap-hdpi", 72),
    ("mipmap-xhdpi", 96),
    ("mipmap-xxhdpi", 144),
    ("mipmap-xxxhdpi", 192),
)
ANDROID_FOREGROUND = (
    ("mipmap-mdpi", 108),
    ("mipmap-hdpi", 162),
    ("mipmap-xhdpi", 216),
    ("mipmap-xxhdpi", 324),
    ("mipmap-xxxhdpi", 432),
)
WEB_ICON_LINK = '<link rel="icon" href="favicon.ico" type="image/x-icon">'
WEB_ICON_MARKER = "<!-- marino-icon -->"
DEFAULT_LINUX_APP_ID = "com.marinoland.framework"


def fail(message: str) -> None:
    raise SystemExit(message)


def load_entry(project_dir: Path) -> tuple[str, dict]:
    project_dir = project_dir.resolve()
    if not project_dir.is_dir():
        fail(f"Project directory does not exist: {project_dir}")
    name = project_dir.name
    entry = project_dir / f"{name}.mfproj"
    if not entry.is_file():
        fail(f"Missing entry file {entry}")
    try:
        config = json.loads(entry.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        fail(f"{entry.name} is not valid JSON: {error}")
    if not isinstance(config, dict):
        fail(f"{entry.name} must contain a JSON object.")
    return name, config


def application_record(config: dict, entry_name: str) -> dict:
    application = config.get("application", {})
    if application is None:
        return {}
    if not isinstance(application, dict):
        fail(f"{entry_name} application must be an object.")
    return application


def icon_path(project_dir: Path, application: dict) -> Path | None:
    if "icon" not in application:
        return None
    raw = application.get("icon")
    if not isinstance(raw, str) or not raw.strip():
        fail("application.icon must be a non-empty path inside the project.")
    relative = raw.strip().replace("\\", "/")
    if relative.startswith("/") or (len(relative) >= 2 and relative[1] == ":"):
        fail("application.icon must be a path inside the project.")
    parts: list[str] = []
    for segment in relative.split("/"):
        if segment in ("", "."):
            continue
        if segment == "..":
            fail("application.icon must stay inside the project.")
        parts.append(segment)
    if not parts:
        fail("application.icon must be a non-empty path inside the project.")
    path = project_dir.joinpath(*parts)
    if not path.is_file():
        fail(f"application.icon file not found: {relative}")
    return path


def valid_application_id(value: str) -> bool:
    elements = value.split(".")
    if len(elements) < 2 or any(element == "" for element in elements):
        return False
    for element in elements:
        if not element[0].isascii() or not (element[0].isalpha() or element[0] == "_"):
            return False
        if not all(character.isascii() and (character.isalnum() or character in "_-")
                   for character in element):
            return False
    return True


def domain_application_id(domain: str, project_name: str) -> str:
    labels = domain.strip().rstrip(".").lower().split(".")
    if len(labels) < 2 or any(label == "" for label in labels):
        fail("application.domain must be a domain name such as example.com.")
    for label in labels:
        if (label.startswith("-") or label.endswith("-") or
                not all(character.isascii() and (character.isalnum() or character == "-")
                        for character in label)):
            fail("application.domain must be a domain name such as example.com.")
    candidate = ".".join([*reversed(labels), project_name])
    if not valid_application_id(candidate):
        fail("application.domain and the project name do not form a reverse-DNS application id.")
    return candidate


def application_id(application: dict, project_name: str, used_for_icon: bool) -> str:
    domain = application.get("domain")
    if domain is not None and not isinstance(domain, str):
        fail("application.domain must be a domain name such as example.com.")
    derived = None
    if isinstance(domain, str) and domain.strip():
        derived = domain_application_id(domain, project_name)
    explicit = None
    raw = application.get("id")
    if isinstance(raw, str) and raw.strip():
        explicit = raw.strip()
        if not valid_application_id(explicit):
            fail("application.id must be a reverse-DNS id.")
    if derived and explicit and derived != explicit:
        fail(
            "application.id does not match application.domain. "
            f"Use {derived}, or remove application.id."
        )
    if derived:
        return derived
    if explicit:
        return explicit
    if used_for_icon:
        fail("Set application.domain to the domain for this application.")
    return DEFAULT_LINUX_APP_ID


def application_name(application: dict, project_name: str) -> str:
    raw = application.get("name")
    if isinstance(raw, str) and raw.strip():
        return " ".join(raw.split())
    return project_name


def application_description(application: dict, project_name: str) -> str:
    raw = application.get("description")
    if raw is not None and not isinstance(raw, str):
        fail("application.description must be a string.")
    if isinstance(raw, str) and raw.strip():
        return " ".join(raw.split())
    return application_name(application, project_name)


def require_pillow():
    try:
        from PIL import Image, ImageDraw, ImageOps
    except ImportError:
        fail("application.icon requires Pillow. Install it for the Python used by the build.")
    return Image, ImageDraw, ImageOps


def square_image(path: Path):
    Image, _ImageDraw, ImageOps = require_pillow()
    try:
        with Image.open(path) as opened:
            oriented = ImageOps.exif_transpose(opened)
            image = oriented.convert("RGBA")
    except Exception as error:
        fail(f"application.icon could not be read as an image: {error}")
    side = min(image.width, image.height)
    if side <= 0:
        fail("application.icon has no pixels.")
    left = (image.width - side) // 2
    top = (image.height - side) // 2
    return image.crop((left, top, left + side, top + side))


def resized(image, size: int):
    Image, _ImageDraw, _ImageOps = require_pillow()
    if image.width == size and image.height == size:
        return image.copy()
    return image.resize((size, size), Image.Resampling.LANCZOS)


def png_bytes(image) -> bytes:
    buffer = io.BytesIO()
    image.save(buffer, format="PNG", optimize=True)
    return buffer.getvalue()


def write_png(path: Path, image) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png_bytes(image))


def circle_image(image):
    Image, ImageDraw, _ImageOps = require_pillow()
    result = image.convert("RGBA")
    mask = Image.new("L", result.size, 0)
    ImageDraw.Draw(mask).ellipse((0, 0, result.width - 1, result.height - 1), fill=255)
    result.putalpha(mask)
    return result


def corner_color(image) -> str:
    pixels = (
        image.getpixel((0, 0)),
        image.getpixel((image.width - 1, 0)),
        image.getpixel((0, image.height - 1)),
        image.getpixel((image.width - 1, image.height - 1)),
    )
    channels = []
    for index in range(3):
        channels.append(sum(pixel[index] for pixel in pixels) // len(pixels))
    return "#{:02X}{:02X}{:02X}".format(*channels)


def write_ico(path: Path, image, sizes: tuple[int, ...]) -> None:
    frames = [png_bytes(resized(image, size)) for size in sizes]
    entries = bytearray()
    payload = bytearray()
    offset = 6 + 16 * len(frames)
    for size, frame in zip(sizes, frames):
        dimension = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", dimension, dimension, 0, 0, 1, 32, len(frame), offset)
        payload += frame
        offset += len(frame)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<HHH", 0, 1, len(frames)) + entries + payload)


def format_hex(data: bytes, indent: str, per_line: int = 12) -> str:
    lines = []
    for start in range(0, len(data), per_line):
        chunk = ", ".join(f"0x{byte:02x}" for byte in data[start:start + per_line])
        lines.append(f"{indent}{chunk}")
    return ",\n".join(lines)


def c_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_linux_source(path: Path, images: list[bytes], app_id: str,
                       description: str) -> None:
    parts = [
        "/* Generated by tools/make_icon.py. Do not edit. */\n",
        "#include <stddef.h>\n",
        '#include "marino_icon.h"\n\n',
    ]
    entries = []
    for index, data in enumerate(images):
        symbol = f"marino_icon_{index}"
        parts.append(f"static const unsigned char {symbol}[] = {{\n")
        parts.append(format_hex(data, "    "))
        parts.append("\n};\n\n")
        entries.append(f"    {{ {symbol}, sizeof {symbol} }}")
    entries.append("    { NULL, 0 }")
    parts.append("const MarinoIconImage marino_icon_images[] = {\n")
    parts.append(",\n".join(entries))
    parts.append("\n};\n\n")
    parts.append(f"const char marino_application_id[] = {c_string(app_id)};\n")
    parts.append(
        "const char marino_application_description[] = "
        f"{c_string(description)};\n")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("".join(parts), encoding="utf-8")


def desktop_text(value: str) -> str:
    return value.replace("\\", "\\\\").replace("\n", " ").replace("\r", "")


def desktop_path(value: str) -> str:
    return desktop_text(value).replace(" ", "\\ ")


def write_linux_theme(build_dir: Path, image, app_id: str, display_name: str,
                      executable: str | None) -> None:
    share = build_dir / "share"
    applications = share / "applications"
    icons = share / "icons"
    if applications.exists():
        for desktop in applications.glob("*.desktop"):
            desktop.unlink()
    if icons.exists():
        shutil.rmtree(icons)
    applications.mkdir(parents=True, exist_ok=True)
    for size in LINUX_THEME_SIZES:
        write_png(
            icons / "hicolor" / f"{size}x{size}" / "apps" / f"{app_id}.png",
            resized(image, size),
        )
    icon_file = icons / "hicolor" / "256x256" / "apps" / f"{app_id}.png"
    command = executable if executable else app_id
    desktop = "\n".join((
        "[Desktop Entry]",
        "Type=Application",
        "Version=1.0",
        f"Name={desktop_text(display_name)}",
        f"Exec={desktop_path(command)}",
        f"Icon={desktop_path(str(icon_file.resolve()))}",
        f"StartupWMClass={app_id}",
        "Terminal=false",
        "Categories=Utility;",
        "",
    ))
    (applications / f"{app_id}.desktop").write_text(desktop, encoding="utf-8")


def install_user_desktop(build_dir: Path) -> None:
    applications = build_dir / "share" / "applications"
    if not applications.is_dir():
        return
    data_home = os.environ.get("XDG_DATA_HOME", "").strip()
    root = Path(data_home) if data_home else Path.home() / ".local" / "share"
    destination_dir = root / "applications"
    for desktop in applications.glob("*.desktop"):
        if desktop.name == f"{DEFAULT_LINUX_APP_ID}.desktop":
            continue
        content = desktop.read_text(encoding="utf-8")
        target = destination_dir / desktop.name
        try:
            if target.is_file() and target.read_text(encoding="utf-8") == content:
                continue
            destination_dir.mkdir(parents=True, exist_ok=True)
            target.write_text(content, encoding="utf-8")
        except OSError as error:
            print(f"Could not publish {desktop.name}: {error}", file=sys.stderr)


def clear_linux_theme(build_dir: Path) -> None:
    share = build_dir / "share"
    applications = share / "applications"
    icons = share / "icons"
    if applications.exists():
        for desktop in applications.glob("*.desktop"):
            desktop.unlink()
    if icons.exists():
        shutil.rmtree(icons)


def write_csharp(path: Path, data: bytes | None) -> None:
    parts = [
        "// Generated by tools/make_icon.py. Do not edit.\n",
        "namespace Marino.Windows;\n\n",
        "internal static class EmbeddedIcon\n{\n",
    ]
    if data:
        parts.append("    internal static readonly byte[] Bytes = new byte[]\n    {\n")
        parts.append(format_hex(data, "        "))
        parts.append("\n    };\n")
    else:
        parts.append("    internal static readonly byte[] Bytes = System.Array.Empty<byte>();\n")
    parts.append("}\n")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("".join(parts), encoding="utf-8")


def patch_web_index(index: Path, include_icon: bool) -> None:
    if not index.is_file():
        return
    html = index.read_text(encoding="utf-8")
    html = html.replace(WEB_ICON_LINK, WEB_ICON_MARKER)
    if include_icon:
        if WEB_ICON_MARKER in html:
            html = html.replace(WEB_ICON_MARKER, WEB_ICON_LINK)
        elif WEB_ICON_LINK not in html:
            html = html.replace("</title>", "</title>\n    " + WEB_ICON_LINK, 1)
    else:
        html = html.replace(WEB_ICON_MARKER, "")
    index.write_text(html, encoding="utf-8")


def validate_output_location(path: Path, project_dir: Path) -> None:
    resolved = path.resolve()
    root = project_dir.resolve()
    build_dir = root / "build"
    if (resolved == root or root in resolved.parents) and (
        resolved != build_dir and build_dir not in resolved.parents
    ):
        fail("Icon output inside the project must be under its build directory.")


def generate(platform: str, project_dir: Path, output: Path, executable: str | None) -> None:
    project_name, config = load_entry(project_dir)
    application = application_record(config, f"{project_name}.mfproj")
    source = icon_path(project_dir, application)
    app_id = application_id(application, project_name, source is not None)
    description = application_description(application, project_name)
    if platform == "web":
        validate_output_location(output, project_dir)
        output.mkdir(parents=True, exist_ok=True)
        favicon = output / "favicon.ico"
        if source is None:
            favicon.unlink(missing_ok=True)
            patch_web_index(output / "index.html", False)
            return
        write_ico(favicon, square_image(source), WEB_SIZES)
        patch_web_index(output / "index.html", True)
        return
    if platform == "android":
        validate_output_location(output, project_dir)
        if output.exists():
            shutil.rmtree(output)
        output.mkdir(parents=True, exist_ok=True)
        if source is None:
            return
        image = square_image(source)
        for folder, size in ANDROID_LEGACY:
            icon = resized(image, size)
            write_png(output / folder / "ic_launcher.png", icon)
            write_png(output / folder / "ic_launcher_round.png", circle_image(icon))
        for folder, size in ANDROID_FOREGROUND:
            write_png(output / folder / "ic_launcher_foreground.png", resized(image, size))
        adaptive = (
            '<?xml version="1.0" encoding="utf-8"?>\n'
            '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
            '    <background android:drawable="@color/ic_launcher_background"/>\n'
            '    <foreground android:drawable="@mipmap/ic_launcher_foreground"/>\n'
            "</adaptive-icon>\n"
        )
        anydpi = output / "mipmap-anydpi-v26"
        anydpi.mkdir(parents=True, exist_ok=True)
        (anydpi / "ic_launcher.xml").write_text(adaptive, encoding="utf-8")
        (anydpi / "ic_launcher_round.xml").write_text(adaptive, encoding="utf-8")
        values = output / "values"
        values.mkdir(parents=True, exist_ok=True)
        (values / "ic_launcher_background.xml").write_text(
            '<?xml version="1.0" encoding="utf-8"?>\n'
            "<resources>\n"
            f'    <color name="ic_launcher_background">{corner_color(image)}</color>\n'
            "</resources>\n",
            encoding="utf-8",
        )
        return
    if platform == "linux":
        validate_output_location(output, project_dir)
        if source is None:
            write_linux_source(output, [], app_id, description)
            clear_linux_theme(output.parent)
            return
        image = square_image(source)
        frames = [png_bytes(resized(image, size)) for size in LINUX_WINDOW_SIZES]
        write_linux_source(output, frames, app_id, description)
        write_linux_theme(output.parent, image, app_id, description, executable)
        return
    if platform == "windows":
        validate_output_location(output, project_dir)
        source_file = output.with_name("EmbeddedIcon.g.cs")
        if source is None:
            output.unlink(missing_ok=True)
            write_csharp(source_file, None)
            return
        image = square_image(source)
        write_ico(output, image, WINDOWS_SIZES)
        write_csharp(source_file, output.read_bytes())
        return
    fail(f"Unknown platform {platform}.")


def print_application_id(project_dir: Path) -> None:
    project_name, config = load_entry(project_dir)
    application = application_record(config, f"{project_name}.mfproj")
    source = icon_path(project_dir, application)
    print(application_id(application, project_name, source is not None))


def print_icon(project_dir: Path) -> None:
    project_name, config = load_entry(project_dir)
    application = application_record(config, f"{project_name}.mfproj")
    source = icon_path(project_dir, application)
    if source is None:
        return
    print(source.relative_to(project_dir.resolve()).as_posix())


def self_test() -> None:
    import tempfile
    from PIL import Image
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        project = root / "sample"
        project.mkdir()
        image_path = project / "resources" / "images" / "icon.jpg"
        image_path.parent.mkdir(parents=True)
        Image.new("RGB", (20, 40), (10, 20, 30)).save(image_path, format="JPEG")
        (project / "sample.mfproj").write_text(json.dumps({
            "application": {
                "id": "org.marino.sample",
                "name": "Sample",
                "description": "Sample Vault",
                "icon": "resources/images/icon.jpg",
            }
        }), encoding="utf-8")
        web = root / "web"
        web.mkdir()
        (web / "index.html").write_text(
            "<title>sample</title>\n    " + WEB_ICON_MARKER + "\n", encoding="utf-8")
        generate("web", project, web, None)
        favicon = Image.open(web / "favicon.ico")
        if favicon.format != "ICO":
            fail("web icon was not an ico")
        if WEB_ICON_LINK not in (web / "index.html").read_text(encoding="utf-8"):
            fail("web index was not linked to the favicon")
        android = root / "marinoIcons"
        generate("android", project, android, None)
        if not (android / "mipmap-mdpi" / "ic_launcher.png").is_file():
            fail("android launcher icon was not written")
        if not (android / "mipmap-anydpi-v26" / "ic_launcher.xml").is_file():
            fail("android adaptive icon was not written")
        opened = Image.open(android / "mipmap-xxxhdpi" / "ic_launcher.png")
        if opened.size != (192, 192):
            fail("android launcher icon has the wrong size")
        linux = root / "linux" / "marino_icon_data.c"
        generate("linux", project, linux, str(root / "linux" / "sample"))
        source_text = linux.read_text(encoding="utf-8")
        if "org.marino.sample" not in source_text or "marino_icon_0" not in source_text:
            fail("linux icon source was not written")
        if 'marino_application_description[] = "Sample Vault"' not in source_text:
            fail("linux application description was not embedded")
        desktop = (root / "linux" / "share" / "applications" / "org.marino.sample.desktop")
        desktop_text_value = desktop.read_text(encoding="utf-8")
        if "Icon=" not in desktop_text_value or "Name=Sample Vault\n" not in desktop_text_value:
            fail("linux desktop file was not written")
        if not (root / "linux" / "share" / "icons" / "hicolor" / "256x256" / "apps" /
                "org.marino.sample.png").is_file():
            fail("linux hicolor icon was not written")
        windows = root / "windows" / "app.ico"
        generate("windows", project, windows, None)
        icon = Image.open(windows)
        if icon.format != "ICO":
            fail("windows icon was not an ico")
        if "EmbeddedIcon" not in (root / "windows" / "EmbeddedIcon.g.cs").read_text(encoding="utf-8"):
            fail("windows embedded icon was not written")
        (project / "sample.mfproj").write_text(
            json.dumps({"application": {"id": "org.marino.sample", "name": "Sample"}}),
            encoding="utf-8")
        generate("linux", project, linux, None)
        cleared = linux.read_text(encoding="utf-8")
        if "marino_icon_0" in cleared:
            fail("linux icon source was kept after the icon was removed")
        if 'marino_application_description[] = "Sample"' not in cleared:
            fail("linux application description did not fall back to application.name")
        if "org.marino.sample" not in cleared or "com.marinoland.framework" in cleared:
            fail("linux application id changed when the icon was removed")
        (project / "sample.mfproj").write_text(
            json.dumps({"application": {"name": "Sample"}}),
            encoding="utf-8")
        generate("linux", project, linux, None)
        unnamed = linux.read_text(encoding="utf-8")
        if "com.marinoland.framework" not in unnamed:
            fail("linux application id did not use the shared id when none was configured")
        (project / "sample.mfproj").write_text(
            json.dumps({
                "application": {
                    "domain": "example.com",
                    "name": "Sample",
                    "icon": "resources/images/icon.jpg",
                }
            }),
            encoding="utf-8")
        generate("linux", project, linux, str(root / "linux" / "sample"))
        named = linux.read_text(encoding="utf-8")
        if "com.example.sample" not in named or "org.marino.sample" in named:
            fail("application.domain was not used as the application id")
        domain_desktop = root / "linux" / "share" / "applications" / "com.example.sample.desktop"
        if not domain_desktop.is_file():
            fail("application.domain did not name the desktop file")
        try:
            application_id(
                {"domain": "example.com", "id": "org.marino.sample"},
                "sample",
                True,
            )
        except SystemExit as error:
            if "does not match" not in str(error):
                fail("conflicting application.domain was unclear")
        else:
            fail("conflicting application.domain was accepted")
        if desktop.exists():
            fail("linux desktop file was kept after the icon was removed")
        if application_description({"name": "Sample", "description": "  "}, "sample") != "Sample":
            fail("blank description did not fall back to the name")
        try:
            application_description({"description": ["Vault"]}, "sample")
        except SystemExit as error:
            if "description" not in str(error):
                fail("description type error was unclear")
        else:
            fail("non-string description was accepted")
        try:
            icon_path(project, {"icon": "../secret.png"})
        except SystemExit:
            pass
        else:
            fail("icon path escape was accepted")
    print("make_icon self-test passed")


def main() -> None:
    if "--self-test" in sys.argv:
        self_test()
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-dir", required=True, type=Path)
    parser.add_argument("--print-icon", action="store_true")
    parser.add_argument("--print-application-id", action="store_true")
    parser.add_argument("--platform", choices=("web", "linux", "windows", "android"))
    parser.add_argument("--output", type=Path)
    parser.add_argument("--executable")
    args = parser.parse_args()
    if args.print_icon:
        print_icon(args.project_dir)
        return
    if args.print_application_id:
        print_application_id(args.project_dir)
        return
    if args.platform is None or args.output is None:
        fail("--platform and --output are required unless --print-icon is set.")
    generate(args.platform, args.project_dir, args.output, args.executable)
    if args.platform == "linux":
        install_user_desktop(args.output.parent)


if __name__ == "__main__":
    main()
