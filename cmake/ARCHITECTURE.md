# Build ownership

```mermaid
flowchart TD
    C[CMake] --> L[ioj.lib]
    C --> CLI[Configuration-specific Bee CLI]
    CLI --> Tests[Python CLI tests]
    S[scripts/CompileTools.ps1] -->|Release install| B[host-bee]
    S -->|Release build| Cargo
    Cargo --> J[host-coj]
    Cargo --> Driver[host-benchmark-tools]
    Cargo -->|cargo test| RustTests[Rust workspace tests]
    Driver --> Workloads[Benchmark workloads]
    J --> F[Formatting]
    B --> F
    Schemas[Ordered Bee inputs] --> G[Per-group generation]
    B --> G
    G --> L
    G --> CLI
    G --> Fixtures[Fixture tests]
    B --> Check[Read-only check-generated-code]
    L --> H[ioj-game / ioj.exe]
    L --> T[tests and benchmarks]
    R[Optional Tracy runtime] --> H
    R --> T
```

[Commands](../README.md#commands) · [CMake style](STYLE.md)
