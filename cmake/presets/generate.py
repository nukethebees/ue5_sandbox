from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import tempfile
from typing import Any

from matrix import native_configure_presets, validate_preset_references


PRESET_DIRECTORY = Path(__file__).resolve().parent
GENERATED_VENDOR = {
    "nukethebees.dev/preset-generator": {
        "generated": True,
        "source": "cmake/presets/generate.py",
        "warning": "Generated file. Do not edit manually.",
    }
}

CONFIGURATIONS = ("Debug", "Release")

BENCHMARK_CONFIGURATION = "native-benchmark"


def generated_header() -> dict[str, Any]:
    return {
        "version": 9,
        "vendor": GENERATED_VENDOR,
    }


def make_base_document() -> dict[str, Any]:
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
            "condition": {"type": "equals", "lhs": "${hostSystemName}", "rhs": "Windows"},
            "toolchainFile": "${sourceDir}/cmake/toolchains/windows-clang-cl.cmake",
            "cacheVariables": {
                "UE_PLATFORM": "Win64",
                "CMAKE_C_COMPILER_LAUNCHER": "ccache;compiler_check=content",
                "CMAKE_CXX_COMPILER_LAUNCHER": "ccache;compiler_check=content;sloppiness=pch_defines,time_macros",
            },
            "vendor": {
                "microsoft.com/VisualStudioSettings/CMake/1.0": {
                    "intelliSenseMode": "windows-clang-x64",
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


def make_native_document() -> dict[str, Any]:
    document = generated_header()
    document["include"] = ["base.json"]

    configure_presets: list[dict[str, Any]] = [
        {
            "name": "native-common",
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
                "name": f"native-config-{configuration.lower()}",
                "hidden": True,
                "cacheVariables": {
                    "CMAKE_BUILD_TYPE": configuration,
                },
            }
        )

    variants = native_configure_presets(CONFIGURATIONS)
    variant_names = [preset["name"] for preset in variants]
    document["configurePresets"] = [
        *configure_presets,
        *variants,
        configure("native", "Native development (Windows x64 clang-cl Debug + Unity)", "win-x64-clangcl-debug-unity"),
        configure(
            "native-lean", "Native libraries without developer applications", "native",
            cacheVariables={"IOJ_BUILD_DEVELOPER_TOOLS": False},
        ),
        configure(
            "lispb-host", "Shared Release Lispb host tool", "windows-clang-cl",
            cacheVariables={"IOJ_LISPB_ONLY": True, "CMAKE_BUILD_TYPE": "Release"},
        ),
        configure(
            "win-x64-clangcl-debug-tidy", "Native Windows x64 clang-cl Debug + clang-tidy", "win-x64-clangcl-debug",
            binaryDir="${sourceDir}/out/build/win-x64-clangcl-debug/clang-tidy",
            cacheVariables={
                "IOJ_ENABLE_CLANG_TIDY": True,
                "IOJ_NATIVE_POLICY": "OFF",
                "IOJ_WITH_UNREAL": True,
                "UE_ROOT": "$env{UE_ROOT}",
                "CMAKE_DISABLE_PRECOMPILE_HEADERS": True,
                "CMAKE_EXPORT_COMPILE_COMMANDS": True,
            },
        ),
    ]
    document["buildPresets"] = [
        build("format", "lispb-host", "format"),
        build("lispb-host", "lispb-host", "lispb"),
        build("native-lean", "native-lean", "native-core", "native-simulation"),
        build("task-start", "native", "task-start-build"),
        build("tool-tests", "win-x64-clangcl-debug", "developer-tools-build"),
        build("native", "native", "native-tests"),
        build("native-core-tests", "native", "native-core-tests"),
        build("native-simulation-tests", "native", "native-simulation-tests"),
        *(build(name, name, "native-tests") for name in variant_names),
        build(
            "codegen", "native",
            "lispb",
            "codegen-tests",
            "slate-codegen-tests",
            "kernel-codegen-tests",
            "check-generated-code",
        ),
        build("generate-code", "native", "generate-code"),
    ]
    document["testPresets"] = [
        test("presets-check", "win-x64-clangcl-debug", {"name": "^CMake\\.Presets$"}),
        test("native-tests", "native", {"label": "^native$"}),
        test("tool-tests", "win-x64-clangcl-debug", {"label": "^developer-tool$"}),
        test("native-core-tests", "native", {"label": "^native-core$"}),
        test(
            "native-simulation-tests", "native",
            {"label": "^native-simulation$"},
            exclude={"label": "soak|compile-contract"},
        ),
        *(test(name, name, {"label": "^all$"}) for name in variant_names),
        test("codegen-tests", "native", {"label": "codegen"}),
    ]
    document["workflowPresets"] = [
        workflow("format", "lispb-host", "format"),
        workflow("lispb-host", "lispb-host", "lispb-host"),
        workflow("native-lean", "native-lean", "native-lean"),
        workflow("task-start", "native", "task-start"),
        workflow(
            "native-tests", "native",
            "native",
            tests=("native-tests",),
            displayName="Run the native validation suite",
        ),
        workflow(
            "tool-tests", "win-x64-clangcl-debug",
            "tool-tests",
            tests=("tool-tests", "presets-check"),
            displayName="Run standalone developer-tool tests",
        ),
        workflow("native-core-tests", "native", "native-core-tests", tests=("native-core-tests",)),
        workflow(
            "native-simulation-tests", "native",
            "native-simulation-tests",
            tests=("native-simulation-tests",),
        ),
        *(workflow(name, name, name, tests=(name,)) for name in variant_names),
        workflow("codegen", "native", "codegen", tests=("codegen-tests",)),
        workflow("generate-code", "native", "generate-code"),
    ]
    validate_preset_references(document)
    return document


def make_unreal_document() -> dict[str, Any]:
    document = generated_header()
    document["include"] = ["base.json"]

    unreal_configurations = (
        ("debug-editor", "Debug Editor", "Debug", "Debug"),
        ("debug-game-editor", "DebugGame Editor", "Debug", "DebugGame"),
        ("development-editor", "Development Editor", "RelWithDebInfo", "Development"),
        ("shipping", "Shipping", "Release", "Shipping"),
        ("shipping-benchmarking", "Shipping with benchmarking", "Release", "Shipping"),
        ("test-editor", "Test Editor", "Release", "Test"),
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
                    **({"IOJ_SHIPPING_BENCHMARKING": True} if name == "shipping-benchmarking" else {}),
                },
            )
        )

    unreal_names = [name for name, *_ in unreal_configurations]
    game_targets = {"shipping": "game", "shipping-benchmarking": "stage"}
    document["configurePresets"] = configure_presets
    document["buildPresets"] = [
        build("generate-worktree-code-debug-game", "debug-game-editor", "generate-code", "generate-slate-code"),
        build("generate-worktree-code-development", "development-editor", "generate-code", "generate-slate-code"),
        *(build(name, name, game_targets.get(name, "editor")) for name in unreal_names),
        build("debug-game-unit-prerequisites", "debug-game-editor", "unreal-unit-tests"),
        build("debug-game-tool-tests-build", "debug-game-editor", "developer-tools-build"),
        build("development-game", "development-editor", "game"),
        build("development-player", "development-editor", "IojPlayer"),
        build("development-cook", "development-editor", "cook"),
        build("development-cook-incremental", "development-editor", "cook-incremental"),
        build("development-stage", "development-editor", "stage"),
        build("development-stage-existing", "development-editor", "stage-existing"),
        build("development-archive", "development-editor", "archive"),
        build("development-verify-package", "development-editor", "verify-package"),
        build("shipping-stage", "shipping", "stage"),
        build("shipping-archive", "shipping", "archive"),
        build("shipping-verify-package", "shipping", "verify-package"),
        build("shipping-installer", "shipping", "shipping-installer"),
    ]
    document["testPresets"] = [
        test(
            "debug-game-level-tests", "debug-game-editor",
            {"label": "^level$"},
            exclude={"label": "^developer-tool$"},
        ),
        test(
            "debug-game-unit-tests", "debug-game-editor",
            {"label": "^unit$"},
            exclude={"label": "^developer-tool$"},
        ),
        test(
            "debug-game-tests", "debug-game-editor",
            {"label": "^all$"},
            exclude={"name": "^(SandboxISMC\\.RenderTests|SandboxShaders\\.MaterialCompilation|SandboxEditor\\.MaterialSynth)$"},
        ),
        test("debug-game-full-tests", "debug-game-editor", {"label": "^(all|developer-tool)$"}),
        test("debug-game-usfloader-tests", "debug-game-editor", {"label": "^usfloader$"}),
        test("debug-game-all-unreal-tests", "debug-game-editor", {"label": "^unreal-all$"}),
    ]
    document["workflowPresets"] = [
        *(workflow(name, name, name) for name in unreal_names),
        workflow(
            "debug-game-unit-tests", "debug-game-editor",
            "debug-game-unit-prerequisites",
            tests=("debug-game-unit-tests",),
        ),
        workflow(
            "debug-game-tests", "debug-game-editor",
            "debug-game-unit-prerequisites",
            tests=("debug-game-tests",),
        ),
        workflow(
            "debug-game-full-tests", "debug-game-editor",
            "debug-game-unit-prerequisites",
            "debug-game-tool-tests-build",
            tests=("debug-game-full-tests",),
        ),
        workflow(
            "debug-game-usfloader-tests", "debug-game-editor",
            "debug-game-editor",
            tests=("debug-game-usfloader-tests",),
        ),
        workflow("development-cook", "development-editor", "development-cook"),
        workflow(
            "development-cook-incremental", "development-editor",
            "development-editor",
            "development-cook-incremental",
        ),
        workflow("development-cook-only", "development-editor", "development-cook-incremental"),
        workflow(
            "development-editor-cook-and-stage", "development-editor",
            "development-cook-incremental",
            "development-stage-existing",
        ),
        workflow(
            "development-staged-game", "development-editor",
            "development-editor",
            "development-player",
            "development-cook-incremental",
            "development-stage-existing",
        ),
        workflow(
            "development-package", "development-editor",
            "development-game",
            "development-cook",
            "development-stage",
            "development-archive",
            "development-verify-package",
        ),
        workflow(
            "shipping-package", "shipping",
            "shipping",
            "shipping-stage",
            "shipping-archive",
            "shipping-verify-package",
            description="Build, stage, archive, and verify Shipping using an existing Development cook",
        ),
        workflow(
            "shipping-installer", "shipping",
            "shipping-stage",
            "shipping-archive",
            "shipping-installer",
            description="Build a Win64 setup executable using the existing Development cook",
        ),
    ]
    validate_preset_references(document)
    return document


