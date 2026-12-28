# Space combat sandbox

A Windows x64 space combat game with a fixed-tick C++ simulation, SDL3 window and input,
and a native Direct3D 12 renderer.

## Software prerequisites

- Windows with Developer Mode enabled
- A Direct3D 12 GPU and driver supporting hardware DXR tier 1.1 and Shader Model 6.5 or higher
- Visual Studio C++ tools with MSVC 14.50.35717 and Windows SDK 10.0.22621.0 ([project pins](cmake/toolchains/windows.json))
- Clang 24 with `clang-cl` and `clang-format`, plus DirectX Shader Compiler (`dxc`)
- CMake 4.4.2+, Ninja, ccache, Git, Python 3, and PowerShell 7
- Rust via rustup (project-pinned toolchain)

## Environment variables

| Variable | Value | Required |
|---|---|---|
| `IOJ_ROOT` | Absolute path to the shared tools and temporary file directory | Yes |
| `LLVM_ROOT` | LLVM installation directory | No |
| `PATH` | Development tools and `%IOJ_ROOT%\tools\coj\bin` | Yes |

## Commands

Run from the repository root using PowerShell 7.

| Action | Command |
|---|---|
| Initialize submodules | `./PowerShell/InitializeSubmodules.ps1` |
| Install or update the repository CLI | `cmake -E chdir tools/rust cargo install --locked --path crates/coj --root "$env:IOJ_ROOT/tools/coj"` |
| Generate CMake presets | `python cmake/presets/generate.py` |
| Check CMake presets | `python cmake/presets/generate.py --check` |
| Regenerate code | `cmake --workflow --preset generate-code` |
| Build the Release game and shader | `cmake --workflow --preset ioj-game` |
| Build the headless runner in the same tree | `cmake --build --preset win-x64-clangcl-release --target ioj-headless` |
| Run simulation tests | `cmake --workflow --preset ioj-simulation-tests` |
| Run all standalone tests | `cmake --workflow --preset ioj-tests` |
| Run developer tool tests | `cmake --workflow --preset tool-tests` |

## Launch

From the repository root, use the output directory for your checkout.

```powershell
$game = "$env:IOJ_ROOT/build/$(Split-Path -Leaf $PWD)/custom-renderer/win-x64-clangcl-release/bin/ioj.exe"
& $game play LevelScripts/big_battle/big_battle.scm
& $game observe LevelScripts/defend_capital/defend_capital.scm --position -5000 0 1000
```

Run `& $game` for the menu. Use the CLI to launch levels while menu pages are unfinished.
[Launch options and saves](ioj/app/README.md) · [Game architecture](GAME_ARCHITECTURE.md)
