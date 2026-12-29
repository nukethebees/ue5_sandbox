# Game architecture

## Runtime

```mermaid
flowchart TD
    subgraph IOJ
        A[Application] -->|owns| I[IojToUnrealMessages]
        A -->|owns| L[ActiveLevel]
        A -->|owns and advances during the editor loop| Editor[LevelEditor]
        L -->|owns| S[LevelSim]
        L -->|owns| V[LevelPresentationSystems]
        S -->|state and events| V
        V -->|presentation data| A
        S -->|frame data| A
        A -->|owns| P["ProfileManager<br/>Active profile and scores"]
        A -->|owns and supplies mouse input| UI[Dear ImGui menu UI]
        Menu[IOJ menu navigation and settings] -->|screen and selected page| UI
        A -->|owns and calls named producers| Commands[ApplicationCommandManager]
        UI -->|navigate or quit| Commands
        A -->|dispatch in child or between children| Commands
        Commands -->|navigation and prompt closure| Menu
        Commands -->|Continue, Leave, Launch or error| A
        UI -->|borrowed ImDrawData* and button presses| A
        A -->|owns and plays button beep at applied volume| Audio["Audio<br/>miniaudio"]
    end
    subgraph Unreal
        Map["/SpaceGame/Levels/GameRuntime"] --> Mode[ASpaceShipGameMode]
        Mode -->|StartPlay spawns| Actor[ALevelPresentationActor]
        Config[DA_GameRuntimeLevelConfig] --> Actor
        Actor -->|register after BeginPlay with config and controller| U[UnrealToIojMessages]
        U -->|InitializeLevel, Frame, Finish| Actor
        U -->|OpenLevel| Map
        Canvas[SpaceGameViewportClient] -->|indexed RHI draws| GPU[GPU menu rendering]
    end
    SDL[SDL input] --> A
    A --> Menu
    I -->|IojToUnrealMessagesView| U
    U -->|UnrealToIojMessagesView| A
    I -->|ImDrawData* borrowed for one tick| Canvas
```

## IOJ and Unreal message queues

> **Invariant** Each synchronous host call runs without reentrancy. IojToUnrealMessages and UnrealToIojMessages each own their message arrays directly and expose a read-only view in send order. IOJ consumes replies before the next call. Reply text borrows Unreal's character column.

```mermaid
sequenceDiagram
    participant I as IOJ / IojToUnrealMessages
    participant U as UnrealToIojMessages
    loop Start, Tick or Shutdown
        I->>U: Pass ordered command view
        U->>U: Clear Unreal outbox on entry
        U->>U: Dispatch commands, run engine operation, report status
        U-->>I: Return ordered reply view
        I->>I: Clear IOJ outbox immediately on return
        I->>I: Check status and consume replies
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
        Sim -->|entity frames| U[UnrealToIojMessages]
        P -->|camera, HUD, effects| U
        U --> Actor[ALevelPresentationActor]
        Actor -->|simulation only| Ready[Acknowledge without visuals]
        Actor -->|visual level| Sky[GPU starfield]
        Actor -->|when present| Player[Player ship]
        Actor -->|observer or playerless| C[Camera actor]
        Actor -->|visual level| Host[LevelPresentationHost]
        Host --> Hex[Soft-target mesh instances]
        Host --> Bars[Health bar shader] --> Canvas[Viewport canvas]
        Host --> Instances[Entity instances]
        Host --> R[SandboxISMC fighter and laser rendering]
        Host --> E[Explosion renderer]
        Host --> S[Spark renderer]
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

### Viewport drawing

```mermaid
flowchart LR
    Draw[SpaceGameViewportClient.Draw] --> Base[Super.Draw]
    Base --> Match{UnrealToIojMessages has a level<br/>in this viewport world?}
    Match -->|yes| Overlay[Presentation actor draws entity overlay]
    Match -->|no| Menu
    Overlay --> Menu[Draw native menu if submitted]
