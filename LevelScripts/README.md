# Author a level

For a script-only level, copy [DevThreeSecondFailure](DevThreeSecondFailure/DevThreeSecondFailure.scm) into its own directory, give it a unique `:id`, and export `level-definition`. Register the script path in [the catalog](catalog.scm). To include the level in a [campaign](Campaigns/), add its ID to the campaign’s level list. Imports resolve from `LevelScripts/` and expose only declared exports.

Import units for physical quantities. The engine reads centimetres and seconds. For example, this speed evaluates to 10,000 centimetres per second.

```scheme
(import "Libraries/units.scm" q m/s)
(define cruise-speed (q 100 m/s))
```

Keep level logic in `LevelName/LevelName.scm` beside its `editor-config.scm`. Save the linked map or use **Export Scene** to write placements and viewpoint to that file.

Import constructors from `Libraries/constructors.scm`. Standalone levels must supply `:settings` using the shared settings or a modified copy.

```scheme
(import "Libraries/constructors.scm" level entity)
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)
(define level-definition
  (level :id 'example :title "Example" :settings game-settings :player 'pilot
    :entities (list (entity :id 'pilot :archetype 'player-fighter :team 'blue :position #(0 0 0)))))
```

Editor scenes import the same settings. New editable files re-export a private copy of the scene.

```scheme
(import "Example/editor-config.scm" (scene level-definition))
(export level-definition)
```

To override fighter laser damage, replace those two forms with the following.

```scheme
(import "Example/editor-config.scm" scene)
(import "Libraries/records.scm" copy-with)
(export level-definition)
(define level-definition
  (copy-with scene
    (:settings (:fighters (:laser (:damage 20))))))
```

The public [constructor module](Libraries/constructors.scm) supplies defaults for five calls. Other calls require every parameter. Supply each keyword once, in any order.

| Call | Required keywords | Defaults |
| --- | --- | --- |
| `catalog` | None | Empty levels and campaigns |
| `entity` | `:archetype`, `:team`, `:position` | Zero rotation and spawn time, absent ID and overrides |
| `level` | `:id`, `:title`, `:settings` | Empty description, collections and fresh logic, absent par time, player and camera |
| `minefield` | `:position`, `:shape`, `:count` | Zero half-extents and radius |
| `video-settings` | All except `:resolution` | Absent resolution |

Strict constructors require all arguments. Each [LispB schema](../lispb/schema/) that requests `constructors` generates its own Scheme module and native readers. A `readers` request generates native readers only. Each generated constructor and its tag use the LispB type name. Tags must be unique across all generated modules in the compilation.

The public module imports the generated constructors, defines the rest and registers the logic tags. The native reader checks the complete record, including values supplied by the public module.

`(copy-with value ...)` makes an independent deep copy. A replacement can be any ordinary expression. Import `record-ref` and `record-set!` from `Libraries/records.scm`. Use `(record-ref config :fighters :laser :damage)` to read a nested value and `(record-set! config :fighters :laser :damage 40)` to mutate it. Getters expose the stored value. Constructors and setters copy replacement data, and `(deep-copy value)` independently copies a value without overriding it.

Use Scheme vectors for coordinates, directions and rotations. A literal such as `#(1 2 3)` holds constants. Use `(vector x y z)` for computed components. Entity collections and camera target IDs use lists.

Place a **Fighter Proxy** to set its position, heading, and team. Export actors with **Details → Level Authoring → Export**. Carrier launches share `:max-live-auto-spawned-fighters` across authored teams, including teams with future spawns. Placed fighters bypass the cap.

Add individual mines and fields to a level with `:mines` and `:minefields`. Each field distributes stationary mines evenly inside a sphere or world-axis-aligned box. The full collision boxes must fit. The editor rejects excess counts and the game caps them with a warning.

```scheme
:mines (list (mine-placement :position #(10000 0 0)))
:minefields (list
  (minefield :position #(50000 0 0) :shape 'sphere :radius 20000 :count 100)
  (minefield :position #(100000 0 0) :shape 'box
             :half-extents #(20000 10000 5000) :count 50))
```

Run a saved level headlessly:

```powershell
./out/build/ioj/bin/ioj-headless.exe benchmark --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 10
```

[Level logic](docs/logic.md) · [Edit a map in Unreal](../unreal/Source/SandboxEditor/levels/README.md) · [Loading pipeline](../GAME_ARCHITECTURE.md#level-loading)

## Settings

Browse the [Scheme settings reference](Settings/REFERENCE.md) for field types and enum values.

Import `colour` from `Libraries/records.scm`. Use `(colour "#FF00FF")` for sRGB colours. A final byte specifies alpha, as in `(colour "#FF00FF80")`. Six-digit colours are opaque.

- Set process flags and the required observer settings in [application.scm](Settings/application.scm).
- Tune gameplay and flight in [simulation.scm](Settings/simulation.scm) and visuals in [presentation.scm](Settings/presentation.scm).
- Set shared capital and turret properties in [entity-definitions.scm](Settings/entity-definitions.scm). To enable socket launches, set `:launch-point-pattern "launch_point_%d"` on the capital definition, add matching sockets to its mesh, then run **Tools → Export Entity Geometry**. Indices are unpadded and may have gaps. Fighters launch along each socket’s local +X axis in numeric order, subject to the live-fighter allowance. An empty pattern selects the six-fighter column.
- Set factory preferences in [user-defaults.scm](Settings/user-defaults.scm). Edit personal overrides in `Settings/preferences.scm` or use **Options → Apply**. Packaged games store overrides under the local application settings directory in `IsleOfJebbers/Config/`.
- Reset a category in **Options**, then **Apply**. Controls saves key overrides in the same preferences file.

Factory bindings live in [default-controls.scm](Settings/default-controls.scm). Import a value under a local name with `(original local)`. Imported data is independent, and imported procedures retain their module environment. A personal preferences file can override one binding or setting.

```scheme
(export preferences)
(import "Libraries/records.scm" copy-with)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences
  (copy-with defaults
    (:controls
      (:mouse-turn-sensitivity 2)
      (:bindings (:Flight.Accelerate.KeyboardMouse 'Up)))))
```
