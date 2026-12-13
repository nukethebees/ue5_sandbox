# Scheme settings reference

## `settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:entity-definitions` | `EntityDefinitions` | |
| `:entity-geometry` | `EntityGeometry` | |
| `:entity-limits` | `EntityLimits` | |
| `:tick` | `TickSettings` | |
| `:player-ship` | `PlayerSimConfig` | |
| `:laser-projectiles` | `LaserSimConfig` | |
| `:mines` | `Mines` | |
| `:missiles` | `Missiles` | |
| `:capital-ships` | `CapitalShipSimConfig` | |
| `:fighters` | `FighterSimConfig` | |
| `:turrets` | `TurretSimConfig` | |
| `:collision-grid` | `OverlapResponseConfig` | |
| `:hud` | `HudSettings` | |
| `:presentation` | `Presentation` | |
| `:starfield` | `Settings` | |

## `application`

| Member | Type | Enum values |
| --- | --- | --- |
| `:unlock-all-levels` | `bool` | |
| `:start-levels-paused` | `bool` | |
| `:print-save-data` | `bool` | |
| `:frame-log-footer` | `bool` | |
| `:observer` | `ObserverSettings` | |

## `user-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:video` | `VideoSettings` | |
| `:audio` | `AudioSettings` | |
| `:controls` | `ControlsSettings` | |

## `spark-range`

| Member | Type | Enum values |
| --- | --- | --- |
| `:min` | `float` | |
| `:max` | `float` | |

## `entity-definitions`

| Member | Type | Enum values |
| --- | --- | --- |
| `:capital-ship` | `CapitalShipDefinition` | |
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
| `:fighter-launch-points` | `geometry_launch_points` | |
| `:fighter-fire-point-distance` | `float` | |
| `:player-body` | `AttachmentTransform` | |
| `:player-left-socket` | `AttachmentTransform` | |
| `:player-middle-socket` | `AttachmentTransform` | |
| `:player-right-socket` | `AttachmentTransform` | |

## `entity-limits`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-ship` | `settings_positive_int` | |
| `:turrets` | `settings_positive_int` | |
| `:capital-ships` | `settings_positive_int` | |
| `:fighters` | `settings_positive_int` | |
| `:mines` | `settings_positive_int` | |
| `:missiles` | `settings_positive_int` | |

## `tick`

| Member | Type | Enum values |
| --- | --- | --- |
| `:tick-rate` | `settings_frequency` | |
| `:time-scale` | `settings_positive_double` | |

## `player-ship`

| Member | Type | Enum values |
| --- | --- | --- |
| `:thrust-energy-max` | `settings_positive_float` | |
| `:cruise-speed` | `settings_nonnegative_float` | |
| `:boost-speed` | `settings_nonnegative_float` | |
| `:brake-speed` | `settings_nonnegative_float` | |
| `:brake-deceleration` | `settings_nonnegative_float` | |
| `:emergency-brake-deceleration` | `settings_nonnegative_float` | |
| `:turn-rate` | `settings_nonnegative_float` | |
| `:roll-level-delay` | `settings_nonnegative_float` | |
| `:roll-level-rate` | `settings_nonnegative_float` | |
| `:response-settling-time` | `settings_positive_float` | |
| `:response-damping-ratio` | `settings_unit_open_float` | |
| `:boost-energy-drain` | `settings_nonnegative_float` | |
| `:brake-energy-drain` | `settings_nonnegative_float` | |
| `:energy-recharge` | `settings_nonnegative_float` | |
| `:pitch-angle-max` | `float` | |
| `:pitch-speed` | `float` | |
| `:yaw-angle-max` | `float` | |
| `:yaw-speed` | `float` | |
| `:turn-bank-angle-max` | `float` | |
| `:turn-bank-speed` | `float` | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:health` | `settings_positive_health` | |
| `:laser-mode` | `ShipLaserMode` | `'single` `'double` `'hyper` |
| `:laser-trigger-mode` | `ShipTriggerMode` | `'single` `'burst3` `'full-auto` |

