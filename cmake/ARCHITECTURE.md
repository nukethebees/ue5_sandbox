# Build ownership

```mermaid
flowchart TD
    C[CMake] --> L[ioj.lib]
    C --> B[LispB host compiler]
    B --> G[Generated inputs]
    G --> L
    L --> H[ioj-game / ioj.exe]
    L --> T[ioj-headless, tests and benchmarks]
    C --> DXC[DXC cs_6_5] --> Shader[render.dxil with root signature] --> H
    SDL[SDL3 window and input] --> H
    SDK[Windows SDK] --> DX[D3D12 and DXGI] --> H
    SDK --> Compiler[d3dcompiler] --> UI[ImGui DX12 backend] --> H
    DX --> UI
    R[Shared oneTBB and optional Tracy runtimes] --> H
    R --> T
```

[Commands](../README.md#commands) · [CMake style](STYLE.md)
