from __future__ import annotations

from collections.abc import Iterable, Mapping
from itertools import product
from typing import Any, cast


Preset = dict[str, Any]


def native_configure_presets(configurations: Iterable[str]) -> list[Preset]:
    presets: list[Preset] = []
    for config, asan, unity in product(configurations, (False, True), (False, True)):
        name = f"win-x64-clangcl-{config.lower()}"
        display_name = f"Native Windows x64 clang-cl {config}"
        cache: dict[str, bool | str] = {}
        if asan:
            name += "-asan"
            display_name += " + ASan"
            cache["IOJ_ENABLE_ASAN"] = True
        if unity:
            name += "-unity"
            display_name += " + Unity"
            cache.update(CMAKE_UNITY_BUILD=True, CMAKE_UNITY_BUILD_BATCH_SIZE="8")

        preset: Preset = {
            "name": name,
            "displayName": display_name,
            "inherits": ["windows-clang-cl", "native-common", f"native-config-{config.lower()}"],
        }
        if cache:
            preset["cacheVariables"] = cache
        if asan and unity:
            preset["environment"] = {"ASAN_OPTIONS": "detect_odr_violation=0"}
        presets.append(preset)
    return presets


def validate_preset_references(document: Mapping[str, Any]) -> None:
    configure_presets = cast(list[Preset], document.get("configurePresets", []))
    build_presets = cast(list[Preset], document.get("buildPresets", []))
    test_presets = cast(list[Preset], document.get("testPresets", []))
    workflow_presets = cast(list[Preset], document.get("workflowPresets", []))

    configure_names = _unique_names("configure", configure_presets)
    build_names = _unique_names("build", build_presets)
    test_names = _unique_names("test", test_presets)
    _unique_names("workflow", workflow_presets)

    for preset in build_presets:
        configure_name = cast(str, preset["configurePreset"])
        if configure_name not in configure_names:
            raise ValueError(
                f"Build preset '{preset['name']}' references unknown configure preset "
                f"'{configure_name}'."
            )

    for preset in test_presets:
        configure_name = cast(str, preset["configurePreset"])
        if configure_name not in configure_names:
            raise ValueError(
                f"Test preset '{preset['name']}' references unknown configure preset "
                f"'{configure_name}'."
            )

    known_steps = {
        "configure": configure_names,
        "build": build_names,
        "test": test_names,
    }
    configured_by_step = {
        "build": {
            cast(str, preset["name"]): cast(str, preset["configurePreset"])
            for preset in build_presets
        },
        "test": {
            cast(str, preset["name"]): cast(str, preset["configurePreset"])
            for preset in test_presets
        },
    }
    for preset in workflow_presets:
        steps = cast(list[Preset], preset["steps"])
        if not steps or steps[0].get("type") != "configure":
            raise ValueError(
                f"Workflow preset '{preset['name']}' must start with a configure step."
            )
        workflow_configure_name = cast(str, steps[0]["name"])
        for step in steps:
            step_type = cast(str, step["type"])
            step_name = cast(str, step["name"])
            if step_type in known_steps and step_name not in known_steps[step_type]:
                raise ValueError(
                    f"Workflow preset '{preset['name']}' references unknown {step_type} "
                    f"preset '{step_name}'."
                )
            if step_type in configured_by_step:
                step_configure_name = configured_by_step[step_type][step_name]
                if step_configure_name != workflow_configure_name:
                    raise ValueError(
                        f"Workflow preset '{preset['name']}' starts with configure preset "
                        f"'{workflow_configure_name}', but {step_type} preset '{step_name}' "
                        f"uses '{step_configure_name}'."
                    )


def _unique_names(kind: str, presets: Iterable[Preset]) -> set[str]:
    names = [cast(str, preset["name"]) for preset in presets]
    if len(names) != len(set(names)):
        raise ValueError(f"The generated document contains duplicate {kind} preset names.")
    return set(names)
