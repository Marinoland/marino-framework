#!/usr/bin/env python3
"""Check that each component compiles only its own units.

The host recipes (Linux CMake, the Windows project, and the Android source
sets) are the source lists. tools/capabilities.py names the same components,
parents, and split units. A selected component may include its own units and
the units of a component it depends on. It may not include a sibling unit.
"""

from __future__ import annotations

import json
import re
import sys
import tempfile
from dataclasses import dataclass, replace
from pathlib import Path

import capabilities

FRAMEWORK = Path(__file__).resolve().parent.parent
APPS = FRAMEWORK.parent / "apps"
LINUX = FRAMEWORK / "platform" / "linux"
WINDOWS_PROJECT = FRAMEWORK / "platform" / "windows" / "Marino.Windows.csproj"
ANDROID = FRAMEWORK / "platform" / "android" / "app"
HOSTS = ("linux", "windows", "android", "web")
SAMPLES = ("sudoku", "keyviper", "graphics2d")

# Linux units that share a parent translation unit. The macro must guard the
# implementation. The second string, when set, must appear when that macro is off.
GUARDED = {
    "file-picker": (
        "file_client.c",
        "MARINO_CAP_FILE_PICKER",
        "apply_dialog_filters(",
        "File pickers are not in this build.",
    ),
    "workspace-core": (
        "workspace_client.c",
        "MARINO_CAP_WORKSPACE_CORE",
        "workspace_projects(",
        "Workspace documents are not in this build.",
    ),
    "workspace-editor": (
        "workspace_client.c",
        "MARINO_CAP_WORKSPACE_EDITOR",
        "workspace_import(",
        "Workspace editor is not in this build.",
    ),
    "workspace-transport": (
        "workspace_client.c",
        "MARINO_CAP_WORKSPACE_TRANSPORT",
        "struct _BuildJob",
        "Workspace transport is not in this build.",
    ),
    "graphics-assets": (
        "graphics_mesh_assets.inc",
        "MARINO_CAP_GRAPHICS_ASSETS",
        "#if MARINO_CAP_GRAPHICS_ASSETS",
        None,
    ),
    "graphics-snapshot": (
        "graphics_snapshot.inc",
        "MARINO_CAP_GRAPHICS_SNAPSHOT",
        "#if MARINO_CAP_GRAPHICS_SNAPSHOT",
        None,
    ),
    "graphics-motion": (
        "graphics_motion.inc",
        "MARINO_CAP_GRAPHICS_MOTION",
        "#if MARINO_CAP_GRAPHICS_MOTION",
        None,
    ),
    "graphics-fx": (
        "graphics_pp8.inc",
        "MARINO_CAP_GRAPHICS_FX",
        "#if MARINO_CAP_GRAPHICS_FX",
        None,
    ),
    "graphics-tilemap": (
        "graphics_pp8.inc",
        "MARINO_CAP_GRAPHICS_TILEMAP",
        "#if MARINO_CAP_GRAPHICS_TILEMAP",
        None,
    ),
    "graphics-physics2d": (
        "graphics_world.c",
        "MARINO_CAP_GRAPHICS_PHYSICS2D",
        '#include "graphics_physics2d.inc"',
        "2D physics is not in this build.",
    ),
    "graphics-physics3d": (
        "graphics_world.c",
        "MARINO_CAP_GRAPHICS_PHYSICS3D",
        '#include "graphics_physics3d.inc"',
        "3D physics is not in this build.",
    ),
}

# Scene audio has no separate translation unit on these hosts.
# Windows motion lives in the graphics Motion file and is guarded there.
HOST_NOTES = {
    ("graphics-audio", "linux"): "scene audio in `graphics_world.c`",
    ("graphics-audio", "android"): "scene audio in `GraphicsWorld.kt`",
    ("graphics-motion", "windows"): "guarded in `GraphicsMotion.cs` (`MARINO_CAP_GRAPHICS_MOTION`)",
}
TEXT_GUARDS = (
    (FRAMEWORK / "platform/windows/GraphicsMotion.cs", "MARINO_CAP_GRAPHICS_MOTION"),
    (FRAMEWORK / "platform/windows/GraphicsWorld.cs", "MARINO_CAP_GRAPHICS_MOTION"),
)
WEB_WORLD = ("world-model.js", "world-sim.js", "world-late.js")