## `laser-projectiles`

| Member | Type | Enum values |
| --- | --- | --- |
| `:n-preallocated-instances` | `settings_nonnegative_int` | |

## `mines`

| Member | Type | Enum values |
| --- | --- | --- |
| `:explosion` | `Explosion` | |

## `missiles`

| Member | Type | Enum values |
| --- | --- | --- |
| `:explosion` | `Explosion` | |
| `:projectile-speed` | `settings_positive_float` | |
| `:lifetime` | `settings_positive_float` | |
| `:fire-cooldown` | `settings_nonnegative_float` | |

## `capital-ships`

| Member | Type | Enum values |
| --- | --- | --- |
| `:spawn-delay` | `float` | |
| `:max-health` | `settings_positive_health` | |

## `fighters`

| Member | Type | Enum values |
| --- | --- | --- |
| `:max-live-auto-spawned-fighters` | `settings_nonnegative_int` | |
| `:fire-dot-product-threshold` | `settings_dot_product` | |
| `:attack-distance-band` | `AttackDistanceBand` | |
| `:speed` | `float` | |
| `:turn-speed-unitless` | `float` | |
| `:avoidance-clear-update-frequency` | `settings_positive_float` | |
| `:avoidance-update-frequency` | `settings_positive_float` | |
| `:avoidance-active-update-frequency` | `settings_positive_float` | |
| `:avoidance-immediate-update-frequency` | `settings_positive_float` | |
| `:avoidance-lookahead-time` | `settings_nonnegative_float` | |
| `:avoidance-clearance-buffer` | `settings_nonnegative_float` | |
| `:separation-radius` | `settings_positive_float` | |
| `:separation-strength` | `settings_nonnegative_float` | |
| `:steering-memory-duration` | `settings_nonnegative_float` | |
| `:dense-traffic-neighbour-threshold` | `settings_neighbour_threshold` | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:health` | `settings_positive_health` | |
| `:attack-retry-cooldown` | `settings_nonnegative_float` | |
| `:los-check-buffer` | `float` | |

## `turrets`

| Member | Type | Enum values |
| --- | --- | --- |
| `:detection-radius` | `float` | |
| `:target-refresh-frequency` | `settings_positive_float` | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:max-health` | `settings_positive_health` | |

## `collision-grid`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage-per-overlap-detection` | `settings_positive_int` | |
| `:level-size` | `ioj_vector_3f` | |
| `:cell-size` | `ioj_vector_3f` | |

## `hud`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-status-update-period` | `hud_update_period` | |
| `:entity-count-update-period` | `hud_update_period` | |

## `presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:team-colours` | `TeamColours` | |
| `:aiming-cursor` | `AimingCursor` | |
| `:collision-visualization` | `CollisionVisualization` | |
| `:gpu-sparks` | `SparkRendererSettings` | |
| `:player-ship` | `PlayerPresentation` | |
| `:mine-explosion` | `ExplosionEffect` | |
| `:missile-explosion` | `ExplosionEffect` | |
| `:laser-projectiles` | `LaserPresentation` | |
| `:fighter-debug-targets` | `bool` | |
| `:fighter-debug-locations` | `bool` | |
| `:turret-debug-targets` | `bool` | |
| `:turret-debug-entities` | `bool` | |
| `:turrets` | `TurretPresentation` | |
| `:fighters` | `FighterPresentation` | |
| `:capital-ships` | `CapitalPresentation` | |
| `:entity-overlay` | `EntityOverlay` | |

## `starfield`

| Member | Type | Enum values |
| --- | --- | --- |
| `:generation` | `GenerationSettings` | |
| `:star` | `StarSettings` | |
| `:galactic-band` | `GalacticBandSettings` | |
| `:stellar-cluster` | `StellarClusterSettings` | |
| `:dust-lane` | `DustLaneSettings` | |
| `:bright-star` | `BrightStarSettings` | |
| `:twinkle` | `TwinkleSettings` | |
| `:galactic-haze` | `GalacticHazeSettings` | |
| `:galactic-core` | `GalacticCoreSettings` | |
| `:nebular-knot` | `NebularKnotSettings` | |

