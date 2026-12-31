# Build ownership

```mermaid
flowchart TD
    C[CMake] --> L[ioj.lib]
    C --> CLI[Configuration-specific LispB CLI]
    CLI --> Tests[Python CLI tests]
    S[scripts/CompileTools.ps1] -->|Release install| B[host-lispb]
    S -->|Cargo Release| J[host-coj]
    S -->|Cargo Release| Driver[host-benchmark-tools]
    Driver --> Workloads[Benchmark workloads]
    J --> F[Formatting]
    B --> F
    B --> G[Generated inputs]
    L --> H[ioj-game / ioj.exe]
    L --> T[ioj-headless, tests and benchmarks]
    R[Shared oneTBB and optional Tracy runtimes] --> H
    R --> T
```

[Commands](../README.md#commands) · [CMake style](STYLE.md)
