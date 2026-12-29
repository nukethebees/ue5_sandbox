# PowerShell scripts

Run [InitializeSubmodules.ps1](InitializeSubmodules.ps1) to initialize or update all submodules and exclude Dear ImGui's `examples/` directory from the working tree.

Run `./PowerShell/ClearCMakeCaches.ps1 -WhatIf` to preview every `CMakeCache.txt` under the repository, including nested worktrees. Omit `-WhatIf` to delete them, then configure your preset again.

From the repository root, use [PackageGame.ps1](PackageGame.ps1) for Development or Shipping packages. [TestUnrealEditorConfigurationTransition.ps1](tests/TestUnrealEditorConfigurationTransition.ps1) checks DebugGame → Development → DebugGame. See [Commands](../README.md#commands) to install `coj`.