@dataclass(frozen=True)
class Unit:
    host: str
    file: str
    owner: str
    requires: frozenset[str]


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    raise SystemExit(1)


def cap_from_macro(token: str) -> str:
    name = token
    if name.startswith("MARINO_CAP_"):
        name = name[len("MARINO_CAP_") :]
    return name.lower().replace("_", "-")


def expected_requires(owner: str, host: str) -> frozenset[str]:
    # A child module is still copied on the web when the parent is left out.
    # Native compilers include the child only when the parent is selected too.
    if host == "web":
        return frozenset({owner})
    parent = capabilities.UNIT_PARENTS.get(owner)
    if parent:
        return frozenset({owner, parent})
    return frozenset({owner})


def parse_if_condition(stripped: str) -> tuple[set[str], set[str]]:
    if stripped.startswith("#ifndef "):
        return set(), {stripped.split()[1]}
    if stripped.startswith("#ifdef "):
        return {stripped.split()[1]}, set()
    expression = stripped[3:].strip()
    if expression.startswith("defined") or "||" in expression or "&&" in expression:
        return set(), set()
    if expression.startswith("!"):
        return set(), {expression[1:].strip()}
    token = expression.split()[0]
    if token.startswith("!"):
        return set(), {token[1:]}
    return {token}, set()


def guarded_texts(text: str, macro: str) -> tuple[str, str]:
    stack: list[list] = []
    true_lines: list[str] = []
    false_lines: list[str] = []
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("#if"):
            positive, negative = parse_if_condition(stripped)
            stack.append([positive, negative, False])
            continue
        if stripped.startswith("#else"):
            if not stack:
                fail(f"else without if while checking {macro}")
            stack[-1][2] = True
            continue
        if stripped.startswith("#endif"):
            if not stack:
                fail(f"endif without if while checking {macro}")
            stack.pop()
            continue
        positive: set[str] = set()
        negative: set[str] = set()
        for frame_positive, frame_negative, in_else in stack:
            if in_else:
                positive |= frame_negative
                negative |= frame_positive
            else:
                positive |= frame_positive
                negative |= frame_negative
        if macro in positive and macro not in negative:
            true_lines.append(line)
        if macro in negative and macro not in positive:
            false_lines.append(line)
    return "\n".join(true_lines), "\n".join(false_lines)


