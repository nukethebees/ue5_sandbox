# SpaceGame runtime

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

Application owns the main loop. The native player constructs the simulation from the authored level and keeps only the resolved presentation inputs across world travel. When the world is ready, Unreal initializes its actors from those inputs and the first frame. The player then handles an initial terminal result or starts the simulation according to the requested mode. Frame columns are borrowed for each synchronous presentation call. On unload, the player publishes results, destroys the simulation, and rewinds its reusable arena.

Carriers launch fighters in a vertical column above their collision bounds. Preview the column on the capital proxy.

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

Reply spans are valid until the next exchange, engine tick, or release. If a handler publishes more work, `Application::consume_replies` continues from its cursor in the refreshed view. [Message types](../../native/player/include/ioj/host/messages.h) · [Host API](../../native/player/include/ioj/host/game_host_api.h)

[Author a level](../../LevelScripts/README.md) · [Simulation phases](../../native/simulation/ARCHITECTURE.md) · [Property categories](Categories.md)
