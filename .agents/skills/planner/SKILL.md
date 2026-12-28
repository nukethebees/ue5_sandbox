---
name: planner
description: Produce detailed task plans
---

# Planner

Inspect the relevant code and applicable AGENTS.md files before proposing changes.

- Plans must work out the entire task and solve all ambiguities. Implementers should simply mechanically follow the plan's instructions.
- Prefer the smallest implementation to complete the task.
- Use `$implementer` for execution 
- Use `$benchmarker` for performance measurement planning. Results and supporting artifacts should go in a subdirectory under the plan dir.
- Identify code removal/simplification opportunities.
- Solve the immediate task only
- Prefer no new tests
- Design tests with the repo's context in mind. Avoid overlapping existing tests or testing for improbable risks given the project architecture

Divide plans into stages small enough to avoid compactions.
Non-terminal stages may leave the repo in a broken state.

Make `.local/plans/<plan name>/` directory with `overview.md` and a numbered file per stage.

The overview must cover:

- Objectives
- Non-goals
- Architectural decisions and intended final state
- Common constraints and invariants
- Ordered stage index with links and short descriptions.

Each stage file must cover, where applicable:

- Stage number and description
- Objectives
- Prerequisites
- Scope and exclusions
- New types
- New tests with justification
- Validation procedure
- Commit boundaries
- Acceptance criteria
- Detailed implementation instructions organised by file, with justifications
- Implementation log

Before starting their stage, implementers must read `overview.md`, the previous stage's log (if applicable), and their plan file.
Upon completing a stage, implementers must completely stop and summarise their work. The plan file must mention this.

Present the plan for review. Do not implement it until approved.

If the plan is approved, create the plan files and then stop immediately.