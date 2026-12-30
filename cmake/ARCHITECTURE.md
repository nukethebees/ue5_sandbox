# Build ownership

```mermaid
flowchart TD
    C[CMake] --> L[ioj.lib]
    C --> CLI[Configuration-specific LispB CLI]
    CLI --> Tests[Python CLI tests]
    S[CompileTools.ps1] -->|Release install| B[host-lispb]
    S -->|Cargo Release| J[host-coj]
    S -->|Cargo Release| Driver[host-benchmark-tools]
    Driver --> Workloads[Benchmark workloads]
    J --> F[Formatting]
    B --> F
    J --> U
    B --> G[Generated inputs]
    L --> I[Ioj external module]
    G --> U[UnrealBuildTool]
    I --> U
    U --> E[Editor modules]
    U --> D[Unreal game DLL]
    L --> H[ioj-game / ioj.exe]
    L --> T[ioj-headless, tests and benchmarks]
    D -->|IojGame exports| H
    R[Shared oneTBB and optional Tracy runtimes] --> I
    R --> H
    R --> T
```

[Commands](../README.md#commands) · [CMake style](STYLE.md)