def recipe_problems() -> tuple[list[Unit], list[str]]:
    problems: list[str] = []
    units: list[Unit] = []
    seen: dict[tuple[str, str], str] = {}

    def add(host: str, filename: str, owner: str, requires: frozenset[str]) -> None:
        key = (host, filename)
        previous = seen.get(key)
        if previous is not None and previous != owner:
            problems.append(f"{host} {filename} is listed for {previous} and {owner}.")
            return
        if previous == owner:
            return
        seen[key] = owner
        units.append(Unit(host, filename, owner, requires))

    cmake = (LINUX / "CMakeLists.txt").read_text(encoding="utf-8")
    stack: list[str] = []
    for line in cmake.splitlines():
        stripped = line.strip()
        match = re.match(r"if\s*\(\s*(!?)\s*MARINO_CAP_([A-Z0-9_]+)\s*\)", stripped)
        if match:
            if match.group(1):
                stack.append("")
            else:
                stack.append(cap_from_macro(match.group(2)))
            continue
        if stripped.startswith("endif"):
            if stack:
                stack.pop()
            continue
        match = re.match(r"list\(\s*APPEND\s+MARINO_CAPABILITY_SOURCES\s+(.*)\)", stripped)
        if not match:
            continue
        owners = [name for name in stack if name]
        if len(owners) != 1:
            problems.append(f"Linux sources are not inside one capability: {stripped}")
            continue
        owner = owners[0]
        for filename in match.group(1).split():
            add("linux", filename, owner, expected_requires(owner, "linux"))

    project = WINDOWS_PROJECT.read_text(encoding="utf-8")
    has_caps: dict[str, str] = {}
    for line in project.splitlines():
        match = re.search(r"<(MarinoHas\w+)>.*Contains\(';([^']+);'\)", line)
        if match:
            has_caps[match.group(1)] = match.group(2)
    for line in project.splitlines():
        match = re.search(r'<Compile Remove="([^"]+)" Condition="([^"]+)" />', line)
        if not match:
            continue
        filename, condition = match.group(1), match.group(2)
        required: set[str] = set()
        for has_name in re.findall(r"MarinoHas[A-Za-z0-9]+", condition):
            cap = has_caps.get(has_name)
            if cap is None:
                problems.append(f"Windows condition uses unknown {has_name}: {filename}")
            else:
                required.add(cap)
        for token in re.findall(r"Contains\('(;[^']+;|[^']+)'\)", condition):
            name = token[1:-1] if token.startswith(";") else token
            if name not in capabilities.CAPABILITIES:
                problems.append(f"Windows condition names unknown component {name!r}: {filename}")
            else:
                required.add(name)
        if not required:
            problems.append(f"Windows {filename} has no component condition.")
            continue
        children = [name for name in required if capabilities.UNIT_PARENTS.get(name) in required]
        if len(children) == 1:
            owner = children[0]
        elif len(required) == 1:
            owner = next(iter(required))
        else:
            problems.append(f"Windows {filename} condition is ambiguous: {sorted(required)}")
            continue
        expected = expected_requires(owner, "windows")
        if required != set(expected):
            problems.append(
                f"Windows {filename} requires {sorted(required)}, expected {sorted(expected)}."
            )
        add("windows", filename, owner, expected)

    gradle = (ANDROID / "build.gradle.kts").read_text(encoding="utf-8")
    gradle_lines = gradle.splitlines()
    for index, line in enumerate(gradle_lines):
        stripped = line.strip()
        if not stripped.startswith("if (capabilityEnabled("):
            continue
        block = stripped
        if "java.srcDir" not in stripped and index + 1 < len(gradle_lines):
            block = f"{stripped} {gradle_lines[index + 1].strip()}"
        match = re.search(r'java\.srcDir\("([^"]+)"\)', block)
        if match is None:
            continue
        required = set(re.findall(r'capabilityEnabled\("([^"]+)"\)', block))
        directory = ANDROID / match.group(1)
        if not required:
            problems.append(f"Android source set has no capability: {match.group(1)}")
            continue
        children = [name for name in required if capabilities.UNIT_PARENTS.get(name) in required]
        if len(children) == 1:
            owner = children[0]
        elif len(required) == 1:
            owner = next(iter(required))
        else:
            problems.append(f"Android {match.group(1)} condition is ambiguous: {sorted(required)}")
            continue
        expected = expected_requires(owner, "android")
        if required != set(expected):
            problems.append(
                f"Android {match.group(1)} requires {sorted(required)}, expected {sorted(expected)}."
            )
        if not directory.is_dir():
            problems.append(f"Android source directory is missing: {match.group(1)}")
            continue
        sources = sorted(path.name for path in directory.rglob("*.kt"))
        if not sources:
            problems.append(f"Android source directory is empty: {match.group(1)}")
        for filename in sources:
            add("android", filename, owner, expected)

    web_owners: dict[str, str] = {}
    for name, filename in capabilities.WEB_FILES.items():
        web_owners[filename] = name
    for name, hosts in capabilities.COMPONENT_UNITS.items():
        for filename in hosts.get("web", []):
            previous = web_owners.get(filename)
            if previous is not None and previous != name:
                problems.append(f"web {filename} is listed for {previous} and {name}.")
            else:
                web_owners[filename] = name
    for filename in WEB_WORLD:
        web_owners[filename] = "graphics"
    for filename, owner in sorted(web_owners.items()):
        add("web", filename, owner, expected_requires(owner, "web"))

    for name, hosts in capabilities.COMPONENT_UNITS.items():
        if name not in capabilities.CAPABILITIES:
            problems.append(f"COMPONENT_UNITS names unknown component {name}.")
        for host, files in hosts.items():
            if host not in HOSTS:
                problems.append(f"COMPONENT_UNITS {name} has unknown host {host}.")
                continue
            if host == "linux" and not files:
                if name not in capabilities.LINUX_UNIT_GUARDS:
                    problems.append(f"{name} has no Linux file and no Linux guard.")
                continue
            for filename in files:
                if host == "linux" and filename.endswith(".inc"):
                    guarded = GUARDED.get(name)
                    if guarded is None or guarded[0] != filename:
                        problems.append(f"{name} Linux include {filename} has no guard.")
                    continue
                matches = [unit for unit in units if unit.host == host and unit.file == filename]
                if not matches:
                    problems.append(f"COMPONENT_UNITS {name} {host} {filename} is not in the host recipe.")
                    continue
                if matches[0].owner != name:
                    problems.append(
                        f"COMPONENT_UNITS says {name} owns {host} {filename}; "
                        f"the recipe says {matches[0].owner}."
                    )

    for name, (filename, macro) in capabilities.LINUX_UNIT_GUARDS.items():
        guarded = GUARDED.get(name)
        if guarded is None or guarded[0] != filename or guarded[1] != macro:
            problems.append(f"Linux guard for {name} does not match {filename} {macro}.")

    for path, macro in TEXT_GUARDS:
        if not path.is_file() or macro not in path.read_text(encoding="utf-8"):
            problems.append(f"{path.name} does not guard {macro}.")

    for name, (filename, macro, present, absent) in GUARDED.items():
        path = LINUX / filename
        if not path.is_file():
            problems.append(f"Missing Linux unit {filename} for {name}.")
            continue
        source = path.read_text(encoding="utf-8")
        enabled, disabled = guarded_texts(source, macro)
        if present.startswith("#if"):
            if present not in source or not enabled.strip():
                problems.append(f"{filename} does not guard its body with {macro}.")
        elif present not in enabled:
            problems.append(f"{filename} does not guard {present} with {macro}.")
        if absent is not None and absent not in disabled:
            problems.append(f"{filename} omits {absent!r} when {macro} is off.")

    known = set(capabilities.CAPABILITIES)
    for unit in units:
        if unit.owner not in known:
            problems.append(f"{unit.host} {unit.file} owner {unit.owner} is not a component.")
    return units, problems


