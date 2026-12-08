# Build ownership

```mermaid
flowchart TD
    P[Preset generator] --> C[CMake]
    C --> N[Native libraries and tools]
    C --> G[Generated inputs]
    N --> U[UnrealBuildTool]
    G --> U
    U --> E[Editor]
    U --> D[Unreal game DLL]
    C --> H[Native player executable]
    D -->|linked by| H
```

[Build and play](../README.md#build-and-play) · [Tests](../README.md#tests) · [CMake style](STYLE.md)
