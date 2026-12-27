# Build ownership

```mermaid
flowchart TD
    C[CMake] --> L[ioj.lib]
    C --> B[LispB host compiler]
    B --> G[Generated inputs]
    G --> L
    L --> H[ioj-game / ioj.exe]
    L --> T[ioj-headless, tests and benchmarks]
    C --> DXC[DXC] --> Shader[render.dxil] --> H
    SDL[SDL3, ImGui and TinyBVH] --> H
    R[Shared oneTBB and optional Tracy runtimes] --> H
    R --> T
```

[Commands](../README.md#commands) · [CMake style](STYLE.md)
