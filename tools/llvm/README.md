# Build the project LLVM tools

Use the pinned LLVM source revision `3c3e1eeb0ae7030396f01080b4ce520b181406a8`. Place the `llvm-project` checkout beside the LLVM installation selected by `LLVM_ROOT` or PATH. Set `IOJ_ROOT` to the absolute shared tools and temporary-files directory. For an older checkout containing the retired clang-tidy patches, preserve that tree and pass `-LLVMSource` and `-BuildDir` for a clean pinned checkout and its new build directory.

```powershell
./tools/llvm/build.ps1 'C:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools' -Install
```

Build and test the development compiler while editing policy rules.

```powershell
./tools/llvm/build.ps1 'C:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools' -PolicyDev
```

The first run builds Clang and its dependencies in `build-policy-dev` beside the installation. Subsequent runs reuse this directory. The development build disables LTO to shorten relinks and runs the policy self-audit and regression suite with the new compiler.

After testing that revision, build and install the production compiler. Specify `-BuildDir` when multiple ThinLTO builds share the source and installation. This command selects the production directory on the development machine.

```powershell
./tools/llvm/build.ps1 'C:/Program Files/Microsoft Visual Studio/18/Community/Common7/Tools' -BuildDir C:/dev/llvm/build-tidy-19.50.35739 -CompilerOnly -SkipPolicyTests -Install
```

The production Release build uses a persistent ThinLTO cache in its build directory and emits a PDB for debugging Clang. Use `-SkipPolicyTests` only after the development compiler has passed its self-audit and regressions on the same sources. By default the production compiler repeats both checks. Installation verifies the executable hashes and resource headers. Use `-TidyOnly -Install` for upstream clang-tidy maintenance. Built tools target the build machine's CPU.

Set `LLVM_ROOT` before configuring the native build. For a direct invocation, use `-Xclang -add-plugin -Xclang ioj-policy -Wioj-policy`. Add `-Werror=ioj-architecture -Werror=ioj-naming -Wno-error=ioj-simulation` to match the native targets. Changes to warning definitions regenerate Clang’s diagnostic tables. Changes to how a rule detects violations rebuild the affected plugin sources. [Native policy and CMake modes](../../docs/native-policy.md) · [Plugin architecture](policy/ARCHITECTURE.md) · [Upstream clang-tidy audits](../../docs/clang-tidy.md)
