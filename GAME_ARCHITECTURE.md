# Game architecture

## Runtime

```mermaid
flowchart TD
    SDL[SDL3 window and input] --> A[Application]
    CLI[Command line] --> A
    A --> Menu[Menu and preferences] --> UI[Dear ImGui]
    UI -->|navigation and quit| Queue[ApplicationQueue] --> A
    A --> Audio[miniaudio]
    A --> Profile[ProfileManager]
    A --> Level[ActiveLevel]
    Level --> Sim[LevelSim]
    Level --> Camera[Player or observer camera]
    Sim -->|live player| HUD[Crosshair and health] --> UI
    Sim -->|live dense columns| R[Renderer]
    Camera --> HUD & R
    R --> Instances[Per-frame transforms and colours]
    R --> Cube[Persistent opaque cube BLAS]
    Cube --> TLAS[Per-frame TLAS]
    Instances -->|transforms| TLAS
    Instances -->|colours| Trace[DXR 1.1 inline ray queries]
    TLAS --> Trace
    Trace --> Image[RGBA8 texture] -->|CopyResource| Swap[DXGI swapchain]
    UI -->|draw data| R
    R --> Overlay[ImGui DX12 backend] --> Swap
```

## Frame ownership

```mermaid
sequenceDiagram
    participant A as Application
    participant L as ActiveLevel
    participant S as LevelSim
    participant R as Renderer
    participant G as D3D12 direct queue
    participant D as DXGI
    R->>G: Build the shared cube BLAS and wait for completion
    loop Each frame
        A->>A: Poll SDL and dispatch pending menu commands
        A->>L: Route player or observer input
        L->>S: Advance fixed ticks
        L->>L: Update camera
        A->>A: Prepare ImGui menu, HUD and timing overlay
        A->>R: Borrow live columns, camera and draw data
        alt Minimized
            R-->>A: Delay and skip
        else Visible
            R->>R: Alternate two contexts by submission order
            R->>G: Wait for this context's fence value
            R->>D: Wait for frame availability (maximum latency 2)
            R->>R: Read this context's timestamps with original submission, instance count and UI state
            Note over R: Each context owns its allocator, list, uploads, scratch, TLAS and query range
            R->>R: Extract instances and colours
            D-->>R: Current back buffer from three swapchain buffers
            alt Populated
                R->>R: Upload and record TLAS build, trace to shared output and copy to back buffer
            else Empty
                R->>R: Record background clear
            end
            R->>G: Execute timed scene and ImGui commands and resolve timestamps
            R->>D: Present immediately
            R->>G: Signal this submission's fence value
            R-->>A: Submitted or failed
            opt Submitted
                A->>A: Average submitted intervals and compatible GPU results separately every 250 ms
                Note over A: Exclude GPU results submitted before the last timing reset
            end
        end
    end
    R->>G: Drain outstanding work before releasing resources
```

The renderer owns GPU resources and acceleration structures. Simulation views expire before the next advance.
Only a submitted level frame satisfies `--exit-when-ready`.

## Level lifecycle

```mermaid
flowchart TD
    Launch[Load Scheme definition] --> Build[Construct ActiveLevel]
    Build -->|tick-zero result| Score
    Build -->|unfinished| Run[Advance and render]
    Run -->|running or paused| Run
    Run -->|terminal result| Score{Completed with a player?}
    Run -->|interrupted| Stop[Stop unfinished run as Quit] --> Score
    Score -->|yes| Save[Append score once] --> Release[Destroy ActiveLevel]
    Score -->|no| Release
    Release --> Next[Process pending commands or shut down]
```

[Application failure handling](ioj/app/README.md#failure-handling)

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

    M["std::pmr::new_delete_resource()"] --> G[Persistent simulation containers]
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
    A[application.scm] --> App[Application]
    App -->|start-levels-paused| Run[Running level]

    Controls[default-controls.scm] --> Defaults
    Defaults[user-defaults.scm] -->|factory values| Personal[preferences.scm]
    Personal -->|personal overrides applied| Player[PlayerSettings]
    Player --> Devices[Input bindings]
    Player --> Volume[Stored volume settings]

    Sources["simulation.scm<br/>entity-definitions.scm<br/>entity-geometry.scm"] --> Shared[level-defaults.scm]
    Shared --> Local[Authored level script]
    Scene["Imported placements and viewpoint<br/>editor-config.scm"] --> Local
    Local -->|compose complete records in Scheme| Level[Native level definition]
    Level --> Sim[Simulation setup]
    Level --> View[Initial camera]
    Sim --> Run
    View --> Run
```

[Settings guide](LevelScripts/README.md#settings)

## Level loading

```mermaid
flowchart TD
    S[Scheme level or campaign] -->|evaluate imports| R[S7 interpreter]
    R -->|owned AST| A[Level authoring]
    A -->|decode records| V[Level validation]
    V --> N[Native simulation]
    V --> C[Observer camera initialization]
```

[Level authoring guide](LevelScripts/README.md)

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
  The chase camera follows the root. After death it keeps the last valid pose and the HUD disappears.
  Observer mode never draws the player HUD.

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
    Zero["Tick zero<br/>Build the initial grid"] --> B[BetweenTicks]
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
* Health changes accumulate within a fixed tick.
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
    Health -->|result at or below zero| Death[Record death immediately in the ledger]
    Resolve -->|no health and negative delta| Death
    Death -->|missile or mine destroyed| Pending[Queue blast]
    Resolve -->|after all changes| Reset[HealthManager clears pending changes]
    Reset --> Conditions[Evaluate conditions before retirement]
    Death --> Removals[Per-type removals]
    Removals --> Commit
    Conditions --> Commit[Retire dead entities in ResolutionCommit]
    Pending -->|next tick| Blast[Resolve against intersecting entity boxes]
    Blast --> Manager
```

When multiple hits kill an entity in the same tick, which hit receives kill credit is unspecified. Mines grant no kill credit. Every missile death, including expiry, queues a blast attributed to its launcher.

Missiles and mines have neither health nor team membership. Missiles have no target. A missile can pass through an object between successive overlap checks.


[Level timing](LevelScripts/docs/logic.md)
