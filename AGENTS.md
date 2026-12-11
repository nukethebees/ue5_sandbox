Unreal Engine 5.8 project.

# Project Context

* Simulation-heavy C++ space combat game with heavy SoA use. Prefer simple, explicit systems.
* Intentional, bounded latency is acceptable in gameplay systems. When a pass reuses an earlier result, state when it is published and the maximum delay in simulation ticks.
* `GAME_ARCHITECTURE.md` is the canonical reference for architectural contracts and invariants. Keep it lean and concise, record enduring design decisions, and keep project history elsewhere. Prefer compact representations such as Mermaid diagrams when they communicate the design more clearly.
* A playable level may be called a mission in player-facing text. Use level terminology in code, scripts, tools and architecture. Application owns process lifecycle and coordinates subsystems. Keep subsystem implementation with its native owner.
* Prefer `native/` for faster builds and tests until Unreal integration is needed.
  Standalone developer tools may live under `tools/`.

# Working in this repository

* Use ordinary Git in the assigned worktree. Continue on its feature branch or start a new feature from HEAD. Keep other worktrees and their branches isolated. Create worktrees or delegate only on request.
* Leave changes unstaged for review. Stage, commit or integrate into `dev` only with explicit maintainer approval. Put one logical change in each commit and include its related generated files and artifacts in the same commit. Report commit hashes. Ask before destructive operations.
* Review the complete diff, format and validate affected functionality. Report additions, deletions and net changes separately for handwritten and generated files.
* Run one simple shell command per invocation.


# Builds

* Drive all builds, including UBT, through CMake. Read [CMake style](cmake/STYLE.md) before editing CMake files.
* Build affected targets and run relevant CTest labels. Fast loop:
  `ctest --test-dir out/build/native -L <subsystem> -LE "soak|compile-contract"`.
  Run the smallest existing checks that cover the changed behavior. Run a full Unreal editor
  build or game cook only when the change requires it.
* `native-simulation-tests` runs the simulation suite. `native-tests` includes native soak and
  compile contracts and excludes standalone developer tools.
* Developer-tool tests are opt-in by scope: run them for changes to tools/tests, their directly
  consumed interfaces, protocols, formats or configuration, shared build/tool infrastructure,
  or tool diagnosis. Use focused tests for affected dependencies and
  `cmake --workflow --preset tool-tests` for shared or uncertain tool infrastructure.
* Never overlap builds against the same build directory or shared Unreal output. Investigate
  lock or resource conflicts before retrying. Use native unity presets (default batch size 8)
  and preserve target-specific exclusions. Use non-unity builds for include isolation or unity
  failures. Keep Unreal's configured unity policy unless measuring it separately.
* Set `IOJ_ROOT` to the absolute shared tools/temp root. Stable tools live under
  `%IOJ_ROOT%\tools\<ToolName>\bin`. Invoke tools, including `clang-tidy`, from PATH.
* Use `%IOJ_ROOT%\tmp\<worktree-name>` for Windows temporary files. Allow that directory in
  the sandbox without granting user-profile access for temp-path failures.

* Limit benchmarks to three minutes total without competing heavy workloads. Use the revision comparison and Tracy workflows in [benchmarks](docs/benchmarks.md).

# Agent Behaviour

* Inspect relevant code to establish facts. Ask when unclear and implement once context is
  sufficient. When granted autonomy, resolve reasonable ambiguities and keep scope controlled.
* Add only code the maintainer has requested. Never add code or features for possible future
  use. Never add defensive code for an issue that is unlikely or has not been observed.
* Existing code and tests do not constitute requirements in themselves. Do not preserve incidental behaviour at the expense of architectural simplicity.
* When the goal is removal or simplification, never treat a rename as satisfying the request.
* Never change architecture autonomously. If the requested work cannot reasonably be done
  within the specified architecture, or a serious issue or conflicting requirement calls the
  design into question, stop. State the concrete obstacle and wait for further instructions
  from the maintainer. Do not attempt a workaround.
