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
| `:min` | `Float32` | |
| `:max` | `Float32` | |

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
| `:fighter-fire-point-distance` | `Float32` | |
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
| `:pitch-angle-max` | `Float32` | |
| `:pitch-speed` | `Float32` | |
| `:yaw-angle-max` | `Float32` | |
| `:yaw-speed` | `Float32` | |
| `:turn-bank-angle-max` | `Float32` | |
| `:turn-bank-speed` | `Float32` | |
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
| `:spawn-delay` | `Float32` | |
| `:max-health` | `settings_positive_health` | |

## `fighters`

| Member | Type | Enum values |
| --- | --- | --- |
| `:max-live-auto-spawned-fighters` | `settings_nonnegative_int` | |
| `:fire-dot-product-threshold` | `settings_dot_product` | |
| `:attack-distance-band` | `AttackDistanceBand` | |
| `:speed` | `Float32` | |
| `:turn-speed-unitless` | `Float32` | |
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
| `:los-check-buffer` | `Float32` | |

## `turrets`

| Member | Type | Enum values |
| --- | --- | --- |
| `:detection-radius` | `Float32` | |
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
| `:fighter-debug-locations` | `bool` | |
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

## `video-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:resolution` | `int_point` | |
| `:window-mode` | `GameWindowMode` | `'windowed` `'borderless` `'fullscreen` |
| `:vsync` | `bool` | |
| `:bloom` | `bool` | |
| `:motion-blur` | `bool` | |
| `:frame-rate-limit` | `Float32` | |
| `:resolution-scale` | `Float32` | |
| `:view-distance-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:aa-method` | `GameAntiAliasingMethod` | `'off` `'fxaa` `'taa` `'tsr` `'smaa` |
| `:aa-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:shadow-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:global-illumination-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:reflections-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:post-processing-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:texture-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:effects-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |
| `:shading-quality` | `GameQualityLevel` | `'low` `'medium` `'high` `'epic` |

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
| `:damage` | `Int32` | |
| `:projectile-speed` | `settings_positive_float` | |
| `:max-distance` | `settings_positive_float` | |
| `:fire-cooldown` | `settings_nonnegative_float` | |

## `explosion`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage` | `Int32` | |
| `:radius` | `settings_positive_float` | |

## `attack-distance-band`

| Member | Type | Enum values |
| --- | --- | --- |
| `:minimum-ratio` | `Float32` | |
| `:desired-ratio` | `Float32` | |
| `:maximum-ratio` | `Float32` | |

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
| `:near-distance` | `Float32` | |
| `:far-distance` | `Float32` | |

## `collision-visualization`

| Member | Type | Enum values |
| --- | --- | --- |
| `:line-thickness` | `Float32` | |
| `:line-colour` | `srgb_colour` | |

## `gpu-sparks`

| Member | Type | Enum values |
| --- | --- | --- |
| `:capacity` | `Int32` | |
| `:maximum-draw-distance` | `Float32` | |
| `:acceleration` | `ioj_vector_3f` | |
| `:minimum-thickness-pixels` | `Float32` | |
| `:maximum-thickness-pixels` | `Float32` | |
| `:maximum-length-pixels` | `Float32` | |

## `player-ship-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:engine-colour` | `srgb_colour` | |
| `:space-dust` | `SpaceDustTuning` | |
| `:death-explosion` | `ExplosionEffect` | |
| `:boost-effect-colour-intensity` | `Float32` | |

## `explosion-effect`

| Member | Type | Enum values |
| --- | --- | --- |
| `:radius` | `Float32` | |
| `:duration` | `Float32` | |
| `:outer-wave-multiplier` | `Float32` | |
| `:glare-strength` | `Float32` | |
| `:inner-size-multiplier` | `Float32` | |
| `:inner-expansion-speed` | `Float32` | |
| `:colour` | `ioj_vector_3f` | |
| `:intensity` | `Float32` | |

