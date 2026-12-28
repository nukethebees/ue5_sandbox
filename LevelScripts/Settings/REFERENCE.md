# Scheme settings reference

## `settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:entity-definitions` | `EntityDefinitions` | |
| `:entity-geometry` | `EntityGeometry` | |
| `:tick` | `TickSettings` | |
| `:player-ship` | `PlayerSimConfig` | |
| `:laser-projectiles` | `LaserSimConfig` | |
| `:mines` | `Mines` | |
| `:missiles` | `Missiles` | |
| `:capital-ships` | `CapitalShipSimConfig` | |
| `:fighters` | `FighterSimConfig` | |
| `:turrets` | `TurretSimConfig` | |
| `:collision-grid` | `OverlapResponseConfig` | |

## `application`

| Member | Type | Enum values |
| --- | --- | --- |
| `:unlock-all-levels` | `bool` | |
| `:start-levels-paused` | `bool` | |
| `:print-save-data` | `bool` | |
| `:frame-log-footer` | `bool` | |
| `:observer` | `ObserverSettings` | |

## `game-settings-state`

| Member | Type | Enum values |
| --- | --- | --- |
| `:audio` | `AudioSettings` | |
| `:controls` | `ControlsSettings` | |

## `attack-distance-band-value`

The ratios must satisfy `0 ≤ minimum-ratio ≤ desired-ratio ≤ maximum-ratio ≤ 1`.

| Member | Type | Enum values |
| --- | --- | --- |
| `:minimum-ratio` | `Float32` | |
| `:desired-ratio` | `Float32` | |
| `:maximum-ratio` | `Float32` | |

## `entity-definitions`

| Member | Type | Enum values |
| --- | --- | --- |
| `:turret` | `TurretDefinition` | |

## `entity-geometry`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-ship` | `MeshBounds` | |
| `:capital-ship` | `MeshBounds` | |
| `:fighter` | `MeshBounds` | |
| `:turret` | `MeshBounds` | |
| `:missile` | `MeshBounds` | |
| `:mine` | `MeshBounds` | |
| `:fighter-launch-points` | list of `fighter-launch-point` records with finite position and direction vectors | |
| `:fighter-fire-point-distance` | `Float32` | |
| `:player-body` | `AttachmentTransform` | |
| `:player-left-socket` | `AttachmentTransform` | |
| `:player-middle-socket` | `AttachmentTransform` | |
| `:player-right-socket` | `AttachmentTransform` | |

## `tick`

| Member | Type | Enum values |
| --- | --- | --- |
| `:tick-rate` | finite Hz ≥ 1e-300 | |
| `:time-scale` | positive finite `Float64` | |

## `player-ship`

| Member | Type | Enum values |
| --- | --- | --- |
| `:thrust-energy-max` | positive finite `Float32` | |
| `:cruise-speed` | nonnegative finite `Float32` | |
| `:boost-speed` | nonnegative finite `Float32` | |
| `:brake-speed` | nonnegative finite `Float32` | |
| `:brake-deceleration` | nonnegative finite `Float32` | |
| `:emergency-brake-deceleration` | nonnegative finite `Float32` | |
| `:turn-rate` | nonnegative finite `Float32` | |
| `:roll-level-delay` | nonnegative finite `Float32` | |
| `:roll-level-rate` | nonnegative finite `Float32` | |
| `:response-settling-time` | positive finite `Float32` | |
| `:response-damping-ratio` | `Float32` strictly between 0 and 1 | |
| `:boost-energy-drain` | nonnegative finite `Float32` | |
| `:brake-energy-drain` | nonnegative finite `Float32` | |
| `:energy-recharge` | nonnegative finite `Float32` | |
| `:pitch-angle-max` | `Float32` | |
| `:pitch-speed` | `Float32` | |
| `:yaw-angle-max` | `Float32` | |
| `:yaw-speed` | `Float32` | |
| `:turn-bank-angle-max` | `Float32` | |
| `:turn-bank-speed` | `Float32` | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:health` | positive `Int32` health | |
| `:laser-mode` | `ShipLaserMode` | `'single` `'double` `'hyper` |
| `:laser-trigger-mode` | `ShipTriggerMode` | `'single` `'burst3` `'full-auto` |

