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
    subgraph Native["Native — ActiveLevel"]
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
    subgraph GPU["GPU — active effects"]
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

## Linked simulation tables

[The LispB schema](lispb/schema/batch_game.lispb) fixes membership by entity kind at compile time. Each kind has a lookup table indexed by its own stable ID slots. Each entry addresses only the tables that kind uses.

```mermaid
flowchart LR
    F[Fighter lookup] --> M["Motion<br/>location, velocity"]
    R[Missile lookup] --> M
    F --> T["Turning orientations<br/>current, desired, interpolation fraction"]
    C[Capital ship lookup] --> S[Static locations]
    U[Turret lookup] --> S
    N[Mine lookup] --> S
    C --> Q[Fixed orientations]
    U --> Q
    R --> Q
    F --> I[Permanent teams by ID]
    C --> I
    U --> I
    F --> H[Live health by kind]
    C --> H
    U --> H
    T --> Turn[Parallel quaternion SLERP]
    M --> Move[Integrate positions]
```

* Dense tables pack live rows across kinds. Each table keeps its own reverse IDs so swap removal can repair the moved row's lookup independently.
* Team and health each use one allocation divided into blocks by kind. Retirement compacts health within its block. Team slots remain addressable by ID for combat accounting after death.
* Thinking chooses desired orientations. A shared loop turns the current orientations. Fixed orientations have no interpolation state.
* Bulk queries group IDs into ordered runs by kind and gather into caller order. Type-specific systems keep their behaviour data and reverse IDs. The player supplies its own transform, health and team. Lasers have no entity ID.

## Fixed tick

```mermaid
flowchart TD
    Zero["Tick zero<br/>Build the initial grid and publish the first frame"] --> B[BetweenTicks]
    B -->|running and a tick is due| P["Preparation<br/>Commit spawns and link new rows"]
    P --> T["Thinking<br/>Choose actions using the last published grid"]
    T --> A["Action<br/>Trace lasers, resolve pending blasts, move, then rebuild for overlaps"]
    A --> R["Resolution<br/>Apply damage and evaluate level logic"]
    R --> C["ResolutionCommit<br/>Remove dead entities and compact rows"]
    C -->|row handles expire| B
    B -->|terminal result| Stop[Stopped]
```

| Reference | Validity |
| --- | --- |
| Entity ID | One incarnation for the level lifetime, including after death. |
| Typed row | Valid until the table compacts. Swap removal can move survivors. |
| Borrowed column view | Expires on structural mutation. |

* Tick zero may complete the level.
* Dispatch tick-end events before adding time (even paused) and after each tick.
* Observe queued pause for one advance before resume.
* First terminal event fixes the result at the completed tick.
* One presentation frame may follow multiple fixed ticks.

## Missiles and mines

```mermaid
flowchart TD
    Launcher[Launch request] -->|next tick| Move[Integrate straight-line missile motion]
    Move --> Overlap[Check final overlaps for every mover]
    Overlap --> Contact[Apply ordinary contact damage to both participants]
    Contact --> Queue[Damage queue]
    Laser[Laser hit] --> Queue
    Expiry[120 seconds in simulation ticks] --> Queue
    Queue --> Death[First lethal event per entity wins in queue order]
    Death -->|missile impact or mine triggered| Pending[Queue blast with instigator]
    Death -->|missile shot down or expired, capital destroyed| Effect[Visual effect only]
    Death --> Commit[Remove at resolution commit]
    Pending -->|next tick| Blast[Resolve against intersecting entity boxes]
    Blast --> Queue
    Blast --> Effect
```

Missiles and mines have neither health nor team membership. Positive damage kills them. Missiles have no target and ignore launch contact with their source until separated. A missile can pass through an object between successive overlap checks.


[Level timing](LevelScripts/docs/logic.md)
