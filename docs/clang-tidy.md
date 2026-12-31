# Ioj clang-tidy

Configure the database and select a subsystem.

```powershell
cmake --preset win-x64-clangcl-debug -B out/build/win-x64-clangcl-debug/clang-tidy `
  -DIOJ_ENABLE_CLANG_TIDY=ON -DIOJ_POLICY=OFF `
  -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
./out/host-tools/bin/coj.exe tidy --scope simulation --build-dir out/build/win-x64-clangcl-debug/clang-tidy
```

Use `--scope app` for the host and input tests, or `--scope ioj` for the full audit. Include consumers when shared headers change. The upstream quality checks are selected in `ioj/.clang-tidy`. Use `./out/host-tools/bin/coj.exe policy` to audit the restrictions enforced during ordinary compilation. [Ioj policy](ioj-policy.md) · [LLVM setup](../tools/llvm/CMakeLists.txt)

To apply an upstream check's fixes to one translation unit, use the same compilation database and review the resulting diff.

```powershell
clang-tidy -p out/build/win-x64-clangcl-debug/clang-tidy '-checks=-*,modernize-use-nullptr' -fix ioj/ismc/src/transform_packer.cpp
```
