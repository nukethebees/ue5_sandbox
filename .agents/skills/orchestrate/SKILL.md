---
name: orchestrate
description: Coordinate an explicitly requested queue of implementation tasks in one shared worktree with a single integrated build and test cycle.
---

Act as the orchestrator in the current conversation. Own the task queue, shared interfaces, file assignments, verification and Git for this batch. Follow AGENTS.md and GAME_ARCHITECTURE.md. Use the current worktree, branch and build directory for all packages.

Read enough to identify dependencies and shared files. Settle interface contracts before dispatch and take cross-cutting edits yourself where useful. Ask the maintainer about architectural decisions outside the agreed scope. When queued tasks overlap substantially, identify the shared files and ask whether to defer the dependent task. Keep independent work moving. Handle small or sequential work directly.

Spawn up to six `implementation_worker` agents concurrently when there is independent work. Give each the outcome, exclusive file paths (including new files), agreed interfaces and relevant constraints. Keep a short ownership list in conversation. Everyone may read other files. Only the owner edits a file, including during fixes. Reassign it only after its previous owner has stopped editing. You may implement unassigned work yourself.

Keep assignments self-contained. Use a fresh worker context when supported, send relevant paths instead of pasting diffs or conversation history, and reuse the same worker for follow-up. Wait for completion notices. Ask for updates only when a decision or blocker requires one.

Accumulate edits across the requested batch. If the maintainer is still queuing tasks or explicitly holds verification, wait for their release. Once all editing workers are finished, run any required configuration and generation, review the full resulting diff for correctness, consistency, simplicity and architectural compliance, then format, build and run the affected tests together. Temporary compilation failures during editing are acceptable. Only you run these shared operations or mutate Git. Batch diagnostics by file owner, give each relevant worker its corrections, join them all again and repeat the affected checks until complete. Leave changes unstaged unless the maintainer requests staging or commits.

Report the combined batch diff using the three line-count categories in AGENTS.md.

## Context persistence

Once explicitly activated, orchestration remains active
for the remainder of the session unless the user
explicitly disables it.

After any context compaction, reread this SKILL.md
before performing further work.

Preserve the following in any compaction summary:
- Orchestration mode is active.
- Active worker IDs and assignments.
- Current file ownership.
- Outstanding integration and verification work.

Reread this skill before starting each new user task.