## `laser-projectiles-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:impact-sparks` | `SparkBurstStyle` | |
| `:min-cull-distance` | `Float32` | |
| `:max-cull-distance` | `Float32` | |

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
| `:n-small-explosions` | `Int32` | |
| `:time-between-explosions` | `Float32` | |
| `:large-explosion-delay` | `Float32` | |
| `:small-death-explosion` | `ExplosionEffect` | |
| `:main-death-explosion` | `ExplosionEffect` | |

## `entity-overlay`

| Member | Type | Enum values |
| --- | --- | --- |
| `:background-colour` | `srgb_colour` | |
| `:fill-colour` | `srgb_colour` | |
| `:maximum-range` | `Float32` | |
| `:bar-size-pixels` | `settings_vector2f` | |
| `:screen-offset-pixels` | `settings_vector2f` | |
| `:minimum-bar-scale` | `Float32` | |
| `:maximum-bar-scale` | `Float32` | |
| `:inset-pixels` | `Float32` | |
| `:maximum-inset-height-ratio` | `Float32` | |
| `:soft-target` | `SoftTarget` | |

## `generation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:star-count` | `Int32` | |
| `:random-seed` | `Int32` | |

## `star`

| Member | Type | Enum values |
| --- | --- | --- |
| `:scale` | `Float32` | |
| `:size-multiplier` | `Float32` | |
| `:global-brightness` | `Float32` | |
| `:colour-variation-strength` | `Float32` | |
| `:parallax-strength` | `Float32` | |

## `galactic-band`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `stellar-cluster`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `dust-lane`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |
| `:irregularity` | `Float32` | |

## `bright-star`

| Member | Type | Enum values |
| --- | --- | --- |
| `:fraction` | `Float32` | |
| `:size-multiplier` | `Float32` | |
| `:brightness-multiplier` | `Float32` | |
| `:shape-strength` | `Float32` | |

## `twinkle`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:speed` | `Float32` | |

## `galactic-haze`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `galactic-core`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `nebular-knot`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:size-degrees` | `Float32` | |

## `space-dust`

| Member | Type | Enum values |
| --- | --- | --- |
| `:enabled` | `bool` | |
| `:particle-count` | `Int32` | |
| `:random-seed` | `UInt32` | |
| `:volume-dimensions` | `ioj_vector_3f` | |
| `:particle-size` | `Float32` | |
| `:brightness` | `Float32` | |
| `:colour` | `srgb_colour` | |
| `:minimum-visible-speed` | `Float32` | |
| `:full-visible-speed` | `Float32` | |
| `:streak-seconds` | `Float32` | |
| `:minimum-motion-pixels` | `Float32` | |
| `:full-motion-pixels` | `Float32` | |
| `:maximum-streak-pixels` | `Float32` | |
| `:volume-edge-fade-fraction` | `Float32` | |

## `impact-sparks`

| Member | Type | Enum values |
| --- | --- | --- |
| `:count` | `Int32` | |
| `:speed` | `spark_scalar_range` | |
| `:lifetime` | `spark_scalar_range` | |
| `:size` | `spark_scalar_range` | |
| `:intensity` | `Float32` | |
| `:spread-angle-degrees` | `Float32` | |
| `:streak-time` | `Float32` | |

## `soft-target`

| Member | Type | Enum values |
| --- | --- | --- |
| `:neutral-colour` | `srgb_colour` | |
| `:in-range-colour` | `srgb_colour` | |
| `:acquisition-radius-pixels` | `Float32` | |
| `:retention-radius-pixels` | `Float32` | |
| `:centre-tie-radius-pixels` | `Float32` | |
| `:switch-improvement-ratio` | `Float32` | |
| `:range-transition-start-multiplier` | `Float32` | |
| `:minimum-radius-pixels` | `Float32` | |
| `:maximum-radius-pixels` | `Float32` | |
| `:bounds-padding-pixels` | `Float32` | |
| `:bracket-start-radius-multiplier` | `Float32` | |
| `:opacity` | `Float32` | |
| `:pulse-opacity-boost` | `Float32` | |
| `:pulse-duration` | `settings_nonnegative_float` | |
| `:fade-out-duration` | `settings_nonnegative_float` | |
