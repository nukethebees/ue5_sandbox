# Game architecture

## Runtime

```mermaid
flowchart TD
    A[Application] -->|owns and advances| S[LevelSim]
    A -->|ticks| U[Unreal]
    SDL[SDL devices] --> A
    A -->|menu events and viewer motion| U
    U -->|typed requests| A
    S -->|borrowed simulation data| H[FLevelPresentationHost]
    H --> V[Player view and HUD]
```

`Application` owns the main loop. The native player builds the simulation from the authored level and keeps the resolved presentation inputs across world travel. Once the world is ready, Unreal initializes its actors from those inputs and the first frame. The player handles an initial terminal result or starts the level in the requested mode.

Unreal borrows frame columns for each synchronous presentation call. On unload, the player publishes results, destroys the simulation, and rewinds its arena. [Unreal property categories](Plugins/SpaceGame/Categories.md)

## Native and Unreal message queues

Each endpoint owns its outgoing queue. Payloads live in typed columns. A single list of `(kind, index)` entries per direction preserves enqueue order across message types.

```mermaid
sequenceDiagram
    participant A as Application
    participant N as NativeEndpoint
    participant U as UnrealEndpoint
    A->>N: publish()
    N->>U: IojPlayer_Exchange (synchronous input and presentation updates)
    U->>U: Dispatch native messages in order
    U-->>N: Borrowed UnrealMessages (UI requests and engine events)
    N-->>A: Clear the native outbox and return the reply view
    A->>A: Consume replies in order
    A->>N: release_replies()
    N->>U: IojPlayer_ReleaseMessages clears the Unreal outbox
```

Reply spans are valid until the next exchange, engine tick, or release. If a handler publishes more work, `Application::consume_replies` continues from its cursor in the refreshed view. [Message types](native/player/include/ioj/host/messages.h) · [Host API](native/player/include/ioj/host/game_host_api.h)

## Level loading

```mermaid
flowchart TD
    S[Scheme level or campaign] -->|evaluate imports| R[sandbox-s7]
    R -->|owned AST| A[native-level-authoring]
    A -->|decode records| V[native-levels validation]
    V --> N[Native simulation]
    V --> U[Unreal level loader]
```

The catalog and its entries share one interpreter. Each has its own nested-import budget and diagnostics, so a broken level leaves its siblings loadable. [Author a level](LevelScripts/README.md) · [Script-facing records](lispb/schema/level_inputs.lispb)

## Fixed tick

| Phase | Work and data lifetime |
| --- | --- |
| Preparation | Commit spawns. Publish lookup rows and the spatial index. |
| Thinking | Read the snapshot to choose tasks, movement, and fire commands. |
| Action | Move and fire. Refresh spatial membership. |
| Resolution | Apply damage and publish deaths. Sample level logic while rows still exist. |
| ResolutionCommit | Remove entities and compact storage. Row handles expire. |
| BetweenTicks | Read fresh presentation views and dispatch tick-end events. |

`SpatialQueryManager` owns the spatial index. A `LevelEntityRef` names an authored slot whose `EntityId` and ledger history survive death. Reacquire views after storage moves. [Phase implementation](native/simulation/src/levels/level_sim.cpp) · [Level timing](LevelScripts/docs/logic.md)

Preparation drains carrier launches in FIFO order up to each team's cap. Authored fighters bypass the cap. Carriers launch fighters in a vertical column above their collision bounds. The capital proxy previews the column.

## SandboxISMC rendering

SpaceGame uses SandboxISMC to render unit-scale fighters and lasers. Meshes must supply resident, inlined LOD0 buffers. Replacing the mesh invalidates the snapshot.

Each 16-byte transform stores three finite component-space floats and a 32-bit packed rotation. The level collision grid sets gameplay bounds. [Native layout](native/ismc/lib/include/ioj/ismc/transform.h) · [Shader input](Plugins/SandboxISMC/Shaders/Private/PackedInstanceInput.ush)

The vertex factory uses the custom instance-input hook in the project's UE 5.8.4 patch series. [Engine patches](unreal/engine/README.md) · [Instance lab](Plugins/SandboxISMCLab/README.md)
