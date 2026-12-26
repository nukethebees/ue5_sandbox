---
name: planner
description: Produce precise, minimal, exhaustive implementation plans for repository changes. Use when explicitly requested to plan a task or revise an existing plan.
---

# Planner

Inspect the relevant code and applicable AGENTS.md files before proposing changes.

- Front load the work in the plan. Everything must be worked out in advance.
- Plans must be executed by the `$implementer` skill.
- Prefer the smallest implementation that fully satisfies the requested objectives.
- Reuse existing functionality and established patterns.
- Use the `$benchmarker` skill when planning performance measurements.
- Identify code that can be removed or simplified as part of the requested change.
- Plans should only solve the immediate task
- All ambiguities must be resolved before presenting the plan. 
- Ask as many questions as needed.
- Prefer no new tests.
- Tests must be designed with the repo's context in mind. Do not add test things already tested elsewhere or for risks that are unlikely given the project architecture
- Save approved plans to `.local/plans/` before implementation.
- Make a section for logging the per-stage implementation progress

Plans must instruct agents to reread `AGENTS.md` and the active plan after context compaction or session resumption.

Plans that are likely to require multiple compactions must be broken into stages.
A stage should be small enough that it does not result in a compaction.
Agents must stop upon completing a stage and summarise their work.

Plans must list:

- Objectives and acceptance criteria.
- Explicit non-goals.
- New types being introduced
- Files affected with a high-level description of the changes
- All edits listed per file with justification
- Ordered, individually verifiable implementation steps.
- All new tests with justification
- Validation procedure, including the final line counts specified in AGENTS.md.
- Commit boundaries.
- Stage boundaries

Present the plan for review. Do not implement it until approved.
