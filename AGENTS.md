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
call sites as needed. Avoid adding reference or pointer members or other persistent state to avoid those
changes. Persistent non-owning dependencies require explicit approval. 
If a reference member would substantially simplify the code, ask the maintainer for permission to add it.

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
* Report lines added, deleted and net change for the full task diff, including an overall total.
* Break down changes separately by language.
* Report tests together.
* Answer maintainer questions and any issues concisely in a task's final response.
* Don't commit test code with non-test code

# Documentation

* [Game architecture](GAME_ARCHITECTURE.md) owns game contracts; subsystem architecture belongs in local
  ARCHITECTURE.md files. Document enduring contracts, not implementation history.
* Use diagrams rather than prose unless absolutely needed.
* Keep writing concise. Don't document inconsequential details.
* Keep READMEs to the minimum needed to get started. No implementation details, design history
  or exhaustive reference material.
* Keep the root README a concise getting-started and command reference. Include only a short
  project description, software prerequisites, environment variables and executable commands.
  Use a two-column command table with imperative actions. Keep architecture, implementation
  details, development policies and extended workflows in their respective documentation.
  Update the existing table when build commands change.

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
  [LispB quickstart](ioj/lispb/README.md).
* When removing or renaming LispB declarations, delete obsolete generated artifacts.

# Build and validation

* Drive all builds through CMake. Read [CMake's style](cmake/STYLE.md) before editing.
* Limit sandbox access for Windows temporary files to the [worktree temporary directory](tools/README.md).
* Run the smallest existing checks covering affected behavior.
* Format changed C++ and LispB with the prepared `coj format-files <path-to-lispb> --changed`.
  Use the worktree's built `coj` and the LispB executable selected by CMake for that worktree.
  Avoid `coj format --changed` while it invokes the CMake build workflow.

# Testing
* Only propose high-value tests. Adding no tests is acceptable. Testing should be lean and high value.
* Do not add production data members for tests/benchmarks.
* Do not manually test UIs.
* Run static analysis only when requested or changing its tooling.
* Test observable behaviour through existing public interfaces, not implementation details. 
* Never modify production interfaces solely to facilitate testing.

# Planning and execution

- Save approved plans to `.local/plans/` before implementation.
- Maintain an ordered implementation checklist.
- Do not deviate from approved plans.
- After context compaction or session resumption, reread `AGENTS.md`, and the active plan. Reconcile progress against the working tree before continuing.
- Do not use sub-agents unless asked
- Use apply_patch for ordinary source edits.
- Use scripts only for genuinely repetitive bulk transformations.
- Group related statements into logical paragraphs separated by blank lines. Keep operations and their immediate error checks together.
