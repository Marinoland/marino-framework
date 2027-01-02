#!/usr/bin/env python3
"""Compare native world-fixture snapshots with the web oracle.

Stdout from a host command is one JSON object: {"calls": [...], "nodes": [...]}.
A missing binary is a skip. A different snapshot is a failure.

Looked-up commands, unless the matching environment variable is set:
  MARINO_WORLD_FIXTURE_LINUX    framework/platform/linux/build/world-fixture
  MARINO_WORLD_FIXTURE_WINDOWS  framework/platform/windows/world-fixture/bin/world-fixture.exe
  MARINO_WORLD_FIXTURE_ANDROID  framework/platform/android/world-fixture/world-fixture
"""

import json
import os
import subprocess
import sys
from pathlib import Path

TOLERANCE = 1e-4
FRAMEWORK = Path(__file__).resolve().parents[1]
FIXTURES = FRAMEWORK / "platform" / "web" / "fixtures"
WEB_RUNNER = FRAMEWORK / "platform" / "web" / "world-fixture.js"
HOSTS = (
    ("linux", "MARINO_WORLD_FIXTURE_LINUX", FRAMEWORK / "platform" / "linux" / "build" / "world-fixture"),
    ("windows", "MARINO_WORLD_FIXTURE_WINDOWS", FRAMEWORK / "platform" / "windows" / "world-fixture" / "bin" / "world-fixture.exe"),
    ("android", "MARINO_WORLD_FIXTURE_ANDROID", FRAMEWORK / "platform" / "android" / "world-fixture" / "world-fixture"),
)


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def command_for(name: str, variable: str, default: Path) -> Path | None:
    override = os.environ.get(variable, "").strip()
    path = Path(override) if override else default
    if path.is_file() and os.access(path, os.X_OK):
        return path
    print(f"skip {name}: {path} is not built")
    return None


def run_capture(command: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(command, check=False, capture_output=True, text=True)


def expect_of(fixture: Path) -> dict:
    document = json.loads(fixture.read_text(encoding="utf-8"))
    expect = document.get("expect", {})
    if expect is None:
        expect = {}
    if not isinstance(expect, dict):
        fail(f"{fixture.name} expect must be an object.")
    return expect


def compare_error(command: list[str], message: str) -> None:
    result = run_capture(command)
    if result.returncode == 0:
        fail(f"{' '.join(command)} was expected to fail: {message}")
    actual = result.stderr.strip()
    if actual != message:
        fail(f"{' '.join(command)} error {actual!r} != {message!r}")


def run_json(command: list[str]) -> dict:
    result = run_capture(command)
    if result.returncode != 0:
        detail = result.stderr.strip() or result.stdout.strip() or f"exit {result.returncode}"
        fail(f"{' '.join(command)} failed: {detail}")
    try:
        document = json.loads(result.stdout)
    except json.JSONDecodeError as error:
        fail(f"{' '.join(command)} did not print JSON: {error}")
    if not isinstance(document, dict):
        fail(f"{' '.join(command)} printed a JSON value that is not an object.")
    return document


def web_snapshot(fixture: Path) -> dict:
    return run_json(["node", str(WEB_RUNNER), str(fixture)])


def same_number(left: object, right: object) -> bool:
    if isinstance(left, bool) or isinstance(right, bool):
        return left == right
    if isinstance(left, (int, float)) and isinstance(right, (int, float)):
        return abs(float(left) - float(right)) <= TOLERANCE
    return left == right


def split_call(text: str) -> tuple[str, object] | None:
    for index, character in enumerate(text):
        if character not in "{[":
            continue
        try:
            return text[:index], json.loads(text[index:])
        except json.JSONDecodeError:
            continue
    return None


def differ_calls(expected: list, got: list) -> str:
    if not isinstance(got, list):
        return "calls must be an array"
    if len(got) != len(expected):
        return f"calls {got!r} != {expected!r}"
    for index, (want, have) in enumerate(zip(expected, got)):
        if want == have:
            continue
        wanted = split_call(want) if isinstance(want, str) else None
        actual = split_call(have) if isinstance(have, str) else None
        if wanted is not None and actual is not None and wanted[0] == actual[0]:
            difference = differ_value(wanted[1], actual[1], f"calls[{index}]")
            if not difference:
                continue
            return difference
        return f"calls[{index}] {have!r} != {want!r}"
    return ""


def differ(oracle: dict, actual: dict) -> str:
    for key in ("calls", "nodes"):
        if key not in actual:
            return f"missing {key}"
    difference = differ_calls(oracle["calls"], actual["calls"])
    if difference:
        return difference
    left = oracle["nodes"]
    right = actual["nodes"]
    if not isinstance(left, list) or not isinstance(right, list):
        return "nodes must be arrays"
    if len(left) != len(right):
        return f"node count {len(right)} != {len(left)}"
    for index, (expected, got) in enumerate(zip(left, right)):
        if not isinstance(expected, dict) or not isinstance(got, dict):
            return f"nodes[{index}] must be objects"
        for field in ("id", "x", "y", "z", "parent"):
            if field not in got:
                return f"nodes[{index}] missing {field}"
            if not same_number(expected.get(field), got.get(field)):
                return f"nodes[{index}].{field} {got.get(field)!r} != {expected.get(field)!r}"
    if "alpha" in oracle or "alpha" in actual:
        if "alpha" not in actual or "alpha" not in oracle:
            return "missing alpha"
        if not same_number(oracle.get("alpha"), actual.get("alpha")):
            return f"alpha {actual.get('alpha')!r} != {oracle.get('alpha')!r}"
    if "actions" in oracle:
        if "actions" not in actual:
            return "missing actions"
        difference = differ_value(oracle.get("actions"), actual.get("actions"), "actions")
        if difference:
            return difference
    return ""


def differ_value(expected: object, got: object, label: str) -> str:
    if isinstance(expected, dict):
        if not isinstance(got, dict):
            return f"{label} {got!r} != {expected!r}"
        if set(expected) != set(got):
            return f"{label} keys {sorted(got)!r} != {sorted(expected)!r}"
        for key in expected:
            difference = differ_value(expected[key], got[key], f"{label}.{key}")
            if difference:
                return difference
        return ""
    if isinstance(expected, list):
        if not isinstance(got, list) or len(got) != len(expected):
            return f"{label} {got!r} != {expected!r}"
        for index, item in enumerate(expected):
            difference = differ_value(item, got[index], f"{label}[{index}]")
            if difference:
                return difference
        return ""
    if not same_number(expected, got) and expected != got:
        return f"{label} {got!r} != {expected!r}"
    return ""


def main() -> None:
    if not FIXTURES.is_dir():
        fail(f"Missing fixtures directory {FIXTURES}")
    fixtures = sorted(FIXTURES.glob("*.json"))
    if not fixtures:
        fail(f"No fixtures in {FIXTURES}")
    hosts = []
    for name, variable, default in HOSTS:
        command = command_for(name, variable, default)
        if command is not None:
            hosts.append((name, command))
    for fixture in fixtures:
        expect = expect_of(fixture)
        error = expect.get("error")
        if isinstance(error, str):
            compare_error(["node", str(WEB_RUNNER), str(fixture)], error)
            for name, command in hosts:
                compare_error([str(command), str(fixture)], error)
                print(f"ok {name} {fixture.name}")
            continue
        oracle = web_snapshot(fixture)
        for name, command in hosts:
            actual = run_json([str(command), str(fixture)])
            difference = differ(oracle, actual)
            if difference:
                fail(f"fail {name} {fixture.name}: {difference}")
            print(f"ok {name} {fixture.name}")
    if not hosts:
        print("no native world-fixture binaries to compare")


if __name__ == "__main__":
    main()
