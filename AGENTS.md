Unreal Engine 5.8 space combat game; simulation-heavy C++ with SoA storage.

# Project and engineering

* Use level terminology in code, tools and architecture; player-facing text may say mission.
  Application owns process lifecycle and coordinates subsystems; implementation stays with its native owner.
* Prefer native development until Unreal integration is needed; standalone tools belong in tools/.
* Prefer simple, explicit systems, clear ownership, contiguous storage and existing abstractions.
  Avoid speculative generalisation and template frameworks. Use meaningful, semantically complete names.
* Inspect relevant implementation before editing. Add only requested functionality; no speculative
  features or defensive code for unobserved, unlikely problems. Existing code and tests do not establish
  requirements. Do not preserve old implementations or APIs solely because they exist.
* Removal means removing the old path, not renaming it. Replace experimental workflows without obsolete
  wrappers, fallback execution or duplicate configuration unless compatibility is requested.
* Never change architecture autonomously. If requirements conflict with it, stop, explain the concrete
  obstacle and await instructions. Do not work around it.
* Always ask permission before making changes outside the explicitly
  agreed scope. Each approval covers only the specific change requested.

### Explicit dependencies

Pass non-owning dependencies through function parameters. Change the API, function signatures and
call sites as needed. Never add reference or pointer members or other persistent state to avoid those
changes. Persistent non-owning dependencies require explicit approval.

# Repository workflow

* Use ordinary Git. Start new work on a new branch from the assigned worktree's current branch.
  Keep other worktrees isolated. Create worktrees or delegate only on request.
* Commit incrementally in small, easily reviewed commits. Each commit must contain one logical
  change, include related generated artifacts and leave the codebase buildable. Report commit hashes.
* Keep unrelated changes separate and avoid unrelated cleanup. Squash only on explicit request.
  Obtain explicit approval before integrating into dev. Ask before destructive operations.
* Run one simple shell command per invocation. Review the complete diff; format and validate affected
  functionality. Report additions, deletions and net changes separately for handwritten/generated files.
* Give progress updates. Answer maintainer questions and report changes, checks and unresolved issues
  concisely in the final response.

# Documentation

* [Game architecture](GAME_ARCHITECTURE.md) owns game contracts; subsystem architecture belongs in local
  ARCHITECTURE.md files. Document enduring contracts, not implementation history.
* Update existing diagrams/tables rather than append prose. Replace a changed contract's description;
  do not append another explanation. Never duplicate information across documents or document
  mechanically enforced coding rules in agent instructions.
* Keep READMEs concise and user-oriented; detailed usage belongs in local READMEs or docs/.
  Discover linked guides according to task scope; they are not an unconditional reading list.
* Keep roadmaps in .local/plans/ and disposable hand-offs in .local/handoffs/; never commit either.

# C++ and generation

* Use integer simulation ticks for gameplay timers, cooldowns, delays and scheduling. Convert authored
  durations at initialisation. Never use wall-clock time or floating-point countdowns for gameplay.

* Follow [C++ guidance and native policy](docs/native-policy.md); native restrictions include external-API exemptions.
  Prefer named aggregates and explicit control flow. Use SoA for performance-sensitive collections.
* Obtain explicit approval before adding/moving warning suppressions, changing their scope, weakening
  checks or circumventing restrictions, including hand-rolled equivalents. Approval applies only to
  the specific suppression and scope requested; existing approvals do not authorize new ones.
* Include what you use through public dependency headers. Keep headers concise and comments limited
  to non-obvious contracts or implementation reasoning.
* Keep borrowed views within storage lifetime and reacquire them after invalidating mutations.
  Assert impossible inputs at responsible boundaries; handle legitimate optional sentinels first.
  Reuse phase guarantees rather than repeat inner-loop validation. Log failed null checks.
* Put generated production code beside handwritten code, never in production generated/ directories.
  Generated test fixtures may use them. For compiler/schema work, use the
  [LispB guide](native/lispb/README.md).

# Build and validation

* Drive all builds, including UBT, through CMake. Before changing CMake, read [its style](cmake/STYLE.md).
  Use the [build/test guide](README.md#tests) for commands, scope selection and build coordination.
* Run the smallest existing checks covering affected behavior; prefer native checks.
  Reserve full editor builds/cooks for changes requiring them; run needed Unreal tests last.
* Format changed C++ with `coj format --changed`, not direct clang-format.
* Create tests only when explicitly asked. Keep automated tests/fixtures separate from production.
  Tests must respect contracts unless testing invariant detection; prefer normal commands/events.
* Do not add production data members solely for tests/benchmarks without explicit approval.
  Keep test state in fixtures and pass inputs/output collectors explicitly.
* Manual UI testing requires an explicit request, including accessibility driving or temporary scripts.
  Existing automated UI tests may run normally. Never use screenshots, recordings or image validation.
* Run static analysis only when requested or changing its tooling; ASAN only when explicitly requested.
