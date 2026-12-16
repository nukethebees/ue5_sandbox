---
name: experimental-migrator
description: Archive, squash, rebase and migrate experimental
  development onto dev while preserving changes made to dev.
---

# Experimental Migrator

## Branch conventions

- `dev`: authoritative development baseline.
- `experimental`: active experimental development.
- `experiment-archive/YYYY-MM-DD-name`: immutable archive
  of experimental development before migration.

## Migration procedure

### 1. Preparation

- Ensure the working tree is clean.
- Fetch the latest remote references.
- Identify the experimental HEAD and target dev HEAD.
- Identify their common ancestor.
- Inspect the changes made independently on both branches.

### 2. Archive

- Rename the existing experimental branch to
  `experiment-archive/YYYY-MM-DD-name`.
- Push the archived branch.
- Verify that the remote archive points to the exact
  original experimental HEAD.
- Create a new `experimental` branch from the archive.
- Remove any obsolete remote experimental branch name
  only after verifying the archive.

Never modify or rewrite an archived branch.

### 3. Squash

- Squash all experimental changes since the common ancestor
  into one commit.
- Write a meaningful commit message summarising the changes.
- Verify that the resulting tree is identical to the
  archived experimental tree.

Squashing must not introduce any source changes.

### 4. Rebase

Rebase `experimental` onto the identified dev HEAD.

Preserve the changes made independently on dev.

The objective is to migrate experimental functionality onto
the current development architecture, not to restore the
architecture on which the experiment was originally based.

### 5. Conflict resolution

Resolve straightforward conflicts autonomously.

Prefer the current dev architecture, interfaces, conventions
and infrastructure when adapting experimental functionality.

Do not:

- Revert unrelated changes made on dev.
- Restore superseded implementations.
- Introduce compatibility layers merely to avoid migration.
- Silently discard experimental functionality.
- Mechanically prefer either side of every conflict.
- Weaken tests, diagnostics or repository policies to make
  the migration succeed.

If the branches have materially incompatible designs, stop
and consult the user.

Explain:

- What changed on dev.
- What changed on experimental.
- Why the approaches conflict.
- The available integration approaches.
- The recommended approach and its trade-offs.

Do not make consequential architectural decisions without
user approval.

### 6. Semantic migration

After rebasing, inspect the entire experimental change set
for incompatibilities with the new baseline.

Do not assume that a conflict-free rebase constitutes a
successful migration.

Adapt experimental functionality to the current architecture.
Keep post-rebase adaptations in separate commits so that they
can be reviewed independently.

### 7. Validation

- Review the resulting diff against dev.
- Report that diff using the three line-count categories in AGENTS.md.
- Verify that dev is an ancestor of experimental.
- Build the affected targets.
- Run the relevant tests.
- Run relevant performance benchmarks.
- Check for unintended regressions.
- Report unresolved issues and architectural decisions.

Do not merge into dev automatically.
Do not reset or discard the archive.
Do not force-push without explicit authorisation.
