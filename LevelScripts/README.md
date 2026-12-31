# Author a level

Copy [DevThreeSecondFailure](DevThreeSecondFailure/DevThreeSecondFailure.scm) to `LevelName/LevelName.scm`. Choose a unique `:id`, export `level-definition` and register the path in [catalog.scm](catalog.scm). To join a [campaign](Campaigns/), add the ID to its level list. Imports resolve from `LevelScripts/` and expose only declared exports. Supply `:settings` from [level-defaults.scm](Settings/level-defaults.scm) or a modified copy.

```scheme
(import "Libraries/constructors.scm" level entity)
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)
(define level-definition
  (level :id 'example :title "Example" :settings game-settings :player 'pilot
    :entities (list (entity :id 'pilot :archetype 'player-fighter :team 'blue :position #(0 0 0)))))
```

[big_battle](big_battle/big_battle.scm) imports `scene` from [editor-config.scm](big_battle/editor-config.scm). These are ordinary Scheme modules. Import a value under a local name with `(original local)`. Imported data is independent and procedures retain their module environment.

Use centimetres and seconds. After `(import "Libraries/units.scm" q m/s)`, `(q 100 m/s)` evaluates to 10,000. Use vectors for coordinates, directions and rotations, such as `#(1 2 3)` or `(vector x y z)`. Use lists for entities and camera target IDs.

The [public constructors](Libraries/constructors.scm) accept keywords once in any order. Only these calls have defaults.

| Call | Required keywords | Defaults |
| --- | --- | --- |
| `catalog` | None | Empty levels and campaigns |
| `entity` | `:archetype`, `:team`, `:position` | Zero rotation and spawn time, absent ID and overrides |
| `level` | `:id`, `:title`, `:settings` | Empty description, collections and fresh logic, absent par time, player and camera |
| `minefield` | `:position`, `:shape`, `:count` | Zero half-extents and radius |
| `video-settings` | All except `:resolution` | Absent resolution |

Strict constructors require all arguments. [LispB schemas](../lispb/schema/) requesting `constructors` generate Scheme constructors and native readers. A `readers` request generates only readers. Constructor tags use unique LispB type names. The public module registers logic tags and native readers check complete records.

Import helpers from [records.scm](Libraries/records.scm). To override damage independently, use `(copy-with scene (:settings (:fighters (:laser (:damage 20)))))`. Use `(deep-copy scene)` without overrides. `(record-ref config :fighters :laser :damage)` reads the stored value and `(record-set! config :fighters :laser :damage 40)` mutates it. Setters and constructors copy replacements.

Carrier launches share `:max-live-auto-spawned-fighters` across teams, including future spawns. Explicit fighter entities bypass the cap. Minefields distribute stationary mines evenly inside a sphere or world-axis-aligned box. Each collision box must fit. The game caps excess counts with a warning.

```scheme
:mines (list (mine-placement :position #(10000 0 0)))
:minefields (list (minefield :position #(50000 0 0) :shape 'sphere :radius 20000 :count 100)
                  (minefield :position #(100000 0 0) :shape 'box :half-extents #(20000 10000 5000) :count 50))
```

Run a saved level headlessly with `./out/build/win-x64-clangcl-release-unity/ioj/app/ioj.exe --display-mode headless benchmark --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 10`.

[Level logic](docs/logic.md) · [Loading pipeline](../GAME_ARCHITECTURE.md#level-loading) · [Play and observe](../ioj/app/README.md)

## Settings

See the [settings reference](Settings/REFERENCE.md). Import `colour` from `Libraries/records.scm` for sRGB values such as `(colour "#FF00FF")`. An optional final byte sets alpha.

- Set process flags and observer settings in [application.scm](Settings/application.scm).
- Tune gameplay and flight in [simulation.scm](Settings/simulation.scm) and visuals in [presentation.scm](Settings/presentation.scm).
- Set shared capital ship and turret properties in [entity-definitions.scm](Settings/entity-definitions.scm). An empty `:launch-point-pattern` selects the six-fighter column. A nonempty pattern requires explicit `:fighter-launch-points` in [entity-geometry.scm](Settings/entity-geometry.scm).
- When assets change, update mesh bounds, fighter launch points, fighter fire-point distance and player attachment transforms directly in [entity-geometry.scm](Settings/entity-geometry.scm). Runtime validation cannot detect mismatches with the corresponding models.
- Set factory preferences in [user-defaults.scm](Settings/user-defaults.scm) and bindings in [default-controls.scm](Settings/default-controls.scm). **Options → Apply** saves personal overrides to `%LOCALAPPDATA%/IsleOfJebbers/Config/preferences.scm` or `<user-dir>/Config/preferences.scm` with `--user-dir`. Reset a category and apply to restore defaults.

```scheme
(export preferences)
(import "Libraries/records.scm" copy-with)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences (copy-with defaults
  (:controls (:mouse-turn-sensitivity 2) (:bindings (:Flight.Accelerate.KeyboardMouse 'Up)))))
```