```

## Level lifecycle

```mermaid
flowchart TD
    Launch[Start game] --> World[LevelWorldReady]
    World -->|menu selection or direct launch| Build[Construct ActiveLevel]
    Build -->|tick-zero result| Keep[Level session keeps first LevelResult]
    Build -->|unfinished| Duration{Duration supplied?}
    Duration -->|yes| Queue[Schedule finish timer] --> Ready[Await world and initialization]
    Duration -->|no| Ready
    Ready --> Run[Advance and present]
    Run --> Dispatch[Dispatch authored events and scheduled timers]
    Dispatch -->|Finished or Won| Keep
    Dispatch -->|active| Run
    Keep --> Final[Present final frame once initialized]
    Final --> Input[Process replies and input] --> Close[Close level]
    Keep -->|failure| Close
    Ready -->|cancel or failure| Close
    Run -->|interruption| Close
    Close -->|unfinished| Stop[Quit]
    Close -->|already stopped| Score{Normal run with player<br/>and Finished or Won?}
    Stop --> Score
    Score -->|yes| Save[Append score once] --> Release[Finish presentation and destroy ActiveLevel]
    Score -->|no| Release
    Release --> Next[Process pending commands or shut down]
    Next -->|another level| Build
```

### World reuse and travel

```mermaid
sequenceDiagram
    participant App as Application
    participant UE as UnrealToIojMessages
    participant World as Level presentation actor
    App->>UE: Finish
    UE->>World: Release level visuals, keep registration
    App->>UE: OpenLevel for next session
    UE->>UE: Reload GameRuntime
    World->>UE: EndPlay unregisters matching actor
    UE-->>App: LevelWorldReleased
    World->>UE: New actor registers
    UE-->>App: LevelWorldReady
    App->>UE: InitializeLevel
```

[Application failure handling](ioj/app/README.md#failure-handling).

[Host API](ioj/app/include/ioj/host/game_host_api.h)

## Memory Hierarchy

```mermaid
flowchart TD
    L[LevelSim] -->|owns| T[Tick ScratchMemory]
    L -->|owns| P[Phase ScratchMemory]
    T --> TC["Coordinator ChunkResource<br/>Fire IDs and removal lists"]
    T --> TW["Worker ChunkResources<br/>One per arena slot"]
    P --> PC["Coordinator ChunkResource<br/>Queries, navigation, traces and overlap counts"]
    P --> PW["Worker ChunkResources<br/>One per arena slot"]
    TC & TW -->|acquire pages| TP[Tick PageAllocator]
    PC & PW -->|acquire pages| PP[Phase PageAllocator]
    TP --> TV[Tick VirtualRegion]
    PP --> PV[Phase VirtualRegion]

    M["std::pmr::new_delete_resource()"] --> G[Persistent simulation and presentation containers]
    V[Independent virtual reservations] --> C[Virtual arrays and generated SoA tables]
```

* Serial work uses the coordinator. Parallel queries write disjoint slices of preallocated buffers
  or use stack storage. A callback needing worker scratch selects its current oneTBB slot inside
  the callback, in the arena used to size the workers.
* Reset phase scratch after each of Thinking, Action, Resolution and ResolutionCommit. Tick scratch
  survives all four phases and resets after tick completion, before event dispatch.
* Once jobs have joined and all dependent containers and views are finished, reset every child
  of that owner, then rewind its page allocator. Committed pages remain available for reuse.

## Settings and configuration

```mermaid
flowchart TD
    Scripts[Project LevelScripts] --> A[application.scm] --> App[Application]
    App -->|start-levels-paused| Run[Running level]

    Scripts --> Defaults
    Controls[default-controls.scm] --> Defaults
    Defaults[user-defaults.scm] -->|factory values| Personal[preferences.scm]
    Location["--user-dir or local application data"] --> Personal
    Personal -->|personal overrides applied| Player[PlayerSettings]
    Player --> Devices[Input and display]
    Player --> Volume[Stored volume settings]

    Sources["simulation.scm<br/>presentation.scm<br/>entity-definitions.scm<br/>entity-geometry.scm"] --> Shared[level-defaults.scm]
    Shared --> Local[Authored level script]
    Scene["Optional Scheme imports<br/>including editor-config.scm"] --> Local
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
    Catalog["catalog.scm"] --> S[Scheme level]
    Direct[play or observe] --> S
    S -->|evaluate imports| R[S7 interpreter]
    R -->|level-definition| A[Native readers and validation]
    A --> Definition[LevelDefinition]
    Definition --> N[ActiveLevel]
    N -->|InitializeLevel with setup and initial frame| U[UnrealToIojMessages]
    U -->|LevelInitialized or error| App[Application]