## `observer`

| Member | Type | Enum values |
| --- | --- | --- |
| `:max-speed` | `settings_positive_float` | |
| `:speed-step` | `settings_positive_float` | |

## `capital-ship-definition`

| Member | Type | Enum values |
| --- | --- | --- |
| `:launch-point-pattern` | `ioj_string` | |

## `turret-definition`

| Member | Type | Enum values |
| --- | --- | --- |
| `:fire-point` | `ioj_vector_3f` | |

## `mesh-bounds`

| Member | Type | Enum values |
| --- | --- | --- |
| `:centre` | `ioj_vector_3f` | |
| `:half-extents` | `ioj_vector_3f` | |

## `attachment-transform`

| Member | Type | Enum values |
| --- | --- | --- |
| `:location` | `ioj_vector_3f` | |
| `:rotation` | `geometry_quaternion` | |
| `:scale` | `ioj_vector_3f` | |

## `laser`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage` | `std::int32_t` | |
| `:projectile-speed` | `settings_positive_float` | |
| `:max-distance` | `settings_positive_float` | |
| `:fire-cooldown` | `settings_nonnegative_float` | |

## `explosion`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage` | `std::int32_t` | |
| `:radius` | `settings_positive_float` | |

## `attack-distance-band`

| Member | Type | Enum values |
| --- | --- | --- |
| `:minimum-ratio` | `float` | |
| `:desired-ratio` | `float` | |
| `:maximum-ratio` | `float` | |

## `team-colours`

| Member | Type | Enum values |
| --- | --- | --- |
| `:white` | `srgb_colour` | |
| `:red` | `srgb_colour` | |
| `:green` | `srgb_colour` | |
| `:blue` | `srgb_colour` | |
| `:magenta` | `srgb_colour` | |
| `:yellow` | `srgb_colour` | |

## `aiming-cursor`

| Member | Type | Enum values |
| --- | --- | --- |
| `:near-distance` | `float` | |
| `:far-distance` | `float` | |

## `collision-visualization`

| Member | Type | Enum values |
| --- | --- | --- |
| `:line-thickness` | `float` | |
| `:line-colour` | `srgb_colour` | |

## `gpu-sparks`

| Member | Type | Enum values |
| --- | --- | --- |
| `:capacity` | `ioj_int32` | |
| `:maximum-draw-distance` | `float` | |
| `:acceleration` | `ioj_vector_3f` | |
| `:minimum-thickness-pixels` | `float` | |
| `:maximum-thickness-pixels` | `float` | |
| `:maximum-length-pixels` | `float` | |

## `player-ship-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:engine-colour` | `srgb_colour` | |
| `:space-dust` | `SpaceDustTuning` | |
| `:death-explosion` | `ExplosionEffect` | |
| `:boost-effect-colour-intensity` | `float` | |

## `explosion-effect`

| Member | Type | Enum values |
| --- | --- | --- |
| `:radius` | `float` | |
| `:duration` | `float` | |
| `:outer-wave-multiplier` | `float` | |
| `:glare-strength` | `float` | |
| `:inner-size-multiplier` | `float` | |
| `:inner-expansion-speed` | `float` | |
| `:colour` | `ioj_vector_3f` | |
| `:intensity` | `float` | |

## `laser-projectiles-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:impact-sparks` | `SparkBurstStyle` | |
| `:min-cull-distance` | `float` | |
| `:max-cull-distance` | `float` | |

## `turrets-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-explosion` | `ExplosionEffect` | |
| `:debug-status-text-offset` | `ioj_vector_3f` | |

## `fighters-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-explosion` | `ExplosionEffect` | |

