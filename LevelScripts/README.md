# Author a level

Copy [Border Skirmish](BorderSkirmish/BorderSkirmish.scm), give the level a unique `:id`, and export `level-definition`. Add its path to [the catalog](catalog.scm) or a [campaign](Campaigns/). Use symbols for IDs and quoted lists for positions. Imports resolve from `LevelScripts/` and expose only declared exports.

Keep level logic in `LevelName/LevelName.scm` beside its `editor-config.scm`. Save the linked map or use **Export Scene** to write placements, viewpoint and static collision to that file. Script-only levels can supply the same boxes, for example `:static-collision (list (world-aabb :min '(0 0 0) :max '(100 200 80)))`. Both corners use world coordinates.

Import the quantities you use from [units.scm](Libraries/units.scm). `q` multiplies its arguments. Lengths resolve to centimetres, times to seconds, and prefixes from milli through mega are exact numbers.

```scheme
(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define km (module-ref units 'km))
(define ms (module-ref units 'ms))
(define m/s (module-ref units 'm/s))

(define scanner-range (q 100 km))
(define pulse-duration (q 250 ms))
(define cruise-speed (q 600 m/s))
```

Use `m` for metres and `milli` for the prefix. For instance, `(q 100 k m)` and `(q 100 km)` give the same distance. Fields named for a specific unit, such as `:rounds-per-minute` and `:influence-view-size-km`, already take values in that unit.

Use `(merge-settings game-settings scene-settings level-settings)` to combine [level defaults](Settings/level-defaults.scm), editor settings, and level overrides. Settings merge field by field, including nested fields. When two arguments set the same field, the later value wins.

Place a **Fighter Proxy** to set its position, heading, and team. Export actors with **Details → Level Authoring → Export**. Carrier launches share `:max-live-auto-spawned-fighters` across authored teams, including teams with future spawns. Placed fighters bypass the cap.

For a `resource-building` entity, set `:resource-building-mode` to `'producer` or `'consumer` and `:resource-type` to `'honey`, `'pollen`, `'wax`, or `'royal-jelly`. A building defaults to a honey consumer. The Resource Building Proxy exposes both fields under **Level Authoring**.

Place a **Resource Deposit Proxy** for an unowned source, or author `(entity :archetype 'resource-deposit :resource-type 'royal-jelly :position '(0 0 0))`. Deposits work without power. Each hauler mines at `:hauler-mining-rate` units per simulation second until it reaches `:hauler-capacity`. Its team earns `:deposit-delivery-points` per unit unloaded at a powered friendly building of the matching resource type. Big Battle's four satellite outposts share one Royal Jelly deposit.

Run a saved level headlessly:

```powershell
coj benchmark native-simulation --level LevelScripts/BorderSkirmish/BorderSkirmish.scm --seconds 10
```

