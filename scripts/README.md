# PowerShell scripts

Run [InitializeSubmodules.ps1](InitializeSubmodules.ps1) to initialize or update all submodules and exclude Dear ImGui's `examples/` directory from the working tree.

Run `./scripts/CompileTools.ps1` to install the host tools in `out/host-tools/bin`.

Run `./scripts/ClearCMakeCaches.ps1` to delete every `CMakeCache.txt` under the repository, including nested worktrees.
