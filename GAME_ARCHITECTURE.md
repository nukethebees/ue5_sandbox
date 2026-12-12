# Game architecture

## Runtime

```mermaid
flowchart TD
    subgraph Native
        A["Application<br/>Owns the NativeEndpoint outbox"] -->|owns| L[ActiveLevel]
        L -->|owns| S[LevelSim]
        L -->|owns| V[LevelPresentationSystems]
        S -->|state and events| V
        V -->|presentation data| A
        S -->|frame data| A
        A -->|owns| P["ProfileManager<br/>Active profile and scores"]
    end
    subgraph Unreal
        U[UnrealEndpoint] -->|dispatches frame| O[ATestBatchOrchestrator]
        O -->|world ready or released| U
        O -->|owns and ticks| H[Level presentation host]
        H --> HUD[HUD and level visuals]
        H --> R["SandboxISMC<br/>Fighter and laser rendering"]
        U -->|presents menu state| UI[Menu widgets]
        UI -->|menu selections and edits| U
    end
    SDL[SDL input] --> A
    A <-->|Host API| U
```

## Native and Unreal message queues

> **Invariant:** Native/Unreal turns strictly alternate without reentrancy. Receive messages in order. Each endpoint exclusively owns its outbox, cleared at turn start. Both directions expose read-only sender-owned views, including nested strings/collections, valid through the receiving turn.

```mermaid
sequenceDiagram
    participant N as Native application
    participant U as Unreal
    loop Each host tick
        N->>N: Clear native outbox, read Unreal replies
        N->>N: Handle input, advance simulation, queue output
        N->>U: Hand off frames and presentation commands
        U->>U: Clear Unreal outbox, dispatch native messages
        U->>U: Tick engine and queue replies
        U-->>N: Return ordered Unreal replies
    end
```

Dispatch includes newly appended work. Initialization/frame views borrow active-level storage through
presentation; copy retained data.

## Presentation

```mermaid
flowchart LR
    subgraph Native["Native â€” ActiveLevel"]
        Sim[LevelSim] -->|state/events| P["LevelPresentationSystems<br/>Explosions, HudModel, ObserverCamera, SparkQueue"]
        Input[Observer input] --> P
    end
    subgraph Unreal
        P -->|explosion packets| E[Explosion renderer]
        P -->|HUD samples/changes| H[HUD manager/widgets]
        P -->|pose/speed| C[Camera actor]
        P -->|spark bursts| S[Spark renderer]
        Sim -->|entity frames| Host[Presentation host]
        Host --> Instances[Ship/laser instances]
    end
    subgraph GPU["GPU â€” active effects"]
        E --> Explosions[Explosions]
        S --> Particles[Particles]
    end
```

| Native system | Clock |
| --- | --- |
| Explosions | Completed simulation ticks, including renderer aging/expiry. |
| HUD | Fixed cadence over visual time. |
| Sparks | Visual time, shared with renderer. |
| Observer camera | Observer-routed input time. |

Visual time freezes while paused unless the frame contains completed ticks.

## Level lifecycle

```mermaid
flowchart TD
    Build[Construct ActiveLevel] --> Ready[Await world/initialization]
    Ready --> Run[Present/advance]
    Ready -->|tick-zero completion| Final[Deliver final frame before releasing storage]
    Run -->|completion| Final
    Final --> Result[Consume pending result]
    Ready -->|cancel/replace/quit| Close[Close]
    Run -->|return/replace/quit| Close
    Final -->|return/replace/quit| Close
    Close -->|pending result| Result
    Close -->|unfinished| Stop["Stop: WorldEnd<br/>Benchmark duration: DurationReached"]
    Stop --> Finish[Record result/finish presentation]
    Result --> Finish
    Finish --> Release[Destroy ActiveLevel/rewind arena]
    Release --> Next[Return/replace/shutdown]
```