def resolve(listed: list[str]) -> list[str]:
    with tempfile.TemporaryDirectory() as directory:
        project = Path(directory) / "probe"
        project.mkdir()
        (project / "probe.mfproj").write_text(
            json.dumps({"components": listed}),
            encoding="utf-8",
        )
        return capabilities.read_capabilities(project)


def selected_units(units: list[Unit], selected: list[str], host: str) -> list[str]:
    chosen = set(selected)
    return sorted(unit.file for unit in units if unit.host == host and unit.requires <= chosen)


def leak_problems(units: list[Unit], selected: list[str]) -> list[str]:
    chosen = set(selected)
    problems = []
    for unit in units:
        if unit.requires <= chosen and unit.owner not in chosen:
            problems.append(
                f"{unit.host} {unit.file} belongs to {unit.owner}, "
                f"which this selection does not include."
            )
    return problems


def web_problems(selected: list[str], units: list[Unit]) -> list[str]:
    reached = capabilities.reachable_web_files(selected)
    problems = []
    chosen = set(selected)
    for unit in units:
        if unit.host != "web":
            continue
        present = unit.file in reached
        wanted = unit.requires <= chosen
        if present and unit.owner not in chosen:
            problems.append(f"web reaches {unit.file}, owned by {unit.owner}.")
        elif present != wanted:
            state = "includes" if present else "omits"
            problems.append(f"web {state} {unit.file} for {', '.join(selected)}.")
    return problems


