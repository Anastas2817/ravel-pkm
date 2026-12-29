#!/usr/bin/env python3
"""Architecture layer checks for Ravel (docs/architecture.md section 1.3).

Modes:
  (default)                     check explicit project includes against policy
  --self-test                   verify parser, policy and compile-DB checker
  --check-ui-compile-db PATH    verify ui/*.cpp do not receive storage/include

tests/ and fuzz/ are integration consumers and are intentionally outside LAYERS.
"""

from __future__ import annotations

import json
import re
import shlex
import sys
from pathlib import Path, PurePath

ROOT = Path(__file__).resolve().parents[1]
LAYERS = ("core", "storage", "app", "ui", "cli")
HEADER_SUFFIXES = {".hpp", ".h", ".hh"}
SOURCE_SUFFIXES = {".cpp", ".cc", ".cxx"} | HEADER_SUFFIXES

INCLUDE_DIRECTIVE_RE = re.compile(r"^\s*#\s*include\b(.*)$")
INCLUDE_LITERAL_RE = re.compile(r'^\s*(?:<([^>]+)>|"([^"]+)")')


def allowed(src_layer: str, hdr_layer: str, hdr_name: str) -> bool:
    """Compile/include allowlist between project layers (explicit includes only)."""
    if src_layer == "core":
        return hdr_layer == "core"
    if src_layer == "storage":
        return hdr_layer == "storage" or (
            hdr_layer == "core" and hdr_name == "graphsnapshot.hpp"
        )
    if src_layer == "app":
        return hdr_layer in {"app", "core", "storage"}
    if src_layer == "ui":
        return (
            hdr_layer == "ui"
            or (hdr_layer == "app" and hdr_name == "controller.hpp")
            or (hdr_layer == "core" and hdr_name == "types.hpp")
        )
    if src_layer == "cli":
        return hdr_layer == "cli" or (
            hdr_layer == "app" and hdr_name == "controller.hpp"
        )
    raise AssertionError(f"Unknown layer: {src_layer}")


def build_header_index(root: Path) -> dict[str, tuple[str, str]]:
    """Map project header basename -> (layer, basename); fail on duplicate names."""
    index: dict[str, tuple[str, str]] = {}
    origins: dict[str, Path] = {}
    for layer in LAYERS:
        base = root / layer
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if not p.is_file() or p.suffix not in HEADER_SUFFIXES:
                continue
            if p.name in index:
                raise ValueError(
                    f"Duplicate header basename {p.name!r}: "
                    f"{origins[p.name]} and {p} — rename to disambiguate"
                )
            index[p.name] = (layer, p.name)
            origins[p.name] = p
    return index


def check_source(text: str, src_layer: str, label: str, index) -> list[str]:
    errors: list[str] = []
    for lineno, line in enumerate(text.splitlines(), 1):
        directive = INCLUDE_DIRECTIVE_RE.match(line)
        if not directive:
            continue
        literal = INCLUDE_LITERAL_RE.match(directive.group(1))
        if not literal:
            errors.append(f"{label}:{lineno}: non-literal #include is forbidden: {line.strip()}")
            continue
        spec = literal.group(1) or literal.group(2)
        name = PurePath(spec.replace("\\", "/")).name
        if name not in index:
            continue  # external dependency (Qt, STL, nlohmann/json, ...)
        hdr_layer, hdr_name = index[name]
        if not allowed(src_layer, hdr_layer, hdr_name):
            errors.append(
                f"{label}:{lineno}: {src_layer} must not include {spec!r} "
                f"({hdr_layer}/{hdr_name})"
            )
    return errors


def _compile_args(entry: dict) -> list[str]:
    if "arguments" in entry:
        return list(entry["arguments"])
    cmd = entry["command"]
    if "\\" in cmd:
        # posix=False keeps backslashes; strip surrounding double quotes.
        raw = shlex.split(cmd, posix=False)
        return [a[1:-1] if len(a) >= 2 and a[0] == '"' and a[-1] == '"' else a for a in raw]
    return shlex.split(cmd)


def _unquote(value: str) -> str:
    return value[1:-1] if len(value) >= 2 and value[0] == '"' and value[-1] == '"' else value


def _include_dirs(args: list[str]) -> list[str]:
    dirs: list[str] = []
    i = 0
    while i < len(args):
        arg = args[i]
        if arg in ("-I", "/I") and i + 1 < len(args):
            dirs.append(_unquote(args[i + 1]))
            i += 2
            continue
        if arg.startswith("-I") and len(arg) > 2:
            dirs.append(_unquote(arg[2:]))
        elif arg.startswith("/I") and len(arg) > 2:
            dirs.append(_unquote(arg[2:]))
        i += 1
    return dirs


def check_ui_compile_entries(entries: list[dict], storage_inc: Path) -> list[str]:
    """Forbid -I pointing to storage/include in UI translation units."""
    target_inc = storage_inc.resolve()
    errors: list[str] = []
    for entry in entries:
        file_norm = str(entry.get("file", "")).replace("\\", "/")
        if "/ui/" not in f"/{file_norm.lstrip('/')}" and not file_norm.startswith("ui/"):
            continue
        workdir = Path(entry.get("directory", "."))
        for inc in _include_dirs(_compile_args(entry)):
            if (workdir / inc).resolve() == target_inc:
                errors.append(
                    f"{entry['file']}: compile command receives storage/include "
                    f"via -I{inc}"
                )
    return errors


