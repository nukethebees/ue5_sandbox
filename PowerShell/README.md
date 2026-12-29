# PowerShell scripts

Run [InitializeSubmodules.ps1](InitializeSubmodules.ps1) to initialize or update all submodules and exclude Dear ImGui's `examples/` directory from the working tree.

Run `./PowerShell/ClearCMakeCaches.ps1` to delete every `CMakeCache.txt` under the repository, including nested worktrees.

From the repository root, use [PackageGame.ps1](PackageGame.ps1) for Development or Shipping packages. [TestUnrealEditorConfigurationTransition.ps1](tests/TestUnrealEditorConfigurationTransition.ps1) checks DebugGame → Development → DebugGame. See [Commands](../README.md#commands) to install `coj`.

## Local UBA cache

To enable cache reads and writes for all Unreal projects under your Windows account, run these commands once.

```powershell
[Environment]::SetEnvironmentVariable('UnrealBuildTool_UnrealBuildAccelerator__Cache', '127.0.0.1:1347', 'User')
[Environment]::SetEnvironmentVariable('UnrealBuildTool_UnrealBuildAccelerator__WriteCache', 'True', 'User')
```

Restart open terminals and IDEs to pick up the settings.

Run `./PowerShell/start_uba_cache.ps1` from the repository root to start the service from `UE_ROOT` in the background.
Logs go to `%ProgramData%\Epic\UbaCacheService\Logs`. If the service stops, run the script again.
