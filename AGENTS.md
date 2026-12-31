Space combat game with simulation-heavy C++ and SoA storage.

# Project and engineering

* Prefer simple, explicit systems, clear ownership, contiguous storage and existing abstractions.
* Do not implement unasked for changes for any reason
* If the plan cannot be implemented, stop and work with the maintainer on a new plan
* Do not preserve old implementations or APIs solely because they exist.
* Removal means removing the old path, not renaming it. Replace experimental workflows without obsolete
  wrappers, fallback execution or duplicate configuration unless compatibility is requested.
* Do not make workarounds for issues such as failing builds. Issues must have proper fixes, not hacky workarounds.

### Explicit dependencies

Pass non-owning dependencies through function parameters. Change the API, function signatures and
call sites as needed. Avoid adding reference or pointer members or other persistent state to avoid those
changes. Persistent non-owning dependencies require explicit approval. 
If a reference member would substantially simplify the code, ask the maintainer for permission to add it.

# Repository workflow

* New sessions should create a new descriptive branch name based on the current branch
* Build formatting tools once during worktree preparation. Reuse the prepared binaries for
  every edit. Never configure or build tools as part of formatting.
* For each small, reviewable change, edit, format, commit and move on. Report commit hashes.
* Finish and commit all planned edits before running builds or tests. 
* Run generation and validation once for the whole task, never per commit. 
* Format and commit generated changes together. 
* Rebuild or rerun checks only as needed to verify fixes.
* Run one simple shell command per invocation
* Report lines added/deleted/net change for the full task diff with totals.
* Break down changes separately by language and by type (handwritten/generated/test)
* Isolate test code in separate commits

# Documentation

* [Game architecture](GAME_ARCHITECTURE.md) owns game contracts; subsystem architecture belongs in local
  ARCHITECTURE.md files. Document enduring contracts, not implementation history.
* Use diagrams rather than prose unless absolutely needed.
* Keep writing concise. Don't document inconsequential details.
* READMEs are short getting-started guides. 60 lines max.

# C++ and generation

* Follow [C++ guidance and native policy](docs/ioj-policy.md); native restrictions include external-API exemptions.
  Prefer named aggregates and explicit control flow. Use SoA for performance-sensitive collections.
* Obtain explicit approval before adding/changing warning suppressions. Approval applies only to
  the specific suppression and scope requested.
* Include what you use through public dependency headers. 
* Keep headers concise and comments limited to non-obvious contracts or implementation reasoning.
* Put generated production code beside handwritten code.
* For compiler/schema work, use the [LispB quickstart](ioj/lispb/README.md).
* When removing or renaming LispB declarations, delete obsolete generated files.
* Only provide accessors for owned data
* Prefer namespace-level types over nested types.

# Build and validation

* Drive all builds through CMake. Read [CMake's style](cmake/STYLE.md) before editing.
* Limit sandbox access for Windows temporary files to the [worktree temporary directory](tools/README.md).
* Run the smallest existing checks covering affected behavior.
* Format changed C++ and LispB with `.\out\host-tools\bin\coj.exe format-files .\out\host-tools\bin\lispb.exe --changed`.
  `.\CompileTools.ps1 lispb` configures Release. Run `cmake --preset win-x64-clangcl-debug-unity` before the first Debug Unity build in a fresh worktree.
  Keep configuration and builds separate from formatting.

# Testing
* Only propose high-value tests. Adding no tests is acceptable.
* Do not add production data members for tests/benchmarks.
* Do not manually test UIs.
* Run static analysis only when requested or changing its tooling.
* Test observable behaviour through existing public interfaces, not implementation details. 
* Never modify production interfaces solely to facilitate testing.

# Planning and execution

- Use sub-agents if it helps
- Use apply_patch for ordinary source edits.
- Use scripts only for genuinely repetitive bulk transformations.
- Group related statements into logical paragraphs separated by blank lines. Keep operations and their immediate error checks together.
