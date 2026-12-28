# Ioj clang-tidy

Configure the database and select a subsystem.

```powershell
cmake --preset win-x64-clangcl-debug-tidy
$database = "$env:IOJ_ROOT/build/$(Split-Path -Leaf $PWD)/custom-renderer/win-x64-clangcl-debug/clang-tidy"
coj tidy --scope simulation --build-dir $database
```

Use `--scope app` for the game and input tests, or `--scope ioj` for the full audit. Include consumers when shared headers change. The upstream quality checks are selected in `ioj/.clang-tidy`. Use `coj policy` to audit the restrictions enforced during ordinary compilation. [Ioj policy](ioj-policy.md) · [LLVM setup](../tools/llvm/README.md)

To apply an upstream check's fixes to one translation unit, use the same compilation database and review the resulting diff.

```powershell
clang-tidy -p $database '-checks=-*,modernize-use-nullptr' -fix ioj/app/renderer.cpp
```