def make_native_benchmark_document() -> dict[str, Any]:
    document = generated_header()
    document["include"] = ["native.json"]
    document["configurePresets"] = [
        configure(BENCHMARK_CONFIGURATION, "Native benchmarks (clang-cl Release + Unity)", "win-x64-clangcl-release-unity"),
    ]
    document["buildPresets"] = [
        build("native-soa", BENCHMARK_CONFIGURATION, "native-soa-tests", "native-soa-benchmarks", "codegen-tests"),
        build("ioj-headless", BENCHMARK_CONFIGURATION, "ioj-headless", "benchmark-tools-host"),
        build("frame-memory-level-benchmark", BENCHMARK_CONFIGURATION, "ioj-headless", "benchmark-tools-host"),
    ]
    document["testPresets"] = [
        test("native-soa", BENCHMARK_CONFIGURATION, {"name": "^(native-soa|codegen-tests$|codegen-generated-tests$)"}),
        test("frame-memory-level-benchmark", BENCHMARK_CONFIGURATION, {"label": "^frame-memory-level-benchmark$"}),
    ]
    document["workflowPresets"] = [
        workflow("native-soa", BENCHMARK_CONFIGURATION, "native-soa", tests=("native-soa",)),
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
        PRESET_DIRECTORY / "native.json": make_native_document(),
        PRESET_DIRECTORY / "unreal.json": make_unreal_document(),
        PRESET_DIRECTORY / "native-benchmarks.json": make_native_benchmark_document(),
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
