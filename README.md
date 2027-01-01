# Space combat game

A C++ space combat game.

## Software prerequisites

- Windows with Developer Mode enabled
- Visual Studio C++ tools with MSVC 14.50.35717 and Windows SDK 10.0.22621.0
- Clang 24 with `clang-cl` and `clang-format`, plus DirectX Shader Compiler (`dxc`)
- CMake 4.4.2+, Ninja, ccache, Git, Python 3, and PowerShell 7
- Rust via rustup (project-pinned toolchain)

After replacing Clang or MSVC in place, manually clean the affected `out/build/<preset>` directories before reconfiguring.

## Environment variables

| Variable | Value | Required |
|---|---|---|
| `IOJ_ROOT` | Absolute path to the shared tools and temporary file directory | Yes |
| `LLVM_ROOT` | LLVM installation directory | No |
| `PATH` | Development tools | Yes |

## Commands

Run from the repository root using PowerShell 7. After initializing submodules, install the host tools in `out/host-tools/bin`. Rerun the script manually after changing a tool.

| Action | Command |
|---|---|
| Initialize submodules | `./scripts/InitializeSubmodules.ps1` |
| Install tools | `.\scripts\CompileTools.ps1 [--help]` |
| Regenerate presets | `python cmake/presets/generate.py` |
| Regenerate code | `cmake --build --preset $p --target generate-code` |
| Build the game | `cmake --build --preset $p --target ioj-game` |
| Build the game library | `cmake --build --preset $p --target ioj` |
| Build simulation tests | `cmake --build --preset $p --target ioj-simulation-tests` |
| Run simulation tests | `ctest --preset $p -L '^ioj-simulation$' -LE soak` |

Run Rust tests from `tools/rust` so rustup selects the pinned toolchain.

| Action | Command |
|---|---|
| Test all Rust crates | `cargo test --locked --workspace` |
| Test coj | `cargo test --locked -p coj` |
| Test benchmark-tools | `cargo test --locked -p benchmark-tools` |

## Run a level

For Debug Unity, run `out/build/win-x64-clangcl-debug-unity/ioj/app/ioj.exe`. For play and observe, place [LevelScripts](LevelScripts/README.md) in the preset build directory alongside `ioj/`. Relative level paths resolve from that directory.

- `ioj.exe play LevelScripts/DevThreeSecondFailure/DevThreeSecondFailure.scm` uses the authored viewpoint.
- `ioj.exe observe LevelScripts/big_battle/big_battle.scm` uses the observer camera.
- [Headless benchmarks](docs/benchmarks.md#game-and-profiling) also accept paths relative to the working directory.

Use the configured pause binding to pause or resume, P in observer mode, Alt+Enter for fullscreen and Shift+End to exit. Each invocation ends with the level. Run `ioj.exe --help` for options.
