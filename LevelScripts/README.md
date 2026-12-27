# Author a level

For a script-only level, copy [DevThreeSecondFailure](DevThreeSecondFailure/DevThreeSecondFailure.scm) into its own directory, give it a unique `:id`, and export `level-definition`. Register the script path in [the catalog](catalog.scm). To include the level in a [campaign](Campaigns/), add its ID to the campaign’s level list. Imports resolve from `LevelScripts/` and expose only declared exports.

Import `q` and `m/s` from `Libraries/units.scm` to express speeds. `(q 100 m/s)` evaluates to 10,000 centimetres per second.

Import constructors from `Libraries/constructors.scm`. Standalone levels must supply `:settings` using the shared settings or a modified copy.

```scheme
(import "Libraries/constructors.scm" level entity)
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)
(define level-definition
  (level :id 'example :title "Example" :settings game-settings :player 'pilot
    :entities (list (entity :id 'pilot :archetype 'player-fighter :team 'blue :position #(0 0 0)))))
```

Existing levels can import placements from `editor-config.scm` and override individual settings.

```scheme
(import "Example/editor-config.scm" scene)
(import "Libraries/records.scm" copy-with)
(export level-definition)
(define level-definition
  (copy-with scene
    (:settings (:fighters (:laser (:damage 20))))))
```

The public [constructor module](Libraries/constructors.scm) supplies defaults for four calls. Other calls require every parameter. Supply each keyword once, in any order.

| Call | Required keywords | Defaults |
| --- | --- | --- |
| `catalog` | None | Empty levels and campaigns |
| `entity` | `:archetype`, `:team`, `:position` | Zero rotation and spawn time, absent ID and overrides |
| `level` | `:id`, `:title`, `:settings` | Empty description, collections and fresh logic, absent par time, player and camera |
| `minefield` | `:position`, `:shape`, `:count` | Zero half-extents and radius |

Use Scheme vectors for coordinates, directions and rotations. A literal such as `#(1 2 3)` holds constants. Use `(vector x y z)` for computed components. Entity collections and camera target IDs use lists.

Carrier launches share `:max-live-auto-spawned-fighters` across authored teams, including teams with future spawns. Placed fighters bypass the cap.

Add individual mines and fields to a level with `:mines` and `:minefields`. Each field distributes stationary mines evenly inside a sphere or world-axis-aligned box. The full collision boxes must fit. The game caps excess counts with a warning.

```scheme
:mines (list (mine-placement :position #(10000 0 0)))
:minefields (list
  (minefield :position #(50000 0 0) :shape 'sphere :radius 20000 :count 100)
  (minefield :position #(100000 0 0) :shape 'box
             :half-extents #(20000 10000 5000) :count 50))
```

[Level logic](docs/logic.md) · [Scheme settings reference](Settings/REFERENCE.md)

## Settings

- Tune gameplay and flight in [simulation.scm](Settings/simulation.scm) and observer movement in [application.scm](Settings/application.scm).
- Set bounds, attachment transforms and fighter launch points in [entity-geometry.scm](Settings/entity-geometry.scm). An empty launch point list selects the six-fighter column. Set the turret fire point in [entity-definitions.scm](Settings/entity-definitions.scm).
- Set factory preferences in [user-defaults.scm](Settings/user-defaults.scm) and bindings in [default-controls.scm](Settings/default-controls.scm). Personal overrides live in `UserData/preferences.scm` beside the executable.

Use `copy-with` for independent copies and `record-ref` or `record-set!` from `Libraries/records.scm` to read or update nested settings.