def self_test() -> None:
    # Policy matrix coverage.
    assert allowed("core", "core", "graph.hpp")
    assert not allowed("core", "storage", "storage.hpp")
    assert not allowed("core", "app", "controller.hpp")
    assert not allowed("core", "ui", "mainwindow.hpp")

    assert allowed("storage", "storage", "storage.hpp")
    assert allowed("storage", "core", "graphsnapshot.hpp")
    assert not allowed("storage", "core", "graph.hpp")
    assert not allowed("storage", "core", "types.hpp")
    assert not allowed("storage", "app", "controller.hpp")

    assert allowed("app", "core", "graph.hpp")
    assert allowed("app", "storage", "storage.hpp")
    assert not allowed("app", "ui", "mainwindow.hpp")

    assert allowed("ui", "ui", "mainwindow.hpp")
    assert allowed("ui", "app", "controller.hpp")
    assert allowed("ui", "core", "types.hpp")
    assert not allowed("ui", "core", "graph.hpp")
    assert not allowed("ui", "core", "algorithms.hpp")
    assert not allowed("ui", "core", "graphsnapshot.hpp")
    assert not allowed("ui", "app", "command.hpp")
    assert not allowed("ui", "storage", "storage.hpp")

    assert allowed("cli", "app", "controller.hpp")
    assert not allowed("cli", "storage", "storage.hpp")
    assert not allowed("cli", "core", "graph.hpp")

    # Parser behavior against a synthetic index (not a pass-through regex).
    index = {
        "graph.hpp": ("core", "graph.hpp"),
        "types.hpp": ("core", "types.hpp"),
        "graphsnapshot.hpp": ("core", "graphsnapshot.hpp"),
        "storage.hpp": ("storage", "storage.hpp"),
        "controller.hpp": ("app", "controller.hpp"),
        "command.hpp": ("app", "command.hpp"),
        "ui_helper.hpp": ("ui", "ui_helper.hpp"),
    }
    ok_text = (
        '#include "ui_helper.hpp"\n'
        "#include <controller.hpp>\n"
        '#include "../core/include/types.hpp"\n'
        "#include <QWidget>\n"
        "#include <vector>\n"
    )
    assert check_source(ok_text, "ui", "ui/src/a.cpp", index) == []

    bad_text = (
        '#include "graph.hpp"\n'
        "#include <graph.hpp>\n"
        '#include "../core/include/graph.hpp"\n'
        '#include "command.hpp"\n'
        '#include "storage.hpp"\n'
        "#include GRAPH_HEADER\n"
        '#include MACRO "graph.hpp"\n'
    )
    found = check_source(bad_text, "ui", "ui/src/b.cpp", index)
    # 5 disallowed project headers + 2 macro/non-literal forms.
    assert len(found) == 7, found
    storage_bad = check_source(
        '#include "graph.hpp"\n#include "graphsnapshot.hpp"\n',
        "storage",
        "storage/src/s.cpp",
        index,
    )
    assert len(storage_bad) == 1, storage_bad
    assert check_source("#include <QWidget>\n", "core", "core/src/x.cpp", index) == []

    # Duplicate basename detection on a real temp tree.
    import tempfile

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        for layer in ("core", "ui"):
            (root / layer / "include").mkdir(parents=True)
        (root / "core" / "include" / "dup.hpp").write_text("", encoding="utf-8")
        (root / "ui" / "include" / "dup.hpp").write_text("", encoding="utf-8")
        try:
            build_header_index(root)
        except ValueError:
            pass
        else:
            raise AssertionError("Duplicate header basename must fail")

    # compile_commands.json -I extraction and storage/include detection.
    storage_inc = (Path.cwd() / "storage" / "include").resolve()
    clean_inc = (Path.cwd() / "core" / "include").resolve()
    ui_file = str((Path.cwd() / "ui" / "src" / "mainwindow.cpp").resolve())
    entries = [
        {"file": ui_file, "directory": str(Path.cwd()), "command": f"c++ -I{storage_inc} -c {ui_file}"},
        {"file": ui_file, "directory": str(Path.cwd()), "arguments": ["c++", "-I", str(clean_inc), "-c", ui_file]},
        {"file": ui_file, "directory": str(Path.cwd()), "command": f'c++ -I"{storage_inc}" -c {ui_file}'},
    ]
    assert len(check_ui_compile_entries([entries[0], entries[2]], storage_inc)) == 2
    assert check_ui_compile_entries(entries[1:2], storage_inc) == []


def main(argv: list[str]) -> int:
    if "--self-test" in argv:
        self_test()
        print("OK: check_layers.py self-test passed")
        return 0

    if "--check-ui-compile-db" in argv:
        pos = argv.index("--check-ui-compile-db")
        if pos + 1 >= len(argv):
            print("Usage: check_layers.py --check-ui-compile-db <compile_commands.json>", file=sys.stderr)
            return 2
        db_path = Path(argv[pos + 1])
        entries = json.loads(db_path.read_text(encoding="utf-8"))
        errors = check_ui_compile_entries(entries, ROOT / "storage" / "include")
        if errors:
            print("\n".join(errors), file=sys.stderr)
            return 1
        print("OK: UI compile commands do not include storage/include")
        return 0

    try:
        index = build_header_index(ROOT)
    except ValueError as exc:
        print(f"Layer check failed: {exc}", file=sys.stderr)
        return 1

    found: list[str] = []
    for layer in LAYERS:
        base = ROOT / layer
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if p.is_file() and p.suffix in SOURCE_SUFFIXES:
                found.extend(check_source(p.read_text(encoding="utf-8"), layer, str(p.relative_to(ROOT)), index))

    if found:
        print("ARCHITECTURE LAYER TEST FAILED:\n" + "\n".join(found), file=sys.stderr)
        print("Allowed matrix: docs/architecture.md section 1.3", file=sys.stderr)
        return 1
    print("OK: layer include dependencies satisfy policy")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