## `capital-ships-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:n-small-explosions` | `std::int32_t` | |
| `:time-between-explosions` | `float` | |
| `:large-explosion-delay` | `float` | |
| `:small-death-explosion` | `ExplosionEffect` | |
| `:main-death-explosion` | `ExplosionEffect` | |

## `entity-overlay`

| Member | Type | Enum values |
| --- | --- | --- |
| `:background-colour` | `srgb_colour` | |
| `:fill-colour` | `srgb_colour` | |
| `:maximum-range` | `float` | |
| `:bar-size-pixels` | `settings_vector2f` | |
| `:screen-offset-pixels` | `settings_vector2f` | |
| `:minimum-bar-scale` | `float` | |
| `:maximum-bar-scale` | `float` | |
| `:inset-pixels` | `float` | |
| `:maximum-inset-height-ratio` | `float` | |
| `:soft-target` | `SoftTarget` | |

## `generation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:star-count` | `ioj_int32` | |
| `:random-seed` | `ioj_int32` | |

## `star`

| Member | Type | Enum values |
| --- | --- | --- |
| `:scale` | `float` | |
| `:size-multiplier` | `float` | |
| `:global-brightness` | `float` | |
| `:colour-variation-strength` | `float` | |
| `:parallax-strength` | `float` | |

## `galactic-band`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:width-degrees` | `float` | |

## `stellar-cluster`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:width-degrees` | `float` | |

## `dust-lane`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:width-degrees` | `float` | |
| `:irregularity` | `float` | |

## `bright-star`

| Member | Type | Enum values |
| --- | --- | --- |
| `:fraction` | `float` | |
| `:size-multiplier` | `float` | |
| `:brightness-multiplier` | `float` | |
| `:shape-strength` | `float` | |

## `twinkle`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:speed` | `float` | |

## `galactic-haze`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:width-degrees` | `float` | |

## `galactic-core`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:width-degrees` | `float` | |

## `nebular-knot`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `float` | |
| `:size-degrees` | `float` | |

## `space-dust`

| Member | Type | Enum values |
| --- | --- | --- |
| `:enabled` | `bool` | |
| `:particle-count` | `ioj_int32` | |
| `:random-seed` | `ioj_uint32` | |
| `:volume-dimensions` | `ioj_vector_3f` | |
| `:particle-size` | `float` | |
| `:brightness` | `float` | |
| `:colour` | `srgb_colour` | |
| `:minimum-visible-speed` | `float` | |
| `:full-visible-speed` | `float` | |
| `:streak-seconds` | `float` | |
| `:minimum-motion-pixels` | `float` | |
| `:full-motion-pixels` | `float` | |
| `:maximum-streak-pixels` | `float` | |
| `:volume-edge-fade-fraction` | `float` | |

## `impact-sparks`

| Member | Type | Enum values |
| --- | --- | --- |
| `:count` | `ioj_int32` | |
| `:speed` | `spark_scalar_range` | |
| `:lifetime` | `spark_scalar_range` | |
| `:size` | `spark_scalar_range` | |
| `:intensity` | `float` | |
| `:spread-angle-degrees` | `float` | |
| `:streak-time` | `float` | |

## `soft-target`

| Member | Type | Enum values |
| --- | --- | --- |
| `:neutral-colour` | `srgb_colour` | |
| `:in-range-colour` | `srgb_colour` | |
| `:acquisition-radius-pixels` | `float` | |
| `:retention-radius-pixels` | `float` | |
| `:centre-tie-radius-pixels` | `float` | |
| `:switch-improvement-ratio` | `float` | |
| `:range-transition-start-multiplier` | `float` | |
| `:minimum-radius-pixels` | `float` | |
| `:maximum-radius-pixels` | `float` | |
| `:bounds-padding-pixels` | `float` | |
| `:bracket-start-radius-multiplier` | `float` | |
| `:opacity` | `float` | |
| `:pulse-opacity-boost` | `float` | |
| `:pulse-duration` | `settings_nonnegative_float` | |
| `:fade-out-duration` | `settings_nonnegative_float` | |
