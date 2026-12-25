from __future__ import annotations

import argparse
from configparser import ConfigParser
import json
import os
from pathlib import Path
import tempfile
from typing import Any

from matrix import ioj_configure_presets, validate_preset_references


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
    # Unreal settings can repeat sections and array keys.
    engine = ConfigParser(strict=False, interpolation=None)
    engine.read(PRESET_DIRECTORY.parents[1] / "unreal/Config/DefaultEngine.ini", encoding="utf-8-sig")
    toolchain_version = engine["/Script/WindowsTargetPlatform.WindowsTargetSettings"]["ToolchainVersion"]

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
                "UE_PLATFORM": "Win64",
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
                "IOJ_WITH_UNREAL": False,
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
            "lispb-host", "Shared Release Lispb host tool", "windows-clang-cl",
            cacheVariables={"IOJ_LISPB_ONLY": True, "CMAKE_BUILD_TYPE": "Release"},
        ),
        configure(
            "win-x64-clangcl-debug-tidy", "Ioj Windows x64 clang-cl Debug + clang-tidy", "win-x64-clangcl-debug",
            binaryDir="${sourceDir}/out/build/win-x64-clangcl-debug/clang-tidy",
            cacheVariables={
                "IOJ_ENABLE_CLANG_TIDY": True,
                "IOJ_POLICY": "OFF",
                "IOJ_WITH_UNREAL": True,
                "UE_ROOT": "$env{UE_ROOT}",
                "CMAKE_DISABLE_PRECOMPILE_HEADERS": True,
                "CMAKE_EXPORT_COMPILE_COMMANDS": True,
            },
        ),
    ]
    document["buildPresets"] = [
        build("format", "lispb-host", "format"),
        build("lispb-host", "lispb-host", "lispb-host"),
        build("ioj-lean", "ioj-lean", "ioj"),
        build("task-start", "ioj", "task-start-build"),
        build("tool-tests", "win-x64-clangcl-debug", "developer-tools-build"),
        build("ioj", "ioj", "ioj-tests"),
        build("ioj-core-tests", "ioj", "ioj-core-tests"),
        build("ioj-simulation-tests", "ioj", "ioj-simulation-tests"),
        *(build(name, name, "ioj-tests") for name in variant_names),
        build(
            "codegen", "ioj",
            "lispb-host",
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
        workflow("format", "lispb-host", "format"),
        workflow("lispb-host", "lispb-host", "lispb-host"),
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
    validate_preset_references(document)
    return document


def make_unreal_document() -> dict[str, Any]:
    document = generated_header()
    document["include"] = ["base.json"]

    unreal_configurations = (
        ("unreal-debug-editor", "Debug Editor", "Debug", "Debug"),
        ("unreal-debug-game-editor", "DebugGame Editor", "Debug", "DebugGame"),
        ("unreal-development-editor", "Development Editor", "RelWithDebInfo", "Development"),
        ("unreal-shipping", "Shipping", "Release", "Shipping"),
        ("unreal-shipping-benchmarking", "Shipping with benchmarking", "Release", "Shipping"),
        ("unreal-test-editor", "Test Editor", "Release", "Test"),
    )

    configure_presets = [
        {
            "name": "unreal",
            "hidden": True,
            "inherits": "windows-clang-cl",
            "cacheVariables": {
                "CMAKE_C_FLAGS_RELEASE": "/O2 /DNDEBUG",
                "CMAKE_C_FLAGS_RELWITHDEBINFO": "/O2 /Zi /DNDEBUG",
                "CMAKE_CXX_FLAGS_RELEASE": "/O2 /DNDEBUG",
                "CMAKE_CXX_FLAGS_RELWITHDEBINFO": "/O2 /Zi /DNDEBUG",
                "CMAKE_UNITY_BUILD": True,
                "CMAKE_UNITY_BUILD_BATCH_SIZE": "32",
                "IOJ_WITH_UNREAL": True,
            },
        }
    ]

    for name, display_name, cmake_build_type, ue_configuration in unreal_configurations:
        configure_presets.append(
            configure(
                name, display_name, "unreal",
                cacheVariables={
                    "CMAKE_BUILD_TYPE": cmake_build_type,
                    "UE_CONFIGURATION": ue_configuration,
                    **({"IOJ_SHIPPING_BENCHMARKING": True} if name == "unreal-shipping-benchmarking" else {}),
                },
            )
        )

    unreal_names = [name for name, *_ in unreal_configurations]
    game_targets = {"unreal-shipping": "ioj-game", "unreal-shipping-benchmarking": "stage"}
    document["configurePresets"] = configure_presets
    document["buildPresets"] = [
        build("unreal-generate-worktree-code-debug-game", "unreal-debug-game-editor", "generate-code"),
        build("unreal-generate-worktree-code-development", "unreal-development-editor", "generate-code"),
        *(build(name, name, game_targets.get(name, "editor")) for name in unreal_names),
        build("unreal-debug-game-unit-prerequisites", "unreal-debug-game-editor", "unreal-unit-tests"),
        build("unreal-debug-game-tool-tests-build", "unreal-debug-game-editor", "developer-tools-build"),
        build("unreal-development-game", "unreal-development-editor", "ioj-game"),
        build("unreal-development-cook", "unreal-development-editor", "cook"),
        build("unreal-development-cook-incremental", "unreal-development-editor", "cook-incremental"),
        build("unreal-development-stage", "unreal-development-editor", "stage"),
        build("unreal-development-stage-existing", "unreal-development-editor", "stage-existing"),
        build("unreal-development-archive", "unreal-development-editor", "archive"),
        build("unreal-development-verify-package", "unreal-development-editor", "verify-package"),
        build("unreal-shipping-stage", "unreal-shipping", "stage"),
        build("unreal-shipping-archive", "unreal-shipping", "archive"),
        build("unreal-shipping-verify-package", "unreal-shipping", "verify-package"),
        build("unreal-shipping-installer", "unreal-shipping", "shipping-installer"),
    ]
    document["testPresets"] = [
        test(
            "unreal-debug-game-level-tests", "unreal-debug-game-editor",
            {"label": "^level$"},
            exclude={"label": "^developer-tool$"},
        ),
        test(
            "unreal-debug-game-unit-tests", "unreal-debug-game-editor",
            {"label": "^unit$"},
            exclude={"label": "^developer-tool$"},
        ),
        test(
            "unreal-debug-game-tests", "unreal-debug-game-editor",
            {"label": "^all$"},
            exclude={"name": "^(SandboxISMC\\.RenderTests|SandboxShaders\\.MaterialCompilation)$"},
        ),
        test("unreal-debug-game-full-tests", "unreal-debug-game-editor", {"label": "^(all|developer-tool)$"}),
        test("unreal-debug-game-usfloader-tests", "unreal-debug-game-editor", {"label": "^usfloader$"}),
        test("unreal-debug-game-all-unreal-tests", "unreal-debug-game-editor", {"label": "^unreal-all$"}),
    ]
    document["workflowPresets"] = [
        *(workflow(name, name, name) for name in unreal_names),
        workflow(
            "unreal-debug-game-unit-tests", "unreal-debug-game-editor",
            "unreal-debug-game-unit-prerequisites",
            tests=("unreal-debug-game-unit-tests",),
        ),
        workflow(
            "unreal-debug-game-tests", "unreal-debug-game-editor",
            "unreal-debug-game-unit-prerequisites",
            tests=("unreal-debug-game-tests",),
        ),
        workflow(
            "unreal-debug-game-full-tests", "unreal-debug-game-editor",
            "unreal-debug-game-unit-prerequisites",
            "unreal-debug-game-tool-tests-build",
            tests=("unreal-debug-game-full-tests",),
        ),
        workflow(
            "unreal-debug-game-usfloader-tests", "unreal-debug-game-editor",
            "unreal-debug-game-editor",
            tests=("unreal-debug-game-usfloader-tests",),
        ),
        workflow("unreal-development-cook", "unreal-development-editor", "unreal-development-cook"),
        workflow(
            "unreal-development-cook-incremental", "unreal-development-editor",
            "unreal-development-editor",
            "unreal-development-cook-incremental",
        ),
        workflow("unreal-development-cook-only", "unreal-development-editor", "unreal-development-cook-incremental"),
        workflow(
            "unreal-development-editor-cook-and-stage", "unreal-development-editor",
            "unreal-development-cook-incremental",
            "unreal-development-stage-existing",
        ),
        workflow(
            "unreal-development-staged-game", "unreal-development-editor",
            "unreal-development-editor",
            "unreal-development-game",
            "unreal-development-cook-incremental",
            "unreal-development-stage-existing",
        ),
        workflow(
            "unreal-development-package", "unreal-development-editor",
            "unreal-development-cook",
            "unreal-development-stage",
            "unreal-development-archive",
            "unreal-development-verify-package",
        ),
        workflow(
            "unreal-shipping-package", "unreal-shipping",
            "unreal-shipping-stage",
            "unreal-shipping-archive",
            "unreal-shipping-verify-package",
            description="Build, stage, archive, and verify Shipping using an existing Development cook",
        ),
        workflow(
            "unreal-shipping-installer", "unreal-shipping",
            "unreal-shipping-stage",
            "unreal-shipping-archive",
            "unreal-shipping-installer",
            description="Build a Win64 setup executable using the existing Development cook",
        ),
    ]
    validate_preset_references(document)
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
        build("ioj-headless", BENCHMARK_CONFIGURATION, "ioj-headless", "benchmark-tools-host"),
        build("frame-memory-level-benchmark", BENCHMARK_CONFIGURATION, "ioj-headless", "benchmark-tools-host"),
    ]
    document["testPresets"] = [
        test("ioj-soa", BENCHMARK_CONFIGURATION, {"name": "^(ioj-soa|lispb-tests$|lispb-generated-cpp-tests$)"}),
        test("frame-memory-level-benchmark", BENCHMARK_CONFIGURATION, {"label": "^frame-memory-level-benchmark$"}),
    ]
    document["workflowPresets"] = [
        workflow("ioj-soa", BENCHMARK_CONFIGURATION, "ioj-soa", tests=("ioj-soa",)),
        workflow("ioj-headless", BENCHMARK_CONFIGURATION, "ioj-headless"),
        workflow(
            "frame-memory-level-benchmark", BENCHMARK_CONFIGURATION,
            "frame-memory-level-benchmark",
            tests=("frame-memory-level-benchmark",),
        ),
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
        PRESET_DIRECTORY / "unreal.json": make_unreal_document(),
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