def apps() -> list[Path]:
    found = []
    for path in sorted(APPS.iterdir()):
        if path.is_dir() and (path / f"{path.name}.mfproj").is_file():
            found.append(path)
    return found


def binary_path(project: Path, host: str) -> Path:
    name = project.name
    build = project / "build"
    if host == "linux":
        return build / "linux" / name
    if host == "windows":
        return build / "windows" / "bin" / "Marino.Windows" / "debug" / f"{name}.dll"
    if host == "android":
        return build / "android" / "app" / "outputs" / "apk" / "debug" / f"{name}-debug.apk"
    return build / "web"


def directory_size(path: Path) -> int:
    total = 0
    for child in path.rglob("*"):
        if child.is_file():
            total += child.stat().st_size
    return total


def render_table(units: list[Unit]) -> str:
    rows = ["| Component | Depends on | Units |", "| --- | --- | --- |"]
    by_owner: dict[str, dict[str, list[str]]] = {
        name: {host: [] for host in HOSTS} for name in capabilities.CAPABILITIES
    }
    for unit in units:
        by_owner[unit.owner][unit.host].append(unit.file)
    for name in capabilities.CAPABILITIES:
        parent = capabilities.UNIT_PARENTS.get(name, "")
        cells = []
        for host in HOSTS:
            files = sorted(by_owner[name][host])
            note = HOST_NOTES.get((name, host))
            if files and note:
                text = ", ".join(f"`{item}`" for item in files) + f"; {note}"
            elif files:
                text = ", ".join(f"`{item}`" for item in files)
            elif note:
                text = note
            elif name in GUARDED and host == "linux":
                filename, macro, _present, _absent = GUARDED[name]
                text = f"guarded in `{filename}` (`{macro}`)"
            else:
                text = "none"
            cells.append(f"{host}: {text}")
        rows.append(f"| `{name}` | {parent} | {'; '.join(cells)} |")
    return "\n".join(rows)


def check_profiles(units: list[Unit]) -> list[str]:
    problems: list[str] = []
    profiles = {
        "file": ["file"],
        "docs": ["workspace", "-workspace-editor", "-workspace-transport"],
        "sprites": ["graphics", "-graphics-assets", "-graphics-snapshot"],
    }
    absent = {
        "file": {
            "windows": ["FilePicker.cs", "WorkspaceApi.cs", "WorkspaceCore.cs"],
            "android": ["FilePicker.kt", "WorkspaceApi.kt", "WorkspaceCore.kt"],
            "linux": ["workspace_client.c"],
            "web": ["file-picker.js", "workspace-api.js", "workspace-core.js"],
        },
        "docs": {
            "windows": ["WorkspaceEditor.cs", "WorkspaceTransport.cs"],
            "android": ["WorkspaceEditor.kt", "WorkspaceTransport.kt"],
            "web": ["workspace-editor.js", "workspace-transport.js"],
        },
        "sprites": {
            "windows": ["GraphicsMeshAssets.cs", "GraphicsMaterials.cs", "GraphicsPool.cs", "GraphicsSnapshot.cs"],
            "android": ["GraphicsAssets.kt", "GraphicsSnapshot.kt"],
            "web": ["graphics-assets.js", "graphics-snapshot.js"],
        },
    }
    for label, listed in profiles.items():
        selected = resolve(listed)
        problems.extend(leak_problems(units, selected))
        problems.extend(web_problems(selected, units))
        for host, names in absent[label].items():
            present = set(selected_units(units, selected, host))
            if host == "web":
                present = capabilities.reachable_web_files(selected)
            for name in names:
                if name in present:
                    problems.append(f"{label} {host} includes {name}.")
    file_selected = resolve(["file"])
    if "file_client.c" not in selected_units(units, file_selected, "linux"):
        problems.append("file omits file_client.c.")
    if "file-api.js" not in capabilities.reachable_web_files(file_selected):
        problems.append("file omits file-api.js.")
    if "file-hooks.js" not in capabilities.reachable_web_files(file_selected):
        problems.append("file omits file-hooks.js.")
    return problems


