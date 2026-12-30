# coj

From the repository root, run `.\CompileTools.ps1 coj` to install or refresh `.\out\host-tools\bin\coj.exe`. See [worktree setup](../../../../README.md#commands).

| Command | Purpose |
|---|---|
| `format [--changed]` | Format project sources selected by `.code-format.json`. |
| `tidy`, `policy` | Analyze a named native subsystem against its compilation database. |
| `unreal resave-assets [--build-dir <directory>]` | Build the editor in a configured build directory (default `out/build/unreal-debug-game-editor`), then run Unreal's project-wide `ResavePackages` commandlet with redirector fixup. |
| `unreal-build` | Invoke Unreal's Windows build script from CMake. |
