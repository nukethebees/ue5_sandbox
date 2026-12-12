# Author a level

For a script-only level, copy [DevThreeSecondFailure](DevThreeSecondFailure/DevThreeSecondFailure.scm) into its own directory, give it a unique `:id`, and export `level-definition`. Register the script path in [the catalog](catalog.scm). To include the level in a [campaign](Campaigns/), add its ID to the campaign’s level list. Imports resolve from `LevelScripts/` and expose only declared exports.

Import units for physical quantities. The engine reads centimetres and seconds. For example, this speed evaluates to 10,000 centimetres per second.

```scheme
(import "Libraries/units.scm" q m/s)
(define cruise-speed (q 100 m/s))
```

Keep level logic in `LevelName/LevelName.scm` beside its `editor-config.scm`. Save the linked map or use **Export Scene** to write placements, viewpoint and static collision to that file. Script-only levels can supply the same boxes, for example `:static-collision (list (world-aabb :min #(0 0 0) :max #(100 200 80)))`. Both corners use world coordinates.

New levels import a private copy of the editor scene as `level-definition`. The generated script sets its settings and logic directly. Leave the settings branches empty to use the current game defaults, or add an override where it belongs. This example changes only fighter laser damage.

```scheme
(import "Example/editor-config.scm" (scene level-definition))
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(record-set! level-definition :settings
  (copy-with game-settings
    (:fighters (:laser (:damage 20)))))

(record-set! level-definition :logic (logic))
```

Constructors fill schema defaults and require fields that have no default. `(copy-with value ...)` makes an independent deep copy. A replacement can be any ordinary expression. Use `(record-ref config :fighters :laser :damage)` to read a nested value and `(record-set! config :fighters :laser :damage 40)` to mutate it. Getters expose the stored value. Constructors and setters copy replacement data, and `(deep-copy value)` independently copies a value without overriding it.

Use Scheme vectors for coordinates, directions and rotations. A literal such as `#(1 2 3)` holds constants. Use `(vector x y z)` for computed components. Entity collections and camera target IDs use lists.

Place a **Fighter Proxy** to set its position, heading, and team. Export actors with **Details → Level Authoring → Export**. Carrier launches share `:max-live-auto-spawned-fighters` across authored teams, including teams with future spawns. Placed fighters bypass the cap.

Add individual mines and fields to a level with `:mines` and `:minefields`. Each field distributes stationary mines evenly inside a sphere or world-axis-aligned box. The full collision boxes must fit. The editor rejects excess counts and the game caps them with a warning.

```scheme
:mines (list (mine :position #(10000 0 0)))
:minefields (list
  (minefield :position #(50000 0 0) :shape 'sphere :radius 20000 :count 100)
  (minefield :position #(100000 0 0) :shape 'box
             :half-extents #(20000 10000 5000) :count 50))
```

Run a saved level headlessly:

```powershell
./out/build/native/bin/ioj-headless.exe benchmark --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 10
```

[Level logic](docs/logic.md) · [Edit a map in Unreal](../unreal/Source/SandboxEditor/levels/README.md) · [Loading pipeline](../GAME_ARCHITECTURE.md#level-loading)

## Settings

Browse the [Scheme settings reference](Settings/REFERENCE.md) for field types and enum values.

Use `(colour "#FF00FF")` for sRGB colours. A final byte specifies alpha, as in `(colour "#FF00FF80")`. Six-digit colours are opaque.

- Set process and debug flags in [application.scm](Settings/application.scm).
- Tune gameplay and flight in [simulation.scm](Settings/simulation.scm) and visuals in [presentation.scm](Settings/presentation.scm).
- Set shared capital and turret properties in [entity-definitions.scm](Settings/entity-definitions.scm). To enable socket launches, set `:launch-point-pattern "launch_point_%d"` on the capital definition, add matching sockets to its mesh, then run **Tools → Export Entity Geometry**. Indices are unpadded and may have gaps. Fighters launch along each socket’s local +X axis in numeric order, subject to the live-fighter allowance. Omitting the pattern selects the six-fighter column.
- Set factory preferences in [user-defaults.scm](Settings/user-defaults.scm). Edit personal overrides in `Settings/preferences.scm` or use **Options → Apply**. Packaged games store overrides under the local application settings directory in `IsleOfJebbers/Config/`.
- Reset a category in **Options**, then **Apply**. Controls saves key overrides in the same preferences file.

Factory bindings live in [default-controls.scm](Settings/default-controls.scm). Import a value under a local name with `(original local)`. Imported data is independent, and imported procedures retain their module environment. A personal preferences file can override one binding or setting.

```scheme
(export preferences)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences
  (copy-with defaults
    (:controls
      (:mouse-turn-sensitivity 2)
      (:bindings (:Flight.Accelerate.KeyboardMouse 'Up)))))
```