```

[Level authoring guide](LevelScripts/README.md)

## Entity geometry export

```mermaid
flowchart LR
    Tools[Tools → Export Entity Geometry] --> Export[SandboxEditor exporter]
    Console[Sandbox.ExportEntityGeometry] --> Export
    Config[DA_GameRuntimeLevelConfig] --> Assets[Entity meshes and player Blueprint]
    Assets -->|collision bounds and attachments| Export
    Definitions[entity-definitions.scm] -->|launch socket pattern| Export
    Export --> Validate[Native validation and serialization]
    Validate -->|write only on change| File[Settings/entity-geometry.scm]
    File --> Levels[level-defaults.scm]
```

## Profiles and saves

[Profile ownership, storage and score history](ioj/profiles/README.md)

## Simulation property tables

[Entity type groups](lispb/schema/ioj-entity-type.lispb) define membership at compile time.
[Table schemas](lispb/schema/batch-game.lispb) define spatial columns.
[HealthTable](ioj/simulation/include/ioj/sim/entities/health_table.h) and
[TeamTable](ioj/simulation/include/ioj/sim/entities/team_table.h) each own an independent
`VirtualArray` per participating type.

```mermaid
flowchart LR
    ID[Entity ID] --> Access[EntityTables]
    Access --> Health[HealthTable]
    Access --> Team[TeamTable]
    Access -->|per type| Dense[Live rows]
    Dense --> IDs[EntityIdColumns]
    Dense --> Motion[MotionColumns]
    Dense --> Stationary[StationaryLocationsColumns]
    Dense --> Turning[TurningOrientationsColumns]
    Dense --> Fixed[FixedOrientationsColumns]
    Motion -->|Fighter and Missile component pointers| Move[Integrate positions]
    Turning -->|Fighter quaternion views and fractions| Turn[Parallel quaternion SLERP]
    Motion <-->|PlayerShip| Controller[Player controller in Action]
    Turning <-->|PlayerShip| Controller
```

* Bulk APIs dispatch once per populated entity type. Mixed requests share one grouping and caller
  permutation. Gathers preserve caller order.
  Already grouped inputs pass directly to the type handler. Linear passes borrow contiguous columns.
* Every health-bearing entity starts alive with positive health. Once the ledger issues IDs,
  `EntityTables` appends health and spatial rows together. After each spawn batch,
  `healths.size(type) == ledger.issued_counts()[type]` for each health-bearing type.
* The ledger appends teams in lifetime ID order. After each team-bearing spawn batch,
  `tables.teams().size(type) == ledger.issued_counts()[type]`.
* `EntityTables` owns an independent ID table and the applicable spatial tables for each type.
  Each table starts empty and grows independently on demand.
* Spawn batches admit the longest prefix that fits the type's remaining
  [lifetime ID budget](ioj/simulation/include/ioj/sim/entities/entity_identity_layout.h).
  Removing live rows never restores IDs. The player has one ID per level.
* Carrier launches respect cooldowns, wave sizes and each team's share of
  `:max-live-auto-spawned-fighters`.
* Append and swap removal keep the same dense row order across a type's ID and spatial tables.
  Subsystem-owned storage has separate mappings.
* Each spawning subsystem initialises every spatial field in its new rows before any system
  reads or moves those rows.
* The player controller integrates position, velocity and orientation once per tick.
  The bridge publishes `LevelFrame::player` from live columns only while the player is alive.
  When player updates stop, the pawn, camera and HUD retain their last player state.
  Other level presentation continues normally.

### Dense spatial lookups

```mermaid
flowchart TD
    ID["EntityId with type and lifetime index"] --> Slot["entity_identity_offsets[type] + id.index()"]
    Slot --> Lookup["ids_to_dense_row_indices_[slot]"]
    Lookup -->|absent| Missing["missing_row"]
    Lookup -->|present| Row["Dense row r within this type"]
    ID -->|type| Owners["Table owners for this type"]
    Row -->|use the same row r| Owners
    Owners --> Motion["MotionColumns<br/>PlayerShip, Fighter, Missile"]
    Owners --> Stationary["StationaryLocationsColumns<br/>Turret, CapitalShip, Mine"]
    Owners --> Turning["TurningOrientationsColumns<br/>PlayerShip, Fighter"]
    Owners --> Fixed["FixedOrientationsColumns<br/>Turret, CapitalShip, Missile"]
    Owners --> IDs["EntityIdColumns<br/>ids(type)[r] returns the EntityId"]
    Motion & Stationary --> XYZ["Physical x, y, z columns"]
    Turning & Fixed --> XYZW["Physical x, y, z, w columns"]
    XYZ -->|handwritten projections| Vectors["Vec3fView<br/>locations, velocities"]
    XYZW -->|handwritten projections| Quaternions["Quat4fView<br/>current, desired, orientations"]
