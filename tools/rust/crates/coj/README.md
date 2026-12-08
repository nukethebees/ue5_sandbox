# coj

Install from the pinned Rust workspace using the [setup instructions](../../../../README.md#setup).

| Command | Purpose |
|---|---|
| `format [--changed]` | Format project sources selected by `.code-format.json`. |
| `tidy`, `policy` | Analyze a named native subsystem against its compilation database. |
| `profile-build <profile>` | Time build steps and collect Clang traces using the profiles under `cmake/profiles`. |
| `unreal <operation>` | Run asset commandlets with their required build and rendering settings. |
| `unreal-build` | Invoke Unreal's Windows build script from CMake. |
