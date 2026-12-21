#!/usr/bin/env python3
"""Read and validate application version metadata from a Marino entry file.

Reads `application.version` (default `"1.0"`) and `application.versionCode`
(default `1`) from `<project>/<project>.mfproj`.
"""

import argparse
import json
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_VERSION = "1.0"
DEFAULT_VERSION_CODE = 1
LEADING_NUMERIC_VERSION = re.compile(r"^\s*(\d+(?:\.\d+){0,3})")


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(2)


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


def application_version(application: dict) -> str:
    """Return the validated `application.version` string or default `1.0`."""
    raw = application.get("version")
    if raw is None:
        return DEFAULT_VERSION
    if not isinstance(raw, str):
        fail("application.version must be a non-empty string.")
    value = raw.strip()
    if not value or any(ord(character) < 32 for character in value):
        fail("application.version must be a non-empty string.")
    return value


def application_version_code(application: dict) -> int:
    """Return the validated positive integer `application.versionCode` or default `1`."""
    raw = application.get("versionCode")
    if raw is None:
        return DEFAULT_VERSION_CODE
    if isinstance(raw, bool) or not isinstance(raw, int) or raw < 1:
        fail("application.versionCode must be a positive integer.")
    return raw


def windows_assembly_version(version: str) -> str:
    """Convert `application.version` into a 4-part numeric Win32/CLR version."""
    match = LEADING_NUMERIC_VERSION.match(version)
    if not match:
        return "1.0.0.0"
    parts = [int(part) for part in match.group(1).split(".")]
    if any(part > 65534 for part in parts):
        return "1.0.0.0"
    while len(parts) < 4:
        parts.append(0)
    return ".".join(str(part) for part in parts)


def read_project_version(project_dir: Path) -> tuple[str, int]:
    project_name, config = load_entry(project_dir)
    application = application_record(config, f"{project_name}.mfproj")
    return application_version(application), application_version_code(application)


def expect_failure(callback) -> None:
    try:
        callback()
    except SystemExit as error:
        if error.code != 2:
            raise
    else:
        raise AssertionError("Expected validation failure")


def self_test() -> None:
    with tempfile.TemporaryDirectory() as temporary:
        project = Path(temporary) / "sample"
        project.mkdir()
        entry = project / "sample.mfproj"

        entry.write_text('{"application":{"name":"Sample"}}\n', encoding="utf-8")
        assert read_project_version(project) == ("1.0", 1)

        entry.write_text(
            json.dumps({
                "application": {
                    "name": "Sample",
                    "version": "2.3.4-beta",
                    "versionCode": 12,
                }
            }),
            encoding="utf-8",
        )
        version, code = read_project_version(project)
        assert version == "2.3.4-beta"
        assert code == 12
        assert windows_assembly_version(version) == "2.3.4.0"
        assert windows_assembly_version("1.0") == "1.0.0.0"
        assert windows_assembly_version("dev") == "1.0.0.0"
        assert windows_assembly_version("70000.1") == "1.0.0.0"

        for bad_version in ("", "   ", 1.0, True, "1.0\n2"):
            expect_failure(lambda value=bad_version: application_version({"version": value}))

        for bad_code in (0, -1, 1.5, "1", True, False):
            expect_failure(lambda value=bad_code: application_version_code({"versionCode": value}))
    print("app_version self-test passed")


def main() -> None:
    if "--self-test" in sys.argv:
        self_test()
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-dir", required=True, type=Path)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--print-version", action="store_true")
    group.add_argument("--print-version-code", action="store_true")
    group.add_argument("--print-windows-assembly-version", action="store_true")
    args = parser.parse_args()

    version, version_code = read_project_version(args.project_dir)
    if args.print_version:
        print(version)
    elif args.print_version_code:
        print(version_code)
    else:
        print(windows_assembly_version(version))


if __name__ == "__main__":
    main()