```

Removal marks the retired ID's slot as `missing_row`. If the type's last row moves,
its ID's slot now points to the vacated row.

### Lifetime-ID lookups

```mermaid
flowchart TD
    ID["EntityId: kind + lifetime index"]
    ID -->|all kinds| History["ledger.history(kind)"]
    History -->|id.index()| Record["Life state, kills, death tick and location"]
    ID -->|health-bearing kinds| HealthArray["healths_.values(kind)"]
    HealthArray -->|id.index()| Health["Health for this lifetime ID"]
    ID -->|team-agent kinds| TeamArray["teams_.values(kind)"]
    TeamArray -->|id.index()| Team["Team retained after retirement"]

    ID --> ExecutorView["executors_.view(kind)<br/>select the kind's lifetime range"]
    ExecutorView -->|id.index()| Pending["pending_tasks[index]"]
    ExecutorView -->|id.index()| Instruction["current_instructions[index]"]
```

These slots are indexed directly by lifetime identity and do not move during spatial compaction.
Each type's history starts empty and grows independently. After each spawn batch,
`ledger.history(type).size() == ledger.issued_counts()[type]`.
History, health and team values remain available after retirement.

## Fixed tick

> **Invariant:** Within a simulation tick, events are logically concurrent and their processing order is unspecified.

```mermaid
flowchart TD
    Zero["Tick zero<br/>Build the initial grid and publish the first frame"] --> B[BetweenTicks]
    B -->|running and a tick is due| P["Preparation<br/>Commit spawns"]
    P --> T["Thinking<br/>Choose actions using the last published grid"]
    T --> A["Action<br/>Trace lasers, resolve pending blasts, move, check overlaps and expire missiles"]
    A --> R["Resolution<br/>Resolve signed health changes, then evaluate level logic"]
    R --> C["ResolutionCommit<br/>Retire entities and compact dense columns"]
    C --> B
    B -->|terminal result| Stop[Stopped]
```

| Reference | Validity |
| --- | --- |
| Entity ID | One incarnation for the level lifetime, including after death. |
| Borrowed column view | Expires on structural mutation. |

* Tick zero may complete the level.
* Dispatch tick-end events before adding time (even paused) and after each tick.
* Observe queued pause for one advance before resume.
* Health changes accumulate within a fixed tick. Frame events accumulate across the ticks of one outer
  advance, with cumulative event counts marking each tick boundary.
* Use integer simulation ticks for gameplay timers, cooldowns, delays and scheduling

## Missiles and mines

```mermaid
flowchart TD
    Launcher[Launch request] -->|next tick| Move[Integrate straight-line missile motion]
    Move --> Overlap[Check every indexed entity for overlaps each tick]
    Overlap --> Contact[One hit per distinct overlapping entity]
    Contact --> Manager[HealthManager]
    Laser[Laser hit] --> Manager
    Expiry[120 seconds in simulation ticks] --> Manager
    Manager --> Resolve[Consume signed changes in order for live entities]
    Resolve -->|has health| Health[Add delta to current health]
    Health -->|result at or below zero| Death[Record death immediately in the ledger and frame events]
    Resolve -->|no health and negative delta| Death
    Death -->|missile or mine destroyed| Pending[Queue blast]
    Death -->|capital destroyed| Effect[Visual effect only]
    Resolve -->|after all changes| Reset[HealthManager clears pending changes]
    Reset --> Conditions[Evaluate conditions before retirement]
    Death --> Removals[Per-type removals]
    Removals --> Commit
    Conditions --> Commit[Retire dead entities in ResolutionCommit]
    Pending -->|next tick| Blast[Resolve against intersecting entity boxes]
    Blast --> Manager
    Blast --> Effect
```

When multiple hits kill an entity in the same tick, which hit receives kill credit is unspecified. Mines grant no kill credit. Every missile death, including expiry, queues a blast attributed to its launcher.

Missiles and mines have neither health nor team membership. Missiles have no target. A missile can pass through an object between successive overlap checks.


[Level timing](LevelScripts/docs/logic.md)
