# Native clang-tidy

Set `UE_ROOT` to the patched source tree so the compilation database includes the player host. Configure the database and select a subsystem:

```powershell
cmake --preset win-x64-clangcl-debug-tidy
cmake --build out/build/win-x64-clangcl-debug/clang-tidy --target kernel-generated-standard-tests slate-generated-compile-tests sbx-mimalloc-prefix-header
coj tidy --scope simulation --build-dir out/build/win-x64-clangcl-debug/clang-tidy
```

Use `--scope player` for the host and input tests, or `--scope native` for the full audit. Include consumers when shared headers change. Restricted-feature diagnostics in first-party code are errors. Simulation adds its loop checks. Use the matched project clang-tidy and batch runner for query checks. [Native policy](../native/.clang-tidy) · [LLVM setup](../tools/llvm/README.md)
