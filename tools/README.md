# Developer tools

| Task | Entry point |
| --- | --- |
| Prepare a worktree or manage a feature branch | [coj](rust/crates/coj/README.md) |
| Measure a revision | [Benchmarks](../docs/benchmarks.md) |
| Build the project LLVM checks | [LLVM](llvm/README.md) |

Shared tools live in `%IOJ_ROOT%\tools`. CMake builds packaging and benchmark tools on demand. In Windows sandboxes, set `TMP` and `TEMP` to `%IOJ_ROOT%\tmp\<worktree-name>`. [Packaging scripts](../PowerShell/README.md)
