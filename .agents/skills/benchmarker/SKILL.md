---
name: benchmarker
description: Use when planning, running or comparing performance measurements.
---

# Benchmarker

- Limit total benchmark execution to three minutes per task unless explicitly authorised otherwise. Count warmups, repetitions and comparisons. Exclude builds.
- Select representative workloads appropriate to the requested depth of investigation.
- Compare equivalent workloads under equivalent conditions.
- Build before measuring and avoid competing workloads.
- Report material regressions without automatically expanding the investigation.
- Store results under `.local/benchmarks/`.

[Benchmark commands](../../../docs/benchmarks.md)
