# Native clang-tidy

Set `UE_ROOT` to the patched source tree so the compilation database includes the player host. Configure the database and select a subsystem:

```powershell
cmake --preset win-x64-clangcl-debug-tidy
cmake --build out/build/win-x64-clangcl-debug/clang-tidy --target kernel-generated-standard-tests slate-generated-compile-tests sbx-mimalloc-prefix-header
coj tidy --scope simulation --build-dir out/build/win-x64-clangcl-debug/clang-tidy
```

Use `--scope player` for the host and input tests, or `--scope native` for the full audit. Include consumers when shared headers change. The upstream quality checks are selected in `native/.clang-tidy`. Use `coj policy` to audit the restrictions enforced during ordinary compilation. [Native policy](native-policy.md) · [LLVM setup](../tools/llvm/README.md)

To apply an upstream check's fixes to one translation unit, use the same compilation database and review the resulting diff.

```powershell
clang-tidy -p out/build/win-x64-clangcl-debug/clang-tidy '-checks=-*,modernize-use-nullptr' -fix native/ismc/lib/src/packing.cpp
```

## Layout Planner

To audit the native layout library, configure Layout Planner's dedicated compilation database.

```powershell
cmake --preset layout-planner
coj tidy --scope layout --build-dir out/build/layout-planner
```

## Legacy MeshGen

The native audit and ordinary builds omit MeshGen. Its Unreal Editor plugin, SandboxMesh, and its mesh-generation commandlets are disabled. The world soft-target asset commandlet uses the checked-in hex mesh. To build and test the legacy library and audit its sources, use its dedicated compilation database.

```powershell
cmake --workflow --preset mesh-gen
coj tidy --scope mesh-gen --build-dir out/build/mesh-gen
```
