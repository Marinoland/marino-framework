#!/usr/bin/env python3
"""Check that a Marino project supports the platform being built.

The entry file may set `platforms` to the names it supports. When the field is
omitted, linux, windows, android, and web are all supported.
"""

import argparse
import json
import sys
import tempfile
from pathlib import Path

PLATFORMS = ("linux", "windows", "android", "web")


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(2)


def supported_platforms(entry: object, entry_name: str) -> list[str]:
    if not isinstance(entry, dict):
        fail(f"{entry_name} must contain an object.")
    if "platforms" not in entry:
        return list(PLATFORMS)
    platforms = entry["platforms"]
    if not isinstance(platforms, list) or not platforms:
        fail(
            f"{entry_name} platforms must list at least one of "
            "linux, windows, android, and web."
        )
    seen: list[str] = []
    for name in platforms:
        if not isinstance(name, str) or name not in PLATFORMS or name in seen:
            fail(
                f"{entry_name} platforms must list linux, windows, android, "
                "or web, without duplicates."
            )
        seen.append(name)
    return [name for name in PLATFORMS if name in seen]


def check_platform(entry_path: Path, platform: str) -> None:
    if platform not in PLATFORMS:
        fail(f"Unknown platform '{platform}'. Choose linux, windows, android, or web.")
    try:
        entry = json.loads(entry_path.read_text(encoding="utf-8"))
    except OSError as error:
        fail(f"Could not read {entry_path}: {error}")
    except json.JSONDecodeError as error:
        fail(f"Could not read {entry_path}: {error}")
    supported = supported_platforms(entry, entry_path.name)
    if platform in supported:
        return
    listed = ", ".join(supported)
    fail(f"This project does not support {platform}. It supports {listed}.")


def self_test() -> None:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        entry = root / "sample.mfproj"
        entry.write_text('{"application":{"name":"Sample"}}\n', encoding="utf-8")
        check_platform(entry, "android")
        entry.write_text(
            json.dumps({"platforms": ["web", "linux"]}) + "\n",
            encoding="utf-8",
        )
        check_platform(entry, "linux")
        try:
            check_platform(entry, "windows")
        except SystemExit as error:
            if error.code != 2:
                raise
        else:
            fail("windows was accepted for a linux and web project")
        for text in (
            '{"platforms":[]}',
            '{"platforms":["linux","linux"]}',
            '{"platforms":["desktop"]}',
            '{"platforms":"linux"}',
        ):
            entry.write_text(text + "\n", encoding="utf-8")
            try:
                check_platform(entry, "linux")
            except SystemExit as error:
                if error.code != 2:
                    raise
            else:
                fail(f"invalid platforms were accepted: {text}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--entry", type=Path, help="Path to the project entry file.")
    parser.add_argument("--platform", help="Platform being built.")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if args.entry is None or not args.platform:
        fail("An entry file and a platform are required.")
    check_platform(args.entry, args.platform)


if __name__ == "__main__":
    main()