def regression_problems(units: list[Unit]) -> list[str]:
    broken = []
    for unit in units:
        if unit.host == "windows" and unit.file == "WorkspaceCore.cs":
            broken.append(replace(unit, requires=frozenset({"file"})))
        else:
            broken.append(unit)
    caught = leak_problems(broken, resolve(["file"]))
    if not any("WorkspaceCore.cs" in item for item in caught):
        return ["A file build that pulls WorkspaceCore.cs was accepted."]
    cmake = (LINUX / "CMakeLists.txt").read_text(encoding="utf-8")
    mutated = cmake.replace(
        "list(APPEND MARINO_CAPABILITY_SOURCES file_client.c)",
        "list(APPEND MARINO_CAPABILITY_SOURCES file_client.c workspace_client.c)",
    )
    if mutated == cmake:
        return ["Could not find the Linux file source list to test a regression."]
    owners: dict[str, str] = {}
    stack: list[str] = []
    duplicated = False
    for line in mutated.splitlines():
        stripped = line.strip()
        match = re.match(r"if\s*\(\s*(!?)\s*MARINO_CAP_([A-Z0-9_]+)\s*\)", stripped)
        if match:
            stack.append("" if match.group(1) else cap_from_macro(match.group(2)))
            continue
        if stripped.startswith("endif") and stack:
            stack.pop()
            continue
        match = re.match(r"list\(\s*APPEND\s+MARINO_CAPABILITY_SOURCES\s+(.*)\)", stripped)
        if not match:
            continue
        owner = next(name for name in stack if name)
        for filename in match.group(1).split():
            previous = owners.get(filename)
            if previous is not None and previous != owner:
                duplicated = True
            owners[filename] = owner
    declared = capabilities.COMPONENT_UNITS["workspace"]["linux"]
    if "workspace_client.c" not in declared:
        return ["workspace does not declare workspace_client.c."]
    if not duplicated and owners.get("workspace_client.c") == "workspace":
        return ["Pulling workspace_client.c into file was accepted."]
    return []


def print_matrix(units: list[Unit]) -> None:
    for project in apps():
        selected = capabilities.read_capabilities(project)
        print(f"{project.name}: {', '.join(selected)}")
        for host in HOSTS:
            names = selected_units(units, selected, host)
            binary = binary_path(project, host)
            shown = ", ".join(names) if names else "(none)"
            print(f"  {host}: {shown}")
            print(f"  {host} binary: {binary}")


def print_sizes() -> None:
    missing = False
    for name in SAMPLES:
        project = APPS / name
        selected = capabilities.read_capabilities(project)
        print(f"{name}: {', '.join(selected)}")
        for host in HOSTS:
            path = binary_path(project, host)
            if host == "web":
                if not path.is_dir():
                    print(f"  {host}: missing {path}")
                    missing = True
                    continue
                print(f"  {host}: {directory_size(path)} bytes  {path}")
                continue
            if not path.is_file():
                print(f"  {host}: missing {path}")
                missing = True
                continue
            print(f"  {host}: {path.stat().st_size} bytes  {path}")
    if missing:
        fail("A sample output is missing.")


def main() -> None:
    sizes = "--sizes" in sys.argv
    table = "--table" in sys.argv
    units, problems = recipe_problems()
    problems.extend(check_profiles(units))
    problems.extend(regression_problems(units))
    for project in apps():
        selected = capabilities.read_capabilities(project)
        problems.extend(leak_problems(units, selected))
        problems.extend(web_problems(selected, units))
    if problems:
        for item in problems:
            print(item, file=sys.stderr)
        raise SystemExit(1)
    if table:
        print(render_table(units))
        return
    print(f"component matrix ok ({len(apps())} apps)")
    print_matrix(units)
    if sizes:
        print_sizes()


if __name__ == "__main__":
    main()
