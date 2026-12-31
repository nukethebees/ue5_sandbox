from __future__ import annotations

import argparse
from itertools import product
import json
import os
from pathlib import Path
import tempfile
from typing import Any


PRESET_DIRECTORY = Path(__file__).resolve().parent
GENERATED_VENDOR = {
    "nukethebees.dev/preset-generator": {
        "generated": True,
        "source": "cmake/presets/generate.py",
        "warning": "Generated file. Do not edit manually.",
    }
}

PRESET_FILE = PRESET_DIRECTORY.parent.parent / "CMakePresets.json"


def make_document() -> dict[str, Any]:
    toolchain_version = (PRESET_DIRECTORY.parent / "toolchains/msvc_version.txt").read_text().strip()
    document: dict[str, Any] = {
        "version": 9,
        "cmakeMinimumRequired": {"major": 4, "minor": 4, "patch": 2},
        "vendor": GENERATED_VENDOR,
    }
    document["configurePresets"] = [
        {
            "name": "base",
            "hidden": True,
            "generator": "Ninja",
            "binaryDir": "${sourceDir}/out/build/${presetName}",
            "architecture": {"value": "x64", "strategy": "external"},
            "toolset": {"value": f"host=x64,version={toolchain_version}", "strategy": "external"},
            "condition": {"type": "equals", "lhs": "${hostSystemName}", "rhs": "Windows"},
            "toolchainFile": "${sourceDir}/cmake/toolchains/windows-clang-cl.cmake",
            "cacheVariables": {
                "IOJ_ENABLE_PROFILING": True,
                "IOJ_BUILD_DEVELOPER_TOOLS": True,
                "CMAKE_UNITY_BUILD_BATCH_SIZE": "8",
                "CMAKE_C_COMPILER_LAUNCHER": "ccache;compiler_check=content",
                "CMAKE_CXX_COMPILER_LAUNCHER": "ccache;compiler_check=content;sloppiness=pch_defines,time_macros",
            },
            "vendor": {
                "microsoft.com/VisualStudioSettings/CMake/1.0": {
                    "intelliSenseMode": "windows-clangcl-x64",
                    "intelliSenseOptions": {"useCompilerDefaults": False},
                }
            },
        },
    ]
    document["buildPresets"] = [
        {
            "name": "build-base",
            "hidden": True,
            "targets": ["ioj-tests", "ioj-soa-benchmarks", "developer-tools-build"],
        }
    ]
    document["testPresets"] = [
        {
            "name": "test-base",
            "hidden": True,
            "output": {"outputOnFailure": True},
            "execution": {"noTestsAction": "error"},
        }
    ]
    document["workflowPresets"] = []
    configurations = ("Debug", "Release", "RelWithDebInfo")
    for config, asan, unity in product(configurations, (False, True), (False, True)):
        name = f"win-x64-clangcl-{config.lower()}"
        if asan:
            name += "-asan"
        if unity:
            name += "-unity"

        preset: dict[str, Any] = {
            "name": name,
            "inherits": "base",
            "cacheVariables": {
                "CMAKE_BUILD_TYPE": config,
                "IOJ_ENABLE_ASAN": asan,
                "CMAKE_UNITY_BUILD": unity,
            },
        }
        if asan and unity:
            preset["environment"] = {"ASAN_OPTIONS": "detect_odr_violation=0"}
        document["configurePresets"].append(preset)
        document["buildPresets"].append({"name": name, "inherits": "build-base", "configurePreset": name})

        test_name = f"{name}-test"
        document["testPresets"].append({"name": test_name, "inherits": "test-base", "configurePreset": name})
        steps = [{"type": "configure", "name": name}, {"type": "build", "name": name}]
        document["workflowPresets"].append({"name": name, "steps": steps})
        document["workflowPresets"].append({"name": test_name, "steps": [*steps, {"type": "test", "name": test_name}]})

    return document


def serialize(document: dict[str, Any]) -> str:
    return json.dumps(document, indent=2, ensure_ascii=False) + "\n"


def update_file(path: Path, contents: str, check: bool) -> bool:
    existing = path.read_text(encoding="utf-8") if path.exists() else None
    if existing == contents:
        return False
    if check:
        print(f"Out of date: {path.relative_to(PRESET_DIRECTORY.parent.parent)}")
        return True

    with tempfile.NamedTemporaryFile(
        "w",
        encoding="utf-8",
        newline="\n",
        dir=path.parent,
        prefix=f".{path.name}.",
        delete=False,
    ) as temporary_file:
        temporary_file.write(contents)
        temporary_path = Path(temporary_file.name)
    os.replace(temporary_path, path)
    print(f"Generated {path.relative_to(PRESET_DIRECTORY.parent.parent)}")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate CMake preset files.")
    parser.add_argument(
        "--check",
        action="store_true",
        help="Report stale generated files without updating them.",
    )
    arguments = parser.parse_args()

    changed = update_file(PRESET_FILE, serialize(make_document()), arguments.check)
    if arguments.check and changed:
        return 1
    if arguments.check:
        print("Generated CMake presets are up to date.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
