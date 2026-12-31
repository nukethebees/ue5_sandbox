# Build the project LLVM tools

Use the pinned LLVM source revision `166de958b7622073e9198172e9786faae7aa43a3`. Place the `llvm-project` checkout beside the LLVM installation selected by `LLVM_ROOT` or PATH. Set `IOJ_ROOT` to the absolute shared tools and temporary-files directory. For an older checkout containing the retired clang-tidy patches, preserve that tree and pass `-LLVMSource` and `-BuildDir` for a clean pinned checkout and its new build directory.

```powershell
./tools/llvm/build.ps1 'C:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools' -Install
```

Edit [restrictions.json](policy/restrictions.json) to change named restrictions or factory associations.
Run the normal ioj build to apply the changes. Rebuild Clang for new semantic checks or plugin
changes. Changes to warning definitions also regenerate Clang's diagnostic tables.

Build the development compiler while editing the plugin.

```powershell
./tools/llvm/build.ps1 'C:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools' -PolicyDev
```

The first run builds Clang and its dependencies in `build-policy-dev` beside the installation. Subsequent runs reuse this directory. The development build disables LTO to shorten relinks. Both development and production compiler builds run the policy self-audit with the new compiler.

After the self-audit passes, build and install the production compiler. Specify `-BuildDir` when multiple ThinLTO builds share the source and installation. This command selects the production directory on the development machine.

```powershell
./tools/llvm/build.ps1 'C:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools' -BuildDir C:/dev/llvm-build -CompilerOnly -Install
```

The production Release build uses a persistent ThinLTO cache in its build directory and emits a PDB for debugging Clang. Installation verifies the executable hashes and resource headers. Use `-TidyOnly -Install` for upstream clang-tidy maintenance. Built tools target the build machine's CPU.

Set `LLVM_ROOT` before configuring the standalone build. CMake checks plugin activation during configuration.

```powershell
cmake --preset win-x64-clangcl-debug-unity
```

[Ioj policy and CMake modes](../../docs/ioj-policy.md) · [Plugin architecture](policy/ARCHITECTURE.md) · [Upstream clang-tidy audits](../../docs/clang-tidy.md)