## `laser-sim-config`

| Member | Type | Enum values |
| --- | --- | --- |
| `:n-preallocated-instances` | nonnegative `Int32` | |

## `mines`

| Member | Type | Enum values |
| --- | --- | --- |
| `:explosion` | `Explosion` | |

## `missiles`

| Member | Type | Enum values |
| --- | --- | --- |
| `:explosion` | `Explosion` | |
| `:projectile-speed` | positive finite `Float32` | |
| `:lifetime` | positive finite `Float32` | |
| `:fire-cooldown` | nonnegative finite `Float32` | |

## `capital-ship-sim-config`

| Member | Type | Enum values |
| --- | --- | --- |
| `:spawn-delay` | `Float32` | |
| `:max-health` | positive `Int32` health | |

## `fighters`

| Member | Type | Enum values |
| --- | --- | --- |
| `:max-live-auto-spawned-fighters` | nonnegative `Int32` | |
| `:fire-dot-product-threshold` | `Float32` in [−1, 1] | |
| `:attack-distance-band` | `attack-distance-band-value` | |
| `:speed` | `Float32` | |
| `:turn-speed-unitless` | `Float32` | |
| `:avoidance-clear-update-frequency` | positive finite `Float32` | |
| `:avoidance-update-frequency` | positive finite `Float32` | |
| `:avoidance-active-update-frequency` | positive finite `Float32` | |
| `:avoidance-immediate-update-frequency` | positive finite `Float32` | |
| `:avoidance-lookahead-time` | nonnegative finite `Float32` | |
| `:avoidance-clearance-buffer` | nonnegative finite `Float32` | |
| `:separation-radius` | positive finite `Float32` | |
| `:separation-strength` | nonnegative finite `Float32` | |
| `:steering-memory-duration` | nonnegative finite `Float32` | |
| `:dense-traffic-neighbour-threshold` | `Int32` ≥ 2 | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:health` | positive `Int32` health | |
| `:attack-retry-cooldown` | nonnegative finite `Float32` | |
| `:los-check-buffer` | `Float32` | |

## `turrets`

| Member | Type | Enum values |
| --- | --- | --- |
| `:detection-radius` | `Float32` | |
| `:target-refresh-frequency` | positive finite `Float32` | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:max-health` | positive `Int32` health | |

## `overlap-response-config`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage-per-overlap-detection` | positive `Int32` | |
| `:level-size` | `#(x y z)` of `Float32` | |
| `:cell-size` | `#(x y z)` of `Float32` | |

## `observer`

| Member | Type | Enum values |
| --- | --- | --- |
| `:max-speed` | positive finite `Float32` | |
| `:speed-step` | positive finite `Float32` | |

## `audio-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:master-volume` | `Float32` | |
| `:music-volume` | `Float32` | |
| `:sfx-volume` | `Float32` | |
| `:ui-volume` | `Float32` | |

## `controls-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:mouse-turn-sensitivity` | `Float32` | |
| `:gamepad-turn-sensitivity` | `Float32` | |
| `:gamepad-turn-dead-zone` | `Float32` | |
| `:invert-mouse-pitch` | `bool` | |
| `:invert-mouse-yaw` | `bool` | |
| `:invert-gamepad-pitch` | `bool` | |
| `:invert-gamepad-yaw` | `bool` | |
| `:bindings` | `FlightBindings` | |

## `turret-definition`

| Member | Type | Enum values |
| --- | --- | --- |
| `:fire-point` | `#(x y z)` of `Float32` | |

## `mesh-bounds`

| Member | Type | Enum values |
| --- | --- | --- |
| `:centre` | `#(x y z)` of `Float32` | |
| `:half-extents` | `#(x y z)` of `Float32` | |

## `attachment-transform`

| Member | Type | Enum values |
| --- | --- | --- |
| `:location` | `#(x y z)` of `Float32` | |
| `:rotation` | `#(x y z w)` of `Float32` | |

## `laser`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage` | `Int32` | |
| `:projectile-speed` | positive finite `Float32` | |
| `:max-distance` | positive finite `Float32` | |
| `:fire-cooldown` | nonnegative finite `Float32` | |

## `explosion`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage` | `Int32` | |
| `:radius` | positive finite `Float32` | |
