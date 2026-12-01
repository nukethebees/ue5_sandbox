# Game architecture

## Runtime

```mermaid
flowchart TD
    subgraph Native
        A[Application] -->|owns outgoing messages| N[NativeEndpoint]
        A -->|owns and advances| S[LevelSim]
        S -->|borrowed frame data| A
    end
    subgraph UE[Unreal]
        E[UnrealEndpoint] -->|dispatches frame| O[ATestBatchOrchestrator]
        O -->|owns and ticks| H[FLevelPresentationHost]
        H --> V[Level visuals and HUD]
    end
    SDL[SDL devices] --> A
    N -->|Unreal reads on its turn| E
    E -->|native reads on its turn| A
```

`Application::play()` owns the reusable 1 GiB arena and the active level across turns. A launch keeps its definition, options, simulation and controls alive through finalization. Once the world is ready, Unreal initializes its actors from the presentation setup and the first frame. The player handles an initial terminal result or starts the level in the requested mode.

Unreal borrows frame columns for its turn. Native can release the simulation and rewind its arena after Unreal returns. [Unreal property categories](Plugins/SpaceGame/Categories.md)

Native retains the level's control context while the pause menu is open. When native accepts Resume, it sends that context with `ClosePause` and Unreal applies it to the gameplay presentation.

`Application` owns a FIFO for native lifecycle actions. Producers append on the player thread. Each native turn drains the FIFO before preparing the next frame. Actions appended during dispatch join the same batch. Terminal actions end the run. Fatal failure stops dispatch and triggers level and engine cleanup.

The native settings prompt holds the requested menu destination through leave and display confirmation. Stay queues dismissal. Discard and a successful save queue dismissal followed by navigation when a destination was requested.

`main()` owns player error reasons and messages for the lifetime of the run. An `ErrorHandle` indexes both columns. Propagate the original handle to the reporting boundary and report independent cleanup failures after the primary failure.

## Profile persistence

The profile picker lists `.bsave` filenames. The manager evaluates the selected S7 module and owns the active profile in memory. Saving a score atomically replaces that profile's file. Selecting a profile writes `selection.bsave`. Callers must coordinate access to the same file across the load–edit–save cycle. [Profiles and saves](native/profiles/README.md)

## Native and Unreal message queues

**Hard invariant**

> Native and Unreal execute in strictly alternating, non-reentrant turns. Cross-boundary messages are consumed in order during the receiving endpoint's turn. Each endpoint exclusively owns its outgoing storage and clears it at the beginning of its turn.
> In both directions the boundary exposes only read-only views of sender-owned storage, including nested strings and collections, valid through the receiving turn.

```mermaid
sequenceDiagram
    participant N as Native
    participant U as Unreal
    loop Each tick
        N->>N: Clear native outbox, read Unreal messages
        N->>N: Handle input, advance simulation, queue output
        N->>U: Hand off native view
        U->>U: Clear Unreal outbox, dispatch native messages
        U->>U: Tick engine and queue output
        U-->>N: Return Unreal view
    end
```

Native takes the first turn with empty input. Startup and shutdown follow the same ownership rules. Each outbox uses typed vectors and a single ordered list of handles. A setting edit handle carries the setting ID and an index into the vector for its declared value type. A view is valid until its owner begins its next turn. [Message types](native/player/include/ioj/host/messages.h) · [Host API](native/player/include/ioj/host/game_host_api.h)

## Level loading

Native authoring libraries own S7 record decoding and serialization. The editor passes the existing scene and geometry types to concrete native functions. C++26 aggregate traversal stays in Clang-compiled native code.

```mermaid
flowchart TD
    S[Scheme level or campaign] -->|evaluate imports| R[sandbox-s7]
    R -->|owned AST| A[native-level-authoring]
    A -->|decode records| V[native-levels validation]
    V --> N[Native simulation]
    V --> U[Unreal level loader]
```

The catalog and its entries share one interpreter. Each has its own nested-import budget and diagnostics, so a broken level leaves its siblings loadable. [Author a level](LevelScripts/README.md) · [Script-facing records](lispb/schema/level_inputs.lispb)

`LogicDefinition` owns typed expression and effect payloads. Authored expression numbers address its ordered expression list. Expression and effect handles identify the kind and, when it has a payload, the row within that definition. Initial effects and the effects in each rule retain script order. Compilation resolves these references into simulation-owned handles. [Authored logic](native/levels/lib/include/ioj/levels/logic_definition.h)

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

The first win or stop emits the final tick, reason and winner, including when a level ends at tick zero. The player queues that outcome until Unreal receives the final frame. If the level closes earlier, teardown consumes the queued outcome for scoring.

| Phase            | Work and data lifetime                                                                                                 |
| ---------------- | ---------------------------------------------------------------------------------------------------------------------- |
| Preparation      | Commit spawns. Publish lookup rows and the spatial index.                                                              |
| Thinking         | Read the snapshot to choose tasks, movement, and fire commands.                                                        |
| Action           | Move and fire. Refresh spatial membership.                                                                             |
| Resolution       | Apply damage and publish deaths. Sample level logic while rows still exist.                                            |
| ResolutionCommit | Remove entities and compact storage. Row handles expire.                                                               |
| BetweenTicks     | Dispatch tick-end events in queue order. After advance returns, native builds the presentation frame from fresh views. |

`SpatialQueryManager` owns the spatial index. A `LevelEntityRef` names an authored slot whose `EntityId` and ledger history survive death. Reacquire views after storage moves. [Phase implementation](native/simulation/src/levels/level_sim.cpp) · [Level timing](LevelScripts/docs/logic.md)

Preparation drains carrier launches in FIFO order up to each team's cap. Authored fighters bypass the cap. Carriers launch fighters in a vertical column above their collision bounds. The capital proxy previews the column.

## SandboxISMC rendering

SpaceGame uses SandboxISMC to render unit-scale fighters and lasers. Meshes must supply resident, inlined LOD0 buffers. Replacing the mesh invalidates the snapshot.

Each 16-byte transform stores three finite component-space floats and a 32-bit packed rotation. The level collision grid sets gameplay bounds. [Native layout](native/ismc/lib/include/ioj/ismc/transform.h) · [Shader input](Plugins/SandboxISMC/Shaders/Private/PackedInstanceInput.ush)

The vertex factory uses the custom instance-input hook in the project's UE 5.8.4 patch series. [Engine patches](unreal/engine/README.md) · [Instance lab](Plugins/SandboxISMCLab/README.md)
