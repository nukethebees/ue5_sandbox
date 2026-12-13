# Build ownership

```mermaid
flowchart TD
    C[CMake] --> L[ioj.lib]
    C --> B[LispB host compiler]
    B --> G[Generated inputs]
    L --> I[Ioj external module]
    G --> U[UnrealBuildTool]
    I --> U
    U --> E[Editor modules]
    U --> D[Unreal game DLL]
    L --> H[ioj-game / ioj.exe]
    L --> T[ioj-headless, tests and benchmarks]
    D -->|IojGame exports| H
    R[Shared mimalloc, oneTBB and optional Tracy runtimes] --> I
    R --> H
    R --> T
```

[Build and play](../README.md#build-and-play) · [Tests](../README.md#tests) · [CMake style](STYLE.md)
