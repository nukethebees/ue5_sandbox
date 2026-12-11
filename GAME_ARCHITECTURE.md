# Game architecture

## Runtime

```mermaid
flowchart TD
    subgraph Native
        A["Application<br/>Owns the NativeEndpoint outbox"] -->|owns and advances| S[LevelSim]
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
    A -->|during the native turn| D[Development diagnostics window]
```

## Native and Unreal message queues

**Hard invariant**

> Native and Unreal execute in strictly alternating, non-reentrant turns. Cross-boundary messages are consumed in order during the receiving endpoint's turn. Each endpoint exclusively owns its outgoing storage and clears it at the beginning of its turn.
> In both directions the boundary exposes only read-only views of sender-owned storage, including nested strings and collections, valid through the receiving turn.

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

Native consumes Unreal replies, handles input, and dispatches queued work before preparing the next frame. Work appended during dispatch runs in the same batch. Frame and initialization descriptors borrow active level storage through the presentation call. Receivers copy any data they retain.

Normal completion keeps the level alive until Unreal has received its final frame. A return, replacement launch, or shutdown consumes any pending terminal result before releasing that level. An unfinished run closes with `WorldEnd`.

Application owns failure details. Interactive level launch or world-readiness failures recover to the main menu. Direct-launch construction errors and readiness probes return failures to the caller. A failed menu recovery terminates the run. Cleanup retains the first failure and reports further failures in order.

[Host API](native/player/include/ioj/host/game_host_api.h)

## Memory Hierarchy

```mermaid
flowchart TD
    M[mimalloc] --> A["Active level's arena<br/>Sized by :initial-game-arena-mib (default 1 GiB)<br/>Released when the level closes"]
    A --> G["GameMemory<br/>Tracks backing allocations and overflow"]
    G --> L["level_memory()"]
    G --> T["tick_memory()"]
    G --> P["phase_memory()"]
    L --> E[Entity tables, collision grid and frame events]
    T --> I[Fire and removal indices shared across phases]
    P --> S[Static-grid build and spatial query scratch]
```

Tick and phase scratch keep their backing blocks until the level closes. Both rewind at the end of each tick. Phase scratch also rewinds when a phase scope ends after its jobs have joined. Each growth block has the initial pool capacity or the size of the triggering request, whichever is larger.

## Settings and configuration

```mermaid
flowchart TD
    A[application.scm] --> App[Application]
    App -->|start-levels-paused| Launch[Level launch options]
    Launch --> Run[Running level]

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
    Level --> Preview[Editor proxy previews]
    Sim --> Run
    View --> Run
```

Gameplay and editor previews use the resolved level's presentation settings, including a shared faction palette. Unreal owns mesh, material and class references. The entity geometry export supplies mesh-derived bounds, sockets and attachment layouts.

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

## Save-game structure

```mermaid
flowchart TD
    Dir[Save directory] --> Sel["selection.bsave<br/>Version and active_profile_id"]
    Dir --> Profiles["Profile files<br/>One .bsave per profile ID"]
    Sel -.->|active_profile_id selects the matching filename| Profiles
    Profiles --> Version[Schema version]
    Profiles --> Metadata["Profile metadata<br/>ID, display name, creation time"]
    Profiles --> History[Score history]
    History -->|one record per saved result| Score["Level name, date and team<br/>Outcome, end reason, kills and elapsed time"]
```

[Profiles and saves](native/profiles/README.md)

## Fixed tick

```mermaid
flowchart TD
    Zero["Tick zero<br/>Commit initial spawns and publish the first frame"] --> B[BetweenTicks]
    B -->|running and a tick is due| P["Preparation<br/>Commit spawns and publish the lookup tables"]
    P --> T["Thinking<br/>Read the snapshot and choose actions"]
    T --> A["Action<br/>Fire, move, rebuild the spatial index and detect overlaps"]
    A --> R["Resolution<br/>Apply damage and evaluate level logic"]
    R --> C["ResolutionCommit<br/>Remove dead entities and compact rows"]
    C -->|row handles expire| B
    B -->|terminal result| Stop[Stopped]
```

An issued entity ID identifies one incarnation for the lifetime of the level, including after death. Current row handles expire at resolution commit, where swap removal can move survivors. Borrowed column views expire on structural mutation.

All entities have a location. Moving ships share live-row velocity and quaternion orientation columns. Each entity system writes its heading directly during Action. A shared pass then integrates translations before overlap detection, which checks every live fighter each tick. Projectile sweeps handle the partial tick up to an impact or fuse. Mines and asteroids have stable IDs and no team.

Energy beams have stable IDs and persist between ticks. Their owners queue starts, endpoint edits and stops. Turrets evaluate weapon contact in Action, power cables check for crossings after movement on their assigned ticks, and repair craft publish successful repairs in Resolution. Presentation reads one beam table with the resolved endpoints.

Player and platform missiles spawn as entities during Preparation. The player tracks the ID of their last launch and requests remote detonation by ID. Ordnance owns missile hit processing. A powered missile platform accepts one TaskManager order per launch. Resolution reports intercepted missiles to ordnance for detonation.

The collision index has separate static and dynamic chunk directories. Each directory maps a logical chunk coordinate to a reusable pool slot. Dynamic rebuilds clear active entries. Queries only read storage. The tactical influence grid has its own bounds and resolution.

The dynamic collision grid is built at level initialisation and once per tick after movement. Early queries use the last published bounds, keyed by stable entity ID. New spawns become spatially discoverable at the next publication, at most one tick later. Overlap detection reads the freshly rebuilt grid.

Level-authored relationships determine intentional aggression. Generators energise connected same-team relays. Their active supply links power nearby turrets and economic buildings. Economy matches haulers to a friendly powered receiver and either a friendly powered producer or an unowned resource deposit. At a deposit, each hauler mines independently until its hold is full. Economy tracks cargo aboard each hauler and credits the quantity unloaded at the receiver. TaskManager reads shipment state to value escorts and interceptions. Physical hazards can damage any faction.

On its allocation tick, TaskManager measures living entities into its own tactical grid, smooths the fields, values tasks and allocates squads. Scripted objectives take first call on squads. Economic defence uses projected income from working routes and powered factories, their power dependencies and local threat. Capital cohesion and spare-squad defence consume the completed influence fields. The native player's diagnostics window reads the latest allocation's X-fastest float planes directly from TaskManager.

TaskManager maintains directional aggression scores from attributed hull damage and kills. Scores decay in simulation time and bias ordinary target choices for free squads and ready missile platforms. Existing squad commitments, objective precedence and force budgets are independent of this bias.

Ordinary fighter attacks share a force budget per hostile region. Squads retain live targets on their front, fill nearby demand first, and can reinforce other fronts according to unmet demand, target value and distance. Scripted and shipment targets retain individual force budgets. Each team plans against the same snapshot before TaskManager publishes orders.

Ordinary attack valuation credits individual power nodes for the income and weapons they supply. After target selection, travelling fighter squads can take one waypoint around recent hostile kills of their own team. TaskManager tracks losses at the victim's position and decays them in simulation time. Fighters hold a defence cell until reassigned and advance from a transit cell to their attack order on entry.

Tick-zero initialization can complete the level. Each advance dispatches tick-end events before adding simulation time, including while paused, and after each completed tick. A queued pause remains observable for one advance before a following resume. The first terminal event fixes the result at the current completed tick.

Native can advance several fixed ticks before Unreal receives the next presentation frame. [Level timing](LevelScripts/docs/logic.md)
