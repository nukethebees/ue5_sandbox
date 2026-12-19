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
| `:starfield` | `StarfieldSettings` | |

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
| `:video` | `VideoSettings` | |
| `:audio` | `AudioSettings` | |
| `:controls` | `ControlsSettings` | |

## `spark-range-endpoints`

Both endpoints must be finite and satisfy `0 ≤ min ≤ max`.

| Member | Type | Enum values |
| --- | --- | --- |
| `:min` | `Float32` | |
| `:max` | `Float32` | |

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
| `:fighter-launch-points` | list of `fighter-launch-point` records with finite position and direction vectors | |
| `:fighter-fire-point-distance` | `Float32` | |
| `:player-body` | `AttachmentTransform` | |
| `:player-left-socket` | `AttachmentTransform` | |
| `:player-middle-socket` | `AttachmentTransform` | |
| `:player-right-socket` | `AttachmentTransform` | |

## `entity-limits`

| Member | Type | Enum values |
| --- | --- | --- |
| `:turrets` | positive `Int32` | |
| `:capital-ships` | positive `Int32` | |
| `:fighters` | positive `Int32` | |
| `:mines` | positive `Int32` | |
| `:missiles` | positive `Int32` | |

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

## `hud`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-status-update-period` | positive seconds, at most 127 ticks at 60 Hz | |
| `:entity-count-update-period` | positive seconds, at most 127 ticks at 60 Hz | |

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

## `starfield-settings`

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
| `:max-speed` | positive finite `Float32` | |
| `:speed-step` | positive finite `Float32` | |

## `video-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:resolution` | `(screen-resolution width height)` with positive integers, or `:none` | |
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
| `:launch-point-pattern` | string | |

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
| `:scale` | `#(x y z)` of `Float32` | |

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

## `team-colours`

| Member | Type | Enum values |
| --- | --- | --- |
| `:white` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:red` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:green` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:blue` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:magenta` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:yellow` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |

## `aiming-cursor`

| Member | Type | Enum values |
| --- | --- | --- |
| `:near-distance` | `Float32` | |
| `:far-distance` | `Float32` | |

## `collision-visualization`

| Member | Type | Enum values |
| --- | --- | --- |
| `:line-thickness` | `Float32` | |
| `:line-colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |

## `gpu-sparks`

| Member | Type | Enum values |
| --- | --- | --- |
| `:capacity` | `Int32` | |
| `:maximum-draw-distance` | `Float32` | |
| `:acceleration` | `#(x y z)` of `Float32` | |
| `:minimum-thickness-pixels` | `Float32` | |
| `:maximum-thickness-pixels` | `Float32` | |
| `:maximum-length-pixels` | `Float32` | |

## `player-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:engine-colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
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
| `:colour` | `#(x y z)` of `Float32` | |
| `:intensity` | `Float32` | |

## `laser-projectiles-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:impact-sparks` | `SparkBurstStyle` | |
| `:min-cull-distance` | `Float32` | |
| `:max-cull-distance` | `Float32` | |

## `turret-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-explosion` | `ExplosionEffect` | |
| `:debug-status-text-offset` | `#(x y z)` of `Float32` | |

## `fighter-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-explosion` | `ExplosionEffect` | |

## `capital-presentation`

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
| `:background-colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:fill-colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:maximum-range` | `Float32` | |
| `:bar-size-pixels` | `#(x y)` of `Float32` | |
| `:screen-offset-pixels` | `#(x y)` of `Float32` | |
| `:minimum-bar-scale` | `Float32` | |
| `:maximum-bar-scale` | `Float32` | |
| `:inset-pixels` | `Float32` | |
| `:maximum-inset-height-ratio` | `Float32` | |
| `:soft-target` | `SoftTarget` | |

## `generation-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:star-count` | `Int32` | |
| `:random-seed` | `Int32` | |

## `star-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:scale` | `Float32` | |
| `:size-multiplier` | `Float32` | |
| `:global-brightness` | `Float32` | |
| `:colour-variation-strength` | `Float32` | |
| `:parallax-strength` | `Float32` | |

## `galactic-band-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `stellar-cluster-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `dust-lane-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |
| `:irregularity` | `Float32` | |

## `bright-star-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:fraction` | `Float32` | |
| `:size-multiplier` | `Float32` | |
| `:brightness-multiplier` | `Float32` | |
| `:shape-strength` | `Float32` | |

## `twinkle-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:speed` | `Float32` | |

## `galactic-haze-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `galactic-core-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:width-degrees` | `Float32` | |

## `nebular-knot-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:strength` | `Float32` | |
| `:size-degrees` | `Float32` | |

## `space-dust-tuning`

| Member | Type | Enum values |
| --- | --- | --- |
| `:enabled` | `bool` | |
| `:particle-count` | `Int32` | |
| `:random-seed` | `UInt32` | |
| `:volume-dimensions` | `#(x y z)` of `Float32` | |
| `:particle-size` | `Float32` | |
| `:brightness` | `Float32` | |
| `:colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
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
| `:speed` | `spark-range-endpoints` | |
| `:lifetime` | `spark-range-endpoints` | |
| `:size` | `spark-range-endpoints` | |
| `:intensity` | `Float32` | |
| `:spread-angle-degrees` | `Float32` | |
| `:streak-time` | `Float32` | |

## `soft-target`

| Member | Type | Enum values |
| --- | --- | --- |
| `:neutral-colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
| `:in-range-colour` | `(colour "#RRGGBB")` or `(colour "#RRGGBBAA")` | |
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
| `:pulse-duration` | nonnegative finite `Float32` | |
| `:fade-out-duration` | nonnegative finite `Float32` | |
