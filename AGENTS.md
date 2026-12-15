Unreal Engine 5.8 space combat game; simulation-heavy C++ with SoA storage.

# Project and engineering

* Application owns process lifecycle and coordinates subsystems; implementation stays with its native owner.
* Prefer simple, explicit systems, clear ownership, contiguous storage and existing abstractions.
* Never deviate from the agreed plan
* Do not implement unasked for changes for any reason
* If the plan cannot be implemented, stop and work with the maintainer on a new plan
* Do not preserve old implementations or APIs solely because they exist. Aggressively make changes.
* Removal means removing the old path, not renaming it. Replace experimental workflows without obsolete
  wrappers, fallback execution or duplicate configuration unless compatibility is requested.
* Do not make workarounds for issues such as failing builds. Issues must have proper fixes, not hacky workarounds.
* When planning work, every single proposed edit must be described

### Explicit dependencies

Pass non-owning dependencies through function parameters. Change the API, function signatures and
call sites as needed. Never add reference or pointer members or other persistent state to avoid those
changes. Persistent non-owning dependencies require explicit approval.

# Repository workflow

* Always create and switch to a new, descriptively named branch before starting a new task.
  Branch from the current HEAD of whichever branch the task started on.
  Continue existing tasks on their existing branch.
* Build formatting tools once during worktree preparation. Reuse the prepared binaries for
  every edit. Never configure or build tools as part of formatting.
* For each small, reviewable change, edit, format, commit and move on. Report commit hashes.
* Finish and commit all planned edits before running builds or tests. Run generation and
  validation once for the whole task, never per commit. Format and commit generated changes
  together. Rebuild or rerun checks only as needed to verify fixes.
* Run one simple shell command per invocation. 
* Report additions, deletions and net changes separately for handwritten/generated files.
* Answer maintainer questions and any issues concisely in a task's final response.

# Documentation

* [Game architecture](GAME_ARCHITECTURE.md) owns game contracts; subsystem architecture belongs in local
  ARCHITECTURE.md files. Document enduring contracts, not implementation history.
* Use diagrams rather than prose unless absolutely needed.
* Keep writing concise. Don't document inconsequential details.
* Keep READMEs concise and user-oriented

# C++ and generation

* Use integer simulation ticks for gameplay timers, cooldowns, delays and scheduling
* Follow [C++ guidance and native policy](docs/ioj-policy.md); native restrictions include external-API exemptions.
  Prefer named aggregates and explicit control flow. Use SoA for performance-sensitive collections.
* Obtain explicit approval before adding/moving warning suppressions, changing their scope, weakening
  checks or circumventing restrictions, including hand-rolled equivalents. Approval applies only to
  the specific suppression and scope requested; existing approvals do not authorize new ones.
* Include what you use through public dependency headers. Keep headers concise and comments limited
  to non-obvious contracts or implementation reasoning.
* Put generated production code beside handwritten code, never in production generated/ directories.
  Generated test fixtures may use them. For compiler/schema work, use the
  [LispB guide](ioj/lispb/README.md).

# Build and validation

* Drive all builds, including UBT, through CMake. Before changing CMake, read [its style](cmake/STYLE.md).
* Run the smallest existing checks covering affected behavior; prefer native checks.
  Reserve full editor builds/cooks for changes requiring them; run needed Unreal tests last.
* Format changed C++ and LispB with the prepared `coj format-files <path-to-lispb> --changed`.
  Use the worktree's built `coj` and the LispB executable selected by CMake for that worktree.
  Avoid `coj format --changed` while it invokes the CMake build workflow.
* Create tests only when explicitly asked. Keep automated tests/fixtures separate from production.
* Do not add low-value tests.
* Make test suites concise and focus on high-value checks
* Do not add production data members solely for tests/benchmarks.
  Keep test state in fixtures and pass inputs/output collectors explicitly.
* Manual UI testing requires an explicit request, including accessibility driving or temporary scripts.
  Existing automated UI tests may run normally. Never use screenshots, recordings or image validation.
* Run static analysis only when requested or changing its tooling; ASAN only when explicitly requested.

## Planning and execution

- Follow `PLANS.md` when planning and implementing changes.
- Save approved plans to `.local/plans/` before implementation.
- Maintain an ordered implementation checklist.
- Do not deviate from approved plans.
- After context compaction or session resumption, reread `AGENTS.md`, `PLANS.md` and the active plan. Reconcile progress against the working tree before continuing.