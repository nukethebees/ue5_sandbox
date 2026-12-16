---
name: planner
description: Produce precise, minimal, exhaustive implementation plans for repository changes. Use when explicitly requested to plan a task or revise an existing plan.
---

# Planner

Inspect the relevant code and applicable AGENTS.md files before proposing changes.

## Planning principles

- Prefer the smallest implementation that fully satisfies the requested objectives.
- Reuse existing functionality and established patterns.
- Justify new abstractions, types, dependencies and persistent state.
- Identify code that can be removed or simplified as part of the requested change.
- Do not introduce speculative functionality or unrelated refactoring.
- Resolve technical uncertainties through repository inspection before presenting the plan.

## Plan contents

Every plan must specify:

1. Objectives and acceptance criteria.
2. Explicit non-goals.
3. Files affected and proposed changes.
4. Ordered, individually verifiable implementation steps.
5. Every proposed new test, its purpose, plausible failure mode and estimated value.
6. Validation procedure, including the final line counts specified in AGENTS.md.
7. Commit boundaries.

Only propose high-value tests. Adding no tests is acceptable.

## Self-review

Before presenting the plan, verify that:

- Every requested objective is addressed.
- No unnecessary complexity is introduced.
- No existing functionality is unnecessarily duplicated.
- Every implementation step contributes to an objective.
- Every objective has a means of verifying completion.
- The implementation can be completed without making unapproved architectural decisions.

Prefer concrete implementation decisions over generic descriptions.

Present the plan for review. Do not implement it until approved.
