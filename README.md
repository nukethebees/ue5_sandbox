# Space combat sandbox

A C++ space combat game. The [native player](native/player/README.md) runs the simulation and loads the Unreal Engine 5.8 game DLL. The [Unreal project](unreal/Sandbox.uproject) contains the editor, presentation code, and assets.

## Setup

Prerequisites:

- Windows with Developer Mode enabled. Win64 game builds use the [patched Unreal Engine 5.8.4 source tree](unreal/engine/README.md).
- Visual Studio C++ tools with MSVC 14.50.35717 and Windows SDK 10.0.22621.0 ([project pins](unreal/Config/DefaultEngine.ini))
- Clang 24 with `clang-cl` and `clang-format`, plus DirectX Shader Compiler (`dxc`)
- CMake 4.4.2+, Ninja, ccache, Git, Python 3, and PowerShell 7
- Rust via rustup, which selects the project's pinned toolchain

Set these before running commands from the repository root:

- `UE_ROOT` points to the Unreal source tree used for the game. Set the CMake cache variable of the same name when switching an existing build directory.
- `IOJ_ROOT` points to an absolute directory for shared tools and temporary files, such as `C:\dev\ioj`.
- Add the command-line tools and `%IOJ_ROOT%\tools\coj\bin` to `PATH`.
- Optionally set `LLVM_ROOT` to select a specific LLVM installation.

Install the repository CLI once per machine:

```powershell
cd tools/rust
cargo install --locked --path crates/coj --root "$env:IOJ_ROOT/tools/coj"
cd ../..
```

## Build and play

Initialize submodules in a fresh checkout. Generate the local presets, then build and launch the editor.

```powershell
git submodule update --init --recursive
python cmake/presets/generate.py
cmake --preset debug-game-editor
cmake --build --preset debug-game-editor --target launch-editor
```

Use the `debug-editor` target to wait for a debugger. Regenerate schema outputs with `cmake --workflow --preset generate-code` after schema changes.

After changing preset definitions, rerun `python cmake/presets/generate.py`. Check the generated presets with `python cmake/presets/generate.py --check`. Edit Unreal modules in their `.Build.cs` files and targets in their `.Target.cs` files.

Press **Play** in the editor to start the game. Hold the right mouse button and drag to steer. The ring marks full turn. Release to recentre.

## Other builds

- **Standalone native libraries** — `cmake --workflow --preset native-lean`
- **Visual Studio project files** — `& "$env:UE_ROOT/Engine/Build/BatchFiles/GenerateProjectFiles.bat" "-Project=$PWD/unreal/Sandbox.uproject" -Game -WaitMutex`. Select `DebugGame Editor` and `Win64`.
- **Full clean cook for Win64** - `cmake --workflow --preset development-cook`. This builds the Development editor if needed, writes cooked content to `out/game-package/Win64/cook/Windows/`, and stops before staging.
- **Stage and launch the game** - `cmake --workflow --preset development-staged-game`, then `cmake --build --preset development-editor --target run-staged`. See the [Win64 host options](native/player/README.md)
- **Build the Windows installer** - `cmake --workflow --preset shipping-installer` packages a current Development cook. See the [Shipping installer instructions](native/player/README.md#shipping-installer).
- **Build the Shipping player for profiling** - `cmake --workflow --preset shipping-benchmarking` reuses the Win64 cook. See [capturing a rendered benchmark with Tracy](docs/benchmarks.md#benchmark-the-rendered-observer).
- **Package the game** — `cmake --workflow --preset development-package`

Editor builds, cooking, and automation share Unreal's local Zen derived data cache. Keep it between builds.

## Tests

- **Simulation suite** — `cmake --workflow --preset native-simulation-tests`
- **Full native suite**, including soak and compile contracts — `cmake --workflow --preset native-tests`
- **Developer tools** — `cmake --workflow --preset tool-tests`
- **Unreal unit tests** — `cmake --workflow --preset debug-game-unit-tests`
- **All editor automation** with an existing editor build — `ctest --preset debug-game-all-unreal-tests`

For a focused simulation run:

```powershell
cmake --build --preset native --target native-simulation-tests
ctest --test-dir out/build/native -L '^native-simulation$' -LE 'soak|compile-contract' --output-on-failure
```

## Guides

- [Game architecture](GAME_ARCHITECTURE.md)
- [Author a level](LevelScripts/README.md)
- [Regenerate C++ or assets](native/lispb/README.md)
- [Open a shader or UI showcase](unreal/Plugins/SandboxExperiments/README.md)
- [Compare revisions or capture a trace](docs/benchmarks.md)
- [Run the developer tools](tools/README.md)

[Native libraries](native/README.md) · [Unreal plugins](unreal/Plugins/README.md) · [Material sources](unreal/FabAssets.md)

[Build ownership](cmake/ARCHITECTURE.md) · [CMake style](cmake/STYLE.md) · [Native C++ policy](docs/native-policy.md) · [Clang-tidy](docs/clang-tidy.md)
