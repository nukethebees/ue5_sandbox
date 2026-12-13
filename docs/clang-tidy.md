# Ioj clang-tidy

Set `UE_ROOT` to the patched source tree so the compilation database includes the game executable. Configure the database and select a subsystem:

```powershell
cmake --preset win-x64-clangcl-debug-tidy
cmake --build out/build/win-x64-clangcl-debug/clang-tidy --target kernel-generated-standard-tests slate-generated-compile-tests sbx-mimalloc-prefix-header
coj tidy --scope simulation --build-dir out/build/win-x64-clangcl-debug/clang-tidy
```

Use `--scope app` for the host and input tests, or `--scope ioj` for the full audit. Include consumers when shared headers change. The upstream quality checks are selected in `ioj/.clang-tidy`. Use `coj policy` to audit the restrictions enforced during ordinary compilation. [Ioj policy](ioj-policy.md) · [LLVM setup](../tools/llvm/README.md)

To apply an upstream check's fixes to one translation unit, use the same compilation database and review the resulting diff.

```powershell
clang-tidy -p out/build/win-x64-clangcl-debug/clang-tidy '-checks=-*,modernize-use-nullptr' -fix ioj/ismc/src/packing.cpp
```
