# Build the project LLVM tools

Use an x64 Visual Studio Native Tools prompt with the bundled LLVM tools,
MSVC 14.52.37025 and Windows SDK 10.0.22621.0. Run from the repository root.
Set `LLVM_ROOT` to the installation directory. Place a clean `llvm-project`
checkout at revision `166de958b7622073e9198172e9786faae7aa43a3` beside it.

```cmd
cmake -S tools/llvm -B out/llvm -G Ninja
cmake --build out/llvm --target llvm-install
```

Each target runs its prerequisites. Patching modifies the LLVM checkout.

```text
llvm-patch -> llvm-configure -> llvm-build -> llvm-audit -> llvm-install
                            -> llvm-compiler
                            -> llvm-tidy
```

Override paths at configure time with `-DLLVM_SOURCE=...`, `-DLLVM_BUILD=...`
or `-DLLVM_INSTALL=...`. The inner build defaults to `out/llvm/llvm`.
Use a separate build directory for development without ThinLTO.

```cmd
cmake -S tools/llvm -B out/llvm-dev -G Ninja -DLLVM_ENABLE_LTO=OFF
cmake --build out/llvm-dev --target llvm-compiler
```

Rebuild Clang for changes to policy logic or diagnostics. Changes to
[restrictions.json](policy/restrictions.json) only require a normal game build.

[Ioj policy](../../docs/ioj-policy.md) · [Plugin architecture](policy/ARCHITECTURE.md)
