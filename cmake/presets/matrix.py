from __future__ import annotations

from collections.abc import Iterable
from itertools import product
from typing import Any


Preset = dict[str, Any]


def ioj_configure_presets(configurations: Iterable[str]) -> list[Preset]:
    presets: list[Preset] = []
    for config, asan, unity in product(configurations, (False, True), (False, True)):
        name = f"win-x64-clangcl-{config.lower()}"
        display_name = f"Ioj Windows x64 clang-cl {config}"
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
            "inherits": ["windows-clang-cl", "ioj-common", f"ioj-config-{config.lower()}"],
        }
        if cache:
            preset["cacheVariables"] = cache
        if asan and unity:
            preset["environment"] = {"ASAN_OPTIONS": "detect_odr_violation=0"}
        presets.append(preset)
    return presets