* Suggest out-of-scope improvements for approval before implementing them.
* Use progress updates for status and answer maintainer questions in the final response.
  Report changes, checks and unresolved issues. Mention static analysis, sanitizers or Unreal
  validation only when requested or relevant.
* Keep READMEs concise and user-oriented. Put detailed usage in local READMEs or `docs/`,
  game architecture in `GAME_ARCHITECTURE.md`, other architecture in local `ARCHITECTURE.md`,
  local roadmaps in `.local/plans/` and disposable hand-offs in `.local/handoffs/`.
  Never commit roadmaps or hand-offs from those directories.
* When replacing experimental architecture or workflows on a feature branch, remove the old
  path unless the maintainer requests compatibility. Use the branch for rollback. Remove
  obsolete implementations, wrappers, fallback execution and duplicate configuration. Avoid
  speculative alternatives.

# Native C++ policy

* Follow the [native C++ policy](docs/native-policy.md). Prefer named aggregates, contiguous storage, clear ownership and explicit control flow.
* Restricted standard-library values imposed by an external API may be consumed in deduced automatic locals, including through copies, moves, references, structured bindings and member access. Introducing restricted types through construction, factories, persistent storage, aliases or project-defined interfaces requires explicit user approval.
* Obtain explicit maintainer approval before adding or moving a C++ warning suppression, changing
  its scope, weakening a check, or circumventing a restriction, including through a hand-rolled
  equivalent. Approval covers only the specific suppression and scope requested for that task.
  Never treat a previous approval or an existing suppression as authorization for a future suppression.

# Coding Style

* For classes with trailing-underscore data members, name getters without a `get_` prefix.
  Preserve names required by external interfaces and getters whose unprefixed names conflict
  with existing members.
* Use Unreal Engine C++, `snake_case` functions/variables, `TitleCase` types, east const, and braces.
  Do not prefix booleans with `b_`. Prefer `auto` when the type is obvious and simple C++ over template metaprogramming.
* Declare one variable/data member per declaration and line; never combine declarators.
* Order handwritten and generated type declarations: aliases and constexpr constants (with
  supporting nested types), constructors, destructors, copy/move special members, operators,
  ordinary member functions, then data members. Put static factories with ordinary functions.
  Keep data members last and separate distinct groups with blank lines.
* Put forward declarations before definitions, separated by a blank line.
* Include what you use in headers and source files. Include the public header that declares
  each dependency, including standard-library facilities and required template specializations.
* Keep headers concise. Comment declarations only for non-obvious contracts names/types cannot
  express; put implementation explanations in source files. Never restate routine declarations,
  members, or code in comments.
* Prefer SoA for related performance-sensitive collections. Save loop bounds as const locals.
* Name repeated long expressions with local values/views. Keep views within storage lifetime
  and never retain them across invalidating mutations.
* Assert impossible internal inputs at the responsible boundary; never silently turn them into
  null/missing results.
  Handle legitimate optional sentinels before stricter bulk operations. Reuse phase guarantees
  instead of repeating inner-loop validation. Tests must respect contracts unless testing
  invariant detection; prefer normal commands/events for simulation scenarios.
* Log warnings/errors for failed null checks rather than returning silently.
* Separate related code blocks with whitespace. Make long-function control flow easy to scan
  while keeping coupled statements together. In non-trivial functions, separate distinct guards,
  validation, setup, state transitions, loops, and final publication/returns with blank lines.
  Generally leave a blank line after a control-flow block before the next independent statement.
* Use a switch for repeated comparisons against the same enum.
* Order includes by matching header, internal project, external project, third-party/platform,
  then standard library. Preserve required Unreal generated-header and platform include ordering.
* Group large classes' member declarations and definitions by category using:
  ```cpp
  /* **************************************** */
  // Category
  /* **************************************** */
  ```
  Order categories by lifecycle/control flow; align header/source order where practical.
  In `.cpp` category groups, omit blank lines between adjacent function definitions; separate
  categories with blank lines around banners.
