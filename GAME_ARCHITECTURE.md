# Game architecture

## Runtime

```mermaid
flowchart TD
    subgraph UE[Unreal]
        E[UnrealEndpoint] -->|dispatches frame| O[ATestBatchOrchestrator]
        O -->|owns and ticks| H[FLevelPresentationHost]
        H --> V[Level visuals and HUD]
    end
    SDL[SDL devices] --> A[Application]
    A -->|owns and advances| S[LevelSim]
    S -->|borrowed frame data| A
    A -->|ticks| UE
    A -->|frames, menu events and viewer motion| E
    E -->|typed requests| A
```

`Application` owns the main loop. The native player builds the simulation from the authored level and keeps the resolved presentation inputs across world travel. Once the world is ready, Unreal initializes its actors from those inputs and the first frame. The player handles an initial terminal result or starts the level in the requested mode.

Unreal borrows frame columns for each synchronous presentation call. On unload, the player publishes results, destroys the simulation, and rewinds its arena. [Unreal property categories](Plugins/SpaceGame/Categories.md)

## Native and Unreal message queues

In both directions the boundary exposes only read-only views of sender-owned storage, including nested strings and collections.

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
    N->>N: Clear the native outbox
    N-->>A: Return the reply view
    A->>A: Consume replies in order
    A->>N: release_replies()
    N->>U: IojPlayer_ReleaseMessages() acknowledges consumption
    U->>U: Clear the Unreal outbox
```

Several reply batches can be consumed between engine ticks. If a handler publishes more work while draining a batch, `Application::consume_replies` continues from its cursor in the refreshed view. Unreal clears the batch once native acknowledges it. Reply spans are valid until the next exchange, engine tick, or release. [Message types](native/player/include/ioj/host/messages.h) · [Host API](native/player/include/ioj/host/game_host_api.h)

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

The first frame exists at tick zero. Native commits the initial spawns and publishes their lookup rows and spatial index before Unreal initializes presentation. An authored `initially` effect can end the run at tick zero.

```mermaid
flowchart TD
    subgraph Startup[Before the first tick]
        Load[Load the level definition and build simulation inputs]
        Load --> Init[Uninitialised]
        Init -->|Initialize subsystems, commit spawns and publish lookups and spatial index| Stable[StableSetup]
        Stable --> Zero[Reset clock, enter Paused and dispatch initial tick-end events]
        Zero --> World[Open the Unreal world and initialize presentation from the first frame]
    end
    subgraph Loop[Fixed tick loop]
        Boundary[BetweenTicks] -->|Running and a tick is due| Prep[Preparation]
        Prep --> Think[Thinking] --> Act[Action] --> Resolve[Resolution]
        Resolve --> Commit[ResolutionCommit] --> Boundary
        Boundary -->|Paused or waiting for a full tick| Boundary
    end
    World -->|Apply launch mode if the level is still live| Boundary
    Boundary -->|Win, stop or world teardown| Stop[Stopped]
    Stop --> Unload[Record the result and release level storage]
```

`LevelSim::advance` dispatches pending tick-end events on entry to a live level and after each completed tick. A paused level can therefore consume a resume request without advancing simulation time. A running level can complete several fixed ticks before Unreal receives the next frame.

| Phase | Work and data lifetime |
| --- | --- |
| Preparation | Commit spawns. Publish lookup rows and the spatial index. |
| Thinking | Read the snapshot to choose tasks, movement, and fire commands. |
| Action | Move and fire. Refresh spatial membership. |
| Resolution | Apply damage and publish deaths. Sample level logic while rows still exist. |
| ResolutionCommit | Remove entities and compact storage. Row handles expire. |
| BetweenTicks | Dispatch tick-end events in queue order. After advance returns, native builds the presentation frame from fresh views. |

`SpatialQueryManager` owns the spatial index. A `LevelEntityRef` names an authored slot whose `EntityId` and ledger history survive death. Reacquire views after storage moves. [Phase implementation](native/simulation/src/levels/level_sim.cpp) · [Level timing](LevelScripts/docs/logic.md)

Preparation drains carrier launches in FIFO order up to each team's cap. Authored fighters bypass the cap. Carriers launch fighters in a vertical column above their collision bounds. The capital proxy previews the column.

## SandboxISMC rendering

SpaceGame uses SandboxISMC to render unit-scale fighters and lasers. Meshes must supply resident, inlined LOD0 buffers. Replacing the mesh invalidates the snapshot.

Each 16-byte transform stores three finite component-space floats and a 32-bit packed rotation. The level collision grid sets gameplay bounds. [Native layout](native/ismc/lib/include/ioj/ismc/transform.h) · [Shader input](Plugins/SandboxISMC/Shaders/Private/PackedInstanceInput.ush)

The vertex factory uses the custom instance-input hook in the project's UE 5.8.4 patch series. [Engine patches](unreal/engine/README.md) · [Instance lab](Plugins/SandboxISMCLab/README.md)
