# PowerShell scripts

Run [InitializeSubmodules.ps1](InitializeSubmodules.ps1) to initialize or update all submodules and exclude Dear ImGui's `examples/` directory from the working tree.

Run `./PowerShell/ClearCMakeCaches.ps1` to delete every `CMakeCache.txt` under the repository, including nested worktrees.

From the repository root, use [PackageGame.ps1](PackageGame.ps1) for Development or Shipping packages. [TestUnrealEditorConfigurationTransition.ps1](tests/TestUnrealEditorConfigurationTransition.ps1) checks DebugGame → Development → DebugGame. See [Commands](../README.md#commands) to install `coj`.

## Release checks

Before packaging a release, manually clear `stage` and `archive` under `<artifact root>/Win64/<configuration>` (default root `out/game-package`).

The `unreal-development-package` workflow builds the editor and performs a clean cook before staging and archiving. Shipping package and installer workflows reuse the Development cook. Refresh it with `cmake --workflow --preset unreal-development-cook` if needed. `PackageGame.ps1` runs a clean Development cook for either configuration.

Check the archive before distributing a package or installer. Packaging and installer creation do not verify its contents.

- In `Sandbox/Binaries/Win64`, check for `ioj.exe`, `ioj-tbb12.dll` and either `Sandbox-Win64-Shipping.dll` or Development's `Sandbox.dll` and `ioj-tracy.dll`. Remove stale stock Sandbox launchers from the archive root and binary directory.
- Confirm `Engine/Extras/Redist/en-us/vc_redist.x64.exe` is present.
- Inspect `Sandbox/Content/Paks` with [UnrealPak](../unreal/engine/README.md). Run `UnrealPak.exe <pak> -List` for each pak and `UnrealPak.exe -ListContainer=*.utoc -Csv=<fresh-output.csv>` from that directory for IoStore.
- Confirm the only project map is `/SpaceGame/Levels/GameRuntime`. Check `/SpaceGame/Levels/DA_GameRuntimeLevelConfig`, `BP_TestSpaceShip`, the ship and entity meshes and materials, and the soft-target mesh and material.
- Check the SpaceGame `UI/InGame/WorldMarkers` assets and SandboxShaders `GpuStarfield`, `Generated/Materials` and `CelestialBackdrop` assets.
- Compare loose `Sandbox/LevelScripts` files with the repository's catalog, campaigns, level scripts, imports and settings. Exclude `Settings/user-settings.scm` and `Settings/preferences.scm` from both loose files and container inventories.

## Local UBA cache

To enable cache reads and writes for all Unreal projects under your Windows account, run these commands once.

```powershell
[Environment]::SetEnvironmentVariable('UnrealBuildTool_UnrealBuildAccelerator__Cache', '127.0.0.1:1347', 'User')
[Environment]::SetEnvironmentVariable('UnrealBuildTool_UnrealBuildAccelerator__WriteCache', 'True', 'User')
```

Restart open terminals and IDEs to pick up the settings.

Run `./PowerShell/start_uba_cache.ps1` from the repository root to start the service from `UE_ROOT` in the background.
Logs go to `%ProgramData%\Epic\UbaCacheService\Logs`. If the service stops, run the script again.
