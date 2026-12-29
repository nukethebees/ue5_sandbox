# coj

Install from the pinned Rust workspace using the [repository CLI command](../../../../README.md#commands).

| Command | Purpose |
|---|---|
| `format [--changed]` | Format project sources selected by `.code-format.json`. |
| `tidy`, `policy` | Analyze a named native subsystem against its compilation database. |
| `unreal resave-assets [--build-dir <directory>]` | Build the editor in a configured build directory (default `out/build/unreal-debug-game-editor`), then run Unreal's project-wide `ResavePackages` commandlet with redirector fixup. |
| `unreal-build` | Invoke Unreal's Windows build script from CMake. |