[Level logic](docs/logic.md) · [Edit a map in Unreal](../unreal/Source/SandboxEditor/levels/README.md) · [Loading pipeline](../GAME_ARCHITECTURE.md#level-loading)

## Playtest missions

From the staged Win64 binaries directory, launch either mission directly.

```powershell
.\ioj.exe --level LevelScripts/RelayRaid/RelayRaid.scm
.\ioj.exe --level LevelScripts/SparseFrontier/SparseFrontier.scm
```

In **Relay Raid**, the red missile platform sits 270 m behind and to the left of the relay as you approach. Leave the relay intact for about 37 seconds of game time to see the first launch toward the blue depots. You can shoot the missile down.

To disable the platform and the nearby turret, aim at the relay. Press **B** or the controller's **right face button** to launch your missile, then press again when it is within 150 m of the relay. One hit destroys it. The red factory keeps scoring on its own supply. Blue transports dock on the south side of the depots, and the mine pair sits east of the approach.

In **Sparse Frontier**, open the Statistics window to inspect the occupied chunks of a 2,048 × 2,048 × 1,024 collision grid. Two distant asteroids exercise dynamic storage. Two static boxes occupy opposite corners.

**Six-Faction Stress** opens in observer mode over Central Crossing. From the repository root, launch the staged player with the live script:

```powershell
& .\out\game-package\Win64\Development\stage\Windows\Sandbox\Binaries\Win64\ioj.exe --level (Resolve-Path LevelScripts/SixFactionStress/SixFactionStress.scm).Path
```

Each region starts with 50,000 fighters. Append a viewpoint to start close to a particular battle.

| Region | Fleets | Centre XYZ (km) | Starting viewpoint |
|---|---|---|---|
| Central Crossing | Red and Blue meet along Y | 0, 0, 0 | Default level camera |
| Upper Ridge | Green and White meet along X | −38, 32, 21 | `--view-from -3800000 2200000 2400000 -17 90 0` |
| Lower Rift | Magenta rises to meet Yellow along Z | 36, −30, −18 | `--view-from 2600000 -3000000 -1800000 0 0 0` |

## Settings

Browse the [Scheme settings reference](Settings/REFERENCE.md) for field types and enum values.

Set a turret's default weapon with `:beam (beam-weapon :damage-per-second 60 :max-distance 40000)` in [simulation.scm](Settings/simulation.scm). An individual turret can override either field, for example `:beam (beam-weapon-override :max-distance 80000)`.

Attack, repair, power network and turret supply beams each take a `beam-presentation` record in [presentation.scm](Settings/presentation.scm). For example, `:turret-supply-beam (beam-presentation :radius 10 :brightness 0.15)` draws a thin, dim team-coloured cable. Radius and distance use centimetres. The physical cable radii are in [economy.scm](Settings/economy.scm).

In `collision-grid-style`, `:max-divisions-per-axis` limits the grid drawn in the editor and game. The default of 32 keeps the boundary visible on large levels.

Tune the TaskManager grid, capital spacing and fighter protection in [influence.scm](Settings/influence.scm). The in-game heatmap shows one Z slice or an XY projection. [Big Battle](big_battle/big_battle.scm) shares one world extent between its collision and influence grids and sets its tactical cell size independently.

- Set process and debug flags in [application.scm](Settings/application.scm).
- Tune gameplay and flight in [simulation.scm](Settings/simulation.scm) and visuals in [presentation.scm](Settings/presentation.scm). Use **Tools → Export Entity Geometry** after changing shared meshes, sockets, or fighter wave size.
- Generators reach 2.5 km and powered relays reach 1 km by default. Each range covers outgoing connections to relays and powered facilities. Set `:generator-connection-range` and `:relay-connection-range` in the level's economy settings to change them.
- On generator and relay meshes, place `PowerOut` where outgoing cables start and `PowerIn` where incoming cables attach. The range preview is centred on `PowerOut`. Powered buildings and turrets can use `PowerIn` for their receiving socket.
- Set factory preferences in [user-defaults.scm](Settings/user-defaults.scm). Edit personal overrides in `Settings/preferences.scm` or use **Options → Apply**. Packaged games store overrides under the local application settings directory in `IsleOfJebbers/Config/`.
- Reset a category in **Options**, then **Apply**. Controls saves key overrides in the same preferences file.

For editor playtests, set the video preference `:show-player-target-lines` to `#t` in `Settings/preferences.scm`. Relaunch **Play Mission** to see a red line from each fighter or turret currently targeting your ship.

Edit faction colours, GPU sparks and space dust in [presentation.scm](Settings/presentation.scm). The `colour` helper accepts an sRGB hex string and returns linear RGB. Add two hex digits for opacity in fields that take RGBA.

```scheme
(define colour (module-ref (import-module "Libraries/common.scm") 'colour))
(define rose (colour "#FFAABB"))
```

To override one preference, copy its category from the defaults.

```scheme
(export preferences)
(define defaults (module-ref (import-module "Settings/user-defaults.scm") 'preferences))
(define preferences
  (copy-with defaults
    :controls (copy-with (user-settings-ref defaults :controls) :mouse-turn-sensitivity 2)))
```