* Prefer `std::in_place`/`std::unexpect` for `std::expected` returns when they avoid copies/moves.
* Prefer concise but semantically complete variable names. Do not omit meaningful nouns or
  qualifiers merely to shorten identifiers. Names should remain understandable at their use sites
  without consulting their declarations. Names must accurately describe what objects represent.
* Avoid anonymous-namespace `.cpp` constants: Unreal unity builds can merge translation units.
  Prefer `static constexpr` members or `inline constexpr` constants in a specific named namespace.

# Code Reuse

* Put generated production code beside handwritten code in normal source/include trees, never
  production `generated/` directories. Generated test fixtures may use them.
* Reuse existing code when it performs the task.
* Define closed language keyword enums in Lispb; generate serialized names and parsing. Keep
  contextual grammar restrictions explicit. Do not create enums for open identifiers or property
  names already owned by record metadata.
* Keep generated code simple and debuggable. Share repetitive typed SoA operations through
  existing column packs when this reduces total code; generate schema-specific behavior explicitly.
  Avoid extra type-description systems or elaborate template frameworks.
* Emit compiler-owned C++ symbols through existing typed CppIR and the scope-aware renderer.
  Never bypass resolution with qualified names embedded in generated text or local namespace
  stripping. Reserve opaque text for authored C++ and syntax the IR cannot express.

# LispB compiler pipeline

* Only the lexer may classify LispB characters, recognize tokens and keywords, or decode literals. Retain the original spelling and source span.
* The lexer assigns every numeric literal its type and value. Downstream stages must use the
  typed payload and must never reinterpret numeric spelling. Semantic analysis may convert
  typed values for its domain. C++ generation owns C++ literal syntax and suffixes.
* Only the parser constructs source syntax from tokens. Macro expansion constructs syntax using the same typed representation and preserves expansion provenance.
* Evaluation owns binding resolution, expression evaluation and macro expansion. Semantic analysis interprets evaluated declarations and validates domain models. Interpreting a domain form is semantic analysis.
* Complete analysis of the selected entry before lowering. Lowering constructs target IR. Generation renders target IR to text or binary artifacts. Publication owns destination files, comparison and inventories.
* Pass typed values and handles between stages. Each stage consumes the preceding representation without repeating earlier work. Embedded foreign-language text, intentional string operations, diagnostics and output rendering may operate on strings.

# Formatting

* Format changed C++ with `coj format --changed`; do not invoke `clang-format` directly for normal work.
* For long or visually crowded braced initializer lists, use one initializer per line and a
  trailing comma. Keep short lists compact; judge readability rather than using a fixed item count.

# UI

* Use `BindWidget` for UPROPERTY widgets.
* Use `meta=(GeneratorRoot)` for generated UMG widgets whose root is a panel.
* Consider the repository's Slate DSL where useful. Keep gameplay logic out of UI widgets.

# Testing

* Test the UI manually only when the maintainer explicitly asks. This includes driving
  buttons through accessibility tools or temporary scripts. Let existing fully automated UI
  tests run normally as part of the relevant test workflow.
* Do not use image-based validation, including screenshots or screen recordings.
* Run static analysis only when explicitly requested or modifying its tooling. Run AddressSanitizer (ASAN)
  builds/tests only when explicitly requested.
* Do not add data members to production classes solely to support tests or benchmarks without
  explicit maintainer approval. Prefer APIs that serve both production and validation needs;
  keep test-specific state in fixtures and pass inputs or output collectors explicitly.
* Create tests only when explicitly asked.
* Keep automated tests/fixtures separate from production, in `tests/` or dedicated Unreal test modules.
* Put all Rust test implementations, fixtures, and helpers in each crate's `tests/`, never inline
  or under `src/`. Private-access unit tests may use `#[cfg(test)]` and
  `#[path = "../tests/<module>/mod.rs"]` declarations in source modules.
* Use CQTest/Unreal automation for engine/editor dependencies. Register Unreal Automation
  benchmarks under top-level `SandboxBenchmarks`.
* Prefer native tests and run them in the normal flow. Leave Unreal tests until the task's end.
