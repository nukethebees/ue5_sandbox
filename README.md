# Space combat sandbox

A C++ space combat game using Unreal Engine 5.8 for presentation.

## Software prerequisites

- Windows with Developer Mode enabled
- [Patched Unreal Engine 5.8.4 source tree](unreal/engine/README.md) with Development UnrealPak for packaging
- Visual Studio C++ tools with MSVC 14.50.35717 and Windows SDK 10.0.22621.0 ([project pins](unreal/Config/DefaultEngine.ini))
- Clang 24 with `clang-cl` and `clang-format`, plus DirectX Shader Compiler (`dxc`)
- CMake 4.4.2+, Ninja, ccache, Git, Python 3, and PowerShell 7
- Rust via rustup (project-pinned toolchain)

After replacing Clang or MSVC in place, manually clean the affected `out/build/<preset>` directories before reconfiguring.

## Environment variables

| Variable | Value | Required |
|---|---|---|
| `UE_ROOT` | Unreal Engine source directory (update the `UE_ROOT` CMake cache entry when switching engines) | Yes |
| `IOJ_ROOT` | Absolute path to the shared tools and temporary file directory | Yes |
| `LLVM_ROOT` | LLVM installation directory | No |
| `PATH` | Development tools | Yes |

## Commands

Run from the repository root using PowerShell 7. After initializing submodules, install the host tools in `out/host-tools/bin`. Rerun the script manually after changing a tool.

| Action | Command |
|---|---|
| Initialize submodules | `./PowerShell/InitializeSubmodules.ps1` |
| Install all host tools | `.\CompileTools.ps1` |
| Refresh LispB | `.\CompileTools.ps1 lispb` |
| Refresh both Rust tools | `.\CompileTools.ps1 coj benchmark-tools` |
| Generate CMake presets | `python cmake/presets/generate.py` |
| Check CMake presets | `python cmake/presets/generate.py --check` |
| Configure the editor build | `cmake --preset unreal-debug-game-editor` |
| Build the editor | `cmake --build --preset unreal-debug-game-editor` |
| Build and launch the editor | `cmake --build --preset unreal-debug-game-editor --target launch-editor` |
| Launch the editor and wait for a debugger | `cmake --build --preset unreal-debug-game-editor --target debug-editor` |
| Regenerate code | `cmake --workflow --preset generate-code` |
| Build the standalone game library | `cmake --workflow --preset ioj-lean` |
| Configure the game build | `cmake --preset unreal-development-editor` |
| Build the game | `cmake --build --preset unreal-development-editor --target ioj-game` |
| Stage the game | `cmake --workflow --preset unreal-development-staged-game` |
| Launch the staged game | `& (Get-Content ./unreal/Saved/IojGame.path)` |
| Package the game ([manual release checks](PowerShell/README.md#release-checks)) | `cmake --workflow --preset unreal-development-package` |
| Build the Windows installer (NSIS 3 and a current Development cook) | `cmake --workflow --preset unreal-shipping-installer` |
| Run simulation tests | `cmake --workflow --preset ioj-simulation-tests` |
| Run all standalone tests | `cmake --workflow --preset ioj-tests` |
| Run developer tool tests | `cmake --workflow --preset tool-tests` |
| Run Unreal unit tests | `cmake --workflow --preset unreal-debug-game-unit-tests` |
| Run editor automation tests (existing DebugGame editor build) | `ctest --preset unreal-debug-game-all-unreal-tests` |
