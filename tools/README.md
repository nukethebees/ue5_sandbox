# Developer tools

| Task | Entry point |
| --- | --- |
| Prepare a worktree or manage a feature branch | [coj](rust/crates/coj/README.md) |
| Measure a revision | [Benchmarks](../docs/benchmarks.md) |
| Build the project LLVM toolchain | [LLVM](llvm/CMakeLists.txt) |

Run `.\scripts\CompileTools.ps1` from the repository root to install or refresh the tools in `out/host-tools/bin`. Use `.\out\host-tools\bin\coj.exe` in this worktree.

In Windows sandboxes, set `TMP` and `TEMP` to `%IOJ_ROOT%\tmp\<worktree-name>`. [Developer scripts](../scripts/README.md)
