from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import tempfile
from typing import Any

from matrix import ioj_configure_presets


PRESET_DIRECTORY = Path(__file__).resolve().parent
GENERATED_VENDOR = {
    "nukethebees.dev/preset-generator": {
        "generated": True,
        "source": "cmake/presets/generate.py",
        "warning": "Generated file. Do not edit manually.",
    }
}

CONFIGURATIONS = ("Debug", "Release")

BENCHMARK_CONFIGURATION = "ioj-benchmark"


def generated_header() -> dict[str, Any]:
    return {
        "version": 9,
        "vendor": GENERATED_VENDOR,
    }


def make_base_document() -> dict[str, Any]:
    toolchain_version = (PRESET_DIRECTORY.parent / "toolchains/msvc_version.txt").read_text().strip()

    document = generated_header()
    document["configurePresets"] = [
        {
            "name": "base",
            "hidden": True,
            "generator": "Ninja",
            "binaryDir": "${sourceDir}/out/build/${presetName}",
        },
        {
            "name": "windows-clang-cl",
            "hidden": True,
            "inherits": "base",
            "architecture": {"value": "x64", "strategy": "external"},
            "toolset": {"value": f"host=x64,version={toolchain_version}", "strategy": "external"},
            "condition": {"type": "equals", "lhs": "${hostSystemName}", "rhs": "Windows"},
            "toolchainFile": "${sourceDir}/cmake/toolchains/windows-clang-cl.cmake",
            "cacheVariables": {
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
    document["testPresets"] = [
        {
            "name": "test-base",
            "hidden": True,
            "output": {"outputOnFailure": True},
            "execution": {"noTestsAction": "error"},
        }
    ]
    return document


def configure(name: str, display: str, inherits: str, **settings: Any) -> dict[str, Any]:
    return {"name": name, "displayName": display, "inherits": inherits, **settings}


def build(name: str, config: str, *targets: str) -> dict[str, Any]:
    return {"name": name, "configurePreset": config, "targets": list(targets)}


def test(name: str, config: str, include: dict[str, str], **filters: dict[str, str]) -> dict[str, Any]:
    return {
        "name": name,
        "inherits": "test-base",
        "configurePreset": config,
        "filter": {"include": include, **filters},
    }


def workflow(name: str, config: str, *builds: str, tests: tuple[str, ...] = (), **metadata: str) -> dict[str, Any]:
    return {
        "name": name,
        **metadata,
        "steps": [
            {"type": "configure", "name": config},
            *({"type": "build", "name": step} for step in builds),
            *({"type": "test", "name": step} for step in tests),
        ],
    }


def make_ioj_document() -> dict[str, Any]:
    document = generated_header()
    document["include"] = ["base.json"]

    configure_presets: list[dict[str, Any]] = [
        {
            "name": "ioj-common",
            "hidden": True,
            "cacheVariables": {
                "IOJ_ENABLE_ASAN": False,
                "IOJ_ENABLE_PROFILING": True,
                "CMAKE_UNITY_BUILD": False,
            },
        }
    ]
    for configuration in CONFIGURATIONS:
        configure_presets.append(
            {
                "name": f"ioj-config-{configuration.lower()}",
                "hidden": True,
                "cacheVariables": {
                    "CMAKE_BUILD_TYPE": configuration,
                },
            }
        )

    variants = ioj_configure_presets(CONFIGURATIONS)
    variant_names = [preset["name"] for preset in variants]
    document["configurePresets"] = [
        *configure_presets,
        *variants,
        configure("ioj", "Ioj development (Windows x64 clang-cl Debug + Unity)", "win-x64-clangcl-debug-unity"),
        configure(
            "ioj-lean", "Game library without developer applications", "ioj",
            cacheVariables={"IOJ_BUILD_DEVELOPER_TOOLS": False},
        ),
        configure(
            "win-x64-clangcl-debug-tidy", "Ioj Windows x64 clang-cl Debug + clang-tidy", "win-x64-clangcl-debug",
            binaryDir="${sourceDir}/out/build/win-x64-clangcl-debug/clang-tidy",
            cacheVariables={
                "IOJ_ENABLE_CLANG_TIDY": True,
                "IOJ_POLICY": False,
                "CMAKE_DISABLE_PRECOMPILE_HEADERS": True,
                "CMAKE_EXPORT_COMPILE_COMMANDS": True,
            },
        ),
    ]
    document["buildPresets"] = [
        build("ioj-lean", "ioj-lean", "ioj"),
        build("task-start", "ioj", "task-start-build"),
        build("tool-tests", "win-x64-clangcl-debug", "developer-tools-build"),
        build("ioj", "ioj", "ioj-tests"),
        build("ioj-core-tests", "ioj", "ioj-core-tests"),
        build("ioj-simulation-tests", "ioj", "ioj-simulation-tests"),
        *(build(name, name, "ioj-tests") for name in variant_names),
        build(
            "codegen", "ioj",
            "lispb-tests",
            "lispb-generated-cpp-tests",
            "check-generated-code",
        ),
        build("generate-code", "ioj", "generate-code"),
    ]
    document["testPresets"] = [
        test("presets-check", "win-x64-clangcl-debug", {"name": "^CMake\\.Presets$"}),
        test("ioj-tests", "ioj", {"label": "^ioj$"}),
        test("tool-tests", "win-x64-clangcl-debug", {"label": "^developer-tool$"}),
        test("ioj-core-tests", "ioj", {"label": "^ioj-core$"}),
        test(
            "ioj-simulation-tests", "ioj",
            {"label": "^ioj-simulation$"},
            exclude={"label": "soak"},
        ),
        *(test(name, name, {"label": "^all$"}) for name in variant_names),
        test("codegen-tests", "ioj", {"label": "codegen"}),
    ]
    document["workflowPresets"] = [
        workflow("ioj-lean", "ioj-lean", "ioj-lean"),
        workflow("task-start", "ioj", "task-start"),
        workflow(
            "ioj-tests", "ioj",
            "ioj",
            tests=("ioj-tests",),
            displayName="Run the ioj validation suite",
        ),
        workflow(
            "tool-tests", "win-x64-clangcl-debug",
            "tool-tests",
            tests=("tool-tests", "presets-check"),
            displayName="Run standalone developer-tool tests",
        ),
        workflow("ioj-core-tests", "ioj", "ioj-core-tests", tests=("ioj-core-tests",)),
        workflow(
            "ioj-simulation-tests", "ioj",
            "ioj-simulation-tests",
            tests=("ioj-simulation-tests",),
        ),
        *(workflow(name, name, name, tests=(name,)) for name in variant_names),
        workflow("codegen", "ioj", "codegen", tests=("codegen-tests",)),
        workflow("generate-code", "ioj", "generate-code"),
    ]
    return document


def make_ioj_benchmark_document() -> dict[str, Any]:
    document = generated_header()
    document["include"] = ["ioj.json"]
    document["configurePresets"] = [
        configure(BENCHMARK_CONFIGURATION, "Ioj benchmarks (clang-cl Release + Unity)", "win-x64-clangcl-release-unity"),
    ]
    document["buildPresets"] = [
        build(
            "ioj-soa", BENCHMARK_CONFIGURATION,
            "ioj-soa-tests", "ioj-soa-benchmarks", "lispb-tests", "lispb-generated-cpp-tests",
        ),
        build("ioj-headless", BENCHMARK_CONFIGURATION, "ioj-headless"),
    ]
    document["testPresets"] = [
        test("ioj-soa", BENCHMARK_CONFIGURATION, {"name": "^(ioj-soa|lispb-tests$|lispb-generated-cpp-tests$)"}),
    ]
    document["workflowPresets"] = [
        workflow("ioj-soa", BENCHMARK_CONFIGURATION, "ioj-soa", tests=("ioj-soa",)),
        workflow("ioj-headless", BENCHMARK_CONFIGURATION, "ioj-headless"),
    ]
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

    documents = {
        PRESET_DIRECTORY / "base.json": make_base_document(),
        PRESET_DIRECTORY / "ioj.json": make_ioj_document(),
        PRESET_DIRECTORY / "ioj-benchmarks.json": make_ioj_benchmark_document(),
    }
    stale = False
    for path, document in documents.items():
        stale = update_file(path, serialize(document), arguments.check) or stale

    if arguments.check and stale:
        return 1
    if arguments.check:
        print("Generated CMake presets are up to date.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