[Application failure handling](native/player/README.md#failure-handling).

[Host API](native/player/include/ioj/host/game_host_api.h)

## Memory Hierarchy

```mermaid
flowchart TD
    M[mimalloc] --> A["Application's 1 GiB arena<br/>Rewound after Unreal returns and the level is destroyed"]
    A --> G["GameMemory<br/>Tracks backing allocations and overflow"]
    G --> L["level_memory()"]
    G --> T["tick_memory()"]
    G --> P["phase_memory()"]
    L --> E[Entity tables, collision grid and frame events]
    T --> I[Fire and removal indices shared across phases]
    P --> S[Static-grid build and spatial query scratch]
```

## Settings and configuration

```mermaid
flowchart TD
    A[application.scm] --> App[Application]
    App -->|start-levels-paused| Run[Running level]

    Controls[default-controls.scm] --> Defaults
    Defaults[user-defaults.scm] -->|factory values| Personal[preferences.scm]
    Personal -->|personal overrides applied| Player[PlayerSettings]
    Player --> Devices[Input, display and audio]

    Sources["simulation.scm<br/>presentation.scm<br/>entity-definitions.scm<br/>entity-geometry.scm"] --> Shared[level-defaults.scm]
    Shared --> Local[Authored level script]
    Scene["Editor placements and viewpoint<br/>editor-config.scm"] --> Local
    Local -->|compose complete records in Scheme| Level[Native level definition]
    Level --> Sim[Simulation setup]
    Level --> View[Presentation setup]
    Sim --> Run
    View --> Run
```

[Settings guide](LevelScripts/README.md#settings)

## Level loading

```mermaid
flowchart TD
    S[Scheme level or campaign] -->|evaluate imports| R[sandbox-s7]
    R -->|owned AST| A[native-level-authoring]
    A -->|decode records| V[native-levels validation]
    V --> N[Native simulation]
    V --> U[Unreal level loader]
```

[Level authoring guide](LevelScripts/README.md)

## Profiles and saves

[Profile ownership, storage and score history](native/profiles/README.md)

## Fixed tick

```mermaid
flowchart TD
    Zero["Tick zero<br/>Build the initial grid and publish the first frame"] --> B[BetweenTicks]
    B -->|running and a tick is due| P["Preparation<br/>Commit spawns, publish lookups and bind motion views"]
    P --> T["Thinking<br/>Choose actions using the last published grid"]
    T --> A["Action<br/>Trace projectiles, resolve blasts, move, then rebuild for overlaps"]
    A --> R["Resolution<br/>Apply damage and evaluate level logic"]
    R --> C["ResolutionCommit<br/>Remove dead entities and compact rows"]
    C -->|row handles expire| B
    B -->|terminal result| Stop[Stopped]
```

| Reference | Validity |
| --- | --- |
| Entity ID | One incarnation for the level lifetime, including after death. |
| Row handle | Expires at resolution commit; swap removal can move survivors. |
| Borrowed column view | Expires on structural mutation. |

* Tick zero may complete the level.
* Dispatch tick-end events before adding time (even paused) and after each tick.
* Observe queued pause for one advance before resume.
* First terminal event fixes the result at the completed tick.
* One presentation frame may follow multiple fixed ticks.

## Missiles and mines

```mermaid
flowchart TD
    Launcher[Launching entity] -->|cooldown ready| Request[Queue missile launch]
    Request -->|next tick| Spawn[Spawn missile]
    Spawn --> Trace[Trace against the published grid]
    Trace -->|no hit| Move[Advance missile]
    Move -->|range remaining, next tick| Trace
    Move -->|range exhausted| Remove[Schedule missile removal]
    Trace -->|impact| Remove
    Trace -->|impact| Queue[Queue explosion]
    Queue -->|after traces, before movement| Blast[Resolve against intersecting entity boxes]
    Blast --> Damage[Damage queue]
    Blast --> Visual[Present on the damage tick]
    Overlap[Entity overlaps] --> Damage
    Laser[Laser impacts] --> Damage
    Damage --> Resolve[Resolve damage]
    Resolve -->|mine triggered once| Mine[Schedule mine removal]
    Mine -->|blast due next tick| Queue
    Mine --> Commit[ResolutionCommit]
    Remove --> Commit
```

[Level timing](LevelScripts/docs/logic.md)
