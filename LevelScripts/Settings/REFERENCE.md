# Scheme settings reference

## `settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:entity-geometry` | `EntityGeometry` | |
| `:tick` | `TickSettings` | |
| `:ordnance` | `Settings` | |
| `:economy` | `EconomySettings` | |
| `:player-ship` | `PlayerSimConfig` | |
| `:laser-projectiles` | `LaserSimConfig` | |
| `:capital-ships` | `CapitalShipSimConfig` | |
| `:fighters` | `FighterSimConfig` | |
| `:repair-craft` | `RepairCraftSimConfig` | |
| `:turrets` | `TurretSimConfig` | |
| `:tube-spinners` | `SpinnerSimConfig` | |
| `:collision-grid` | `OverlapResponseConfig` | |
| `:influence-grid` | `InfluenceGrid` | |
| `:aggression` | `Aggression` | |
| `:debug-window` | `DebugWindow` | |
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

## `user-settings`

| Member | Type | Enum values |
| --- | --- | --- |
| `:video` | `VideoSettings` | |
| `:audio` | `AudioSettings` | |
| `:controls` | `ControlsSettings` | |

## `entity-geometry`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-ship` | `MeshBounds` | |
| `:capital-ship` | `MeshBounds` | |
| `:fighter` | `MeshBounds` | |
| `:repair-craft` | `MeshBounds` | |
| `:turret` | `MeshBounds` | |
| `:tube-spinner` | `MeshBounds` | |
| `:mine` | `MeshBounds` | |
| `:resource-deposit` | `MeshBounds` | |
| `:asteroid` | `MeshBounds` | |
| `:generator` | `MeshBounds` | |
| `:relay` | `MeshBounds` | |
| `:points-factory` | `MeshBounds` | |
| `:resource-building` | `MeshBounds` | |
| `:resource-producer` | `MeshBounds` | |
| `:transport` | `MeshBounds` | |
| `:missile-platform` | `MeshBounds` | |
| `:missile` | `MeshBounds` | |
| `:missile-platform-fire-socket` | `AttachmentTransform` | |
| `:missile-platform-power-socket` | `AttachmentTransform` | |
| `:turret-power-socket` | `AttachmentTransform` | |
| `:generator-power-in-socket` | `AttachmentTransform` | |
| `:generator-power-out-socket` | `AttachmentTransform` | |
| `:relay-power-in-socket` | `AttachmentTransform` | |
| `:relay-power-out-socket` | `AttachmentTransform` | |
| `:points-factory-power-socket` | `AttachmentTransform` | |
| `:resource-building-power-socket` | `AttachmentTransform` | |
| `:resource-building-dock-socket` | `AttachmentTransform` | |
| `:fighter-launch-slots` | `geometry_transforms` | |
| `:fighter-fire-point-distance` | `float` | |
| `:turret-fire-point` | `native_vector_3f` | |
| `:spinner-fire-points` | `geometry_transforms` | |
| `:player-body` | `AttachmentTransform` | |
| `:player-left-socket` | `AttachmentTransform` | |
| `:player-middle-socket` | `AttachmentTransform` | |
| `:player-right-socket` | `AttachmentTransform` | |

## `tick`

| Member | Type | Enum values |
| --- | --- | --- |
| `:tick-rate` | `settings_frequency` | |
| `:time-scale` | `settings_positive_double` | |

## `ordnance`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-missile-speed` | `float` | |
| `:player-missile-lifetime` | `float` | |
| `:player-missile-radius` | `float` | |
| `:mine-radius` | `float` | |
| `:player-missile-damage` | `std::int32_t` | |
| `:mine-damage` | `std::int32_t` | |
| `:missile-health` | `std::int32_t` | |
| `:missile-speed` | `float` | |
| `:missile-lifetime` | `float` | |
| `:missile-damage` | `std::int32_t` | |
| `:missile-radius` | `float` | |
| `:platform-cooldown` | `float` | |
| `:platform-start-stagger` | `float` | |
| `:platform-turn-degrees-per-second` | `float` | |
| `:platform-aim-tolerance-degrees` | `float` | |
| `:platform-range` | `float` | |

## `economy`

| Member | Type | Enum values |
| --- | --- | --- |
| `:generator-connection-range` | `float` | |
| `:relay-connection-range` | `float` | |
| `:link-radius` | `float` | |
| `:turret-link-radius` | `float` | |
| `:production-period` | `float` | |
| `:transport-speed` | `float` | |
| `:transfer-range` | `float` | |
| `:deposit-collection-radius` | `float` | |
| `:link-damage-per-tick` | `std::int32_t` | |
| `:power-link-check-interval-ticks` | `std::uint32_t` | |
| `:building-guard-force` | `float` | |
| `:supplied-guard-force` | `float` | |
| `:power-income-attack-weight` | `float` | |
| `:power-weapon-attack-weight` | `float` | |
| `:factory-points` | `std::int32_t` | |
| `:pickup-points` | `std::int32_t` | |
| `:delivery-points` | `std::int32_t` | |
| `:hauler-capacity` | `std::uint32_t` | |
| `:hauler-mining-rate` | `float` | |
| `:deposit-delivery-points` | `std::int32_t` | |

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

## `repair-craft`

| Member | Type | Enum values |
| --- | --- | --- |
| `:health` | `settings_positive_health` | |
| `:speed` | `settings_nonnegative_float` | |
| `:repair-range` | `settings_nonnegative_float` | |
| `:repair-per-tick` | `settings_nonnegative_int` | |

## `turrets`

| Member | Type | Enum values |
| --- | --- | --- |
| `:detection-radius` | `float` | |
| `:beam` | `BeamWeaponSettings` | |
| `:beam-burst-seconds` | `settings_positive_float` | |
| `:beam-cooldown-seconds` | `settings_positive_float` | |
| `:target-refresh-frequency` | `settings_positive_float` | |
| `:laser` | `LaserWeaponSimConfig` | |
| `:max-health` | `settings_positive_health` | |

## `tube-spinners`

| Member | Type | Enum values |
| --- | --- | --- |
| `:yaw-rotation-speed-degrees` | `float` | |
| `:laser` | `LaserWeaponSimConfig` | |

## `collision-grid`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage-per-overlap-detection` | `settings_positive_int` | |
| `:level-size` | `native_vector_3f` | |
| `:cell-size` | `native_vector_3f` | |
| `:chunk-side` | `std::uint32_t` | |

## `influence-grid`

| Member | Type | Enum values |
| --- | --- | --- |
| `:level-size` | `native_vector_3f` | |
| `:cell-size` | `native_vector_3f` | |
| `:capital-minimum-spacing` | `float` | |
| `:capital-maximum-spacing` | `float` | |
| `:capital-speed` | `float` | |
| `:fighter-protection-ratio` | `float` | |
| `:loss-half-life-seconds` | `float` | |
| `:flank-loss-threshold` | `float` | |
| `:flank-minimum-exposure-reduction` | `float` | |
| `:flank-maximum-extra-distance` | `float` | |

## `aggression`

| Member | Type | Enum values |
| --- | --- | --- |
| `:half-life-seconds` | `settings_positive_double` | |
| `:half-saturation` | `settings_positive_double` | |

## `debug-window`

| Member | Type | Enum values |
| --- | --- | --- |
| `:influence-view-size-km` | `native_vector_3f` | |
| `:influence-slice-count` | `std::int32_t` | |

## `hud`

| Member | Type | Enum values |
| --- | --- | --- |
| `:player-status-update-period` | `hud_update_period` | |
| `:entity-count-update-period` | `hud_update_period` | |

## `presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:team-colours` | `TeamColours` | |
| `:sparks` | `SparkRenderer` | |
| `:debug` | `PresentationDebug` | |
| `:collision-grid` | `CollisionGridStyle` | |
| `:range-preview` | `RangePreviewStyle` | |
| `:player-ship` | `PlayerPresentation` | |
| `:laser-projectiles` | `LaserPresentation` | |
| `:fighters` | `FighterPresentation` | |
| `:repair-craft` | `RepairCraftPresentation` | |
| `:mine-blast` | `EnergyBomb` | |
| `:player-missile-blast` | `EnergyBomb` | |
| `:missile-blast` | `EnergyBomb` | |
| `:asteroid-spin-degrees-per-second` | `float` | |
| `:attack-beam` | `BeamPresentation` | |
| `:repair-beam` | `BeamPresentation` | |
| `:power-beam` | `BeamPresentation` | |
| `:turret-supply-beam` | `BeamPresentation` | |
| `:capital-ships` | `CapitalPresentation` | |
| `:turrets` | `TurretPresentation` | |
| `:entity-overlay` | `EntityOverlay` | |
| `:radar` | `Radar` | |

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

## `mesh-bounds`

| Member | Type | Enum values |
| --- | --- | --- |
| `:centre` | `native_vector_3f` | |
| `:half-extents` | `native_vector_3f` | |

## `attachment-transform`

| Member | Type | Enum values |
| --- | --- | --- |
| `:location` | `native_vector3d` | |
| `:rotation` | `geometry_quaternion` | |
| `:scale` | `native_vector3d` | |

## `laser`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage` | `std::int32_t` | |
| `:projectile-speed` | `settings_positive_float` | |
| `:max-distance` | `settings_positive_float` | |
| `:rounds-per-minute` | `settings_positive_float` | |

## `attack-distance-band`

| Member | Type | Enum values |
| --- | --- | --- |
| `:minimum-ratio` | `float` | |
| `:desired-ratio` | `float` | |
| `:maximum-ratio` | `float` | |

## `beam-weapon`

| Member | Type | Enum values |
| --- | --- | --- |
| `:damage-per-second` | `settings_nonnegative_float` | |
| `:max-distance` | `settings_nonnegative_float` | |

## `team-colours`

| Member | Type | Enum values |
| --- | --- | --- |
| `:white` | `native_vector_3f` | |
| `:red` | `native_vector_3f` | |
| `:green` | `native_vector_3f` | |
| `:blue` | `native_vector_3f` | |
| `:magenta` | `native_vector_3f` | |
| `:yellow` | `native_vector_3f` | |

## `spark-renderer`

| Member | Type | Enum values |
| --- | --- | --- |
| `:capacity` | `std::int32_t` | |
| `:maximum-draw-distance` | `float` | |
| `:acceleration` | `native_vector3d` | |
| `:minimum-thickness-pixels` | `float` | |
| `:maximum-thickness-pixels` | `float` | |
| `:maximum-length-pixels` | `float` | |

## `presentation-debug`

| Member | Type | Enum values |
| --- | --- | --- |
| `:fighter-debug-targets` | `bool` | |
| `:fighter-debug-locations` | `bool` | |
| `:turret-debug-targets` | `bool` | |
| `:turret-debug-entities` | `bool` | |
| `:show-deposit-collection-zones` | `bool` | |

## `collision-grid-style`

| Member | Type | Enum values |
| --- | --- | --- |
| `:line-colour` | `native_vector_3f` | |
| `:line-thickness` | `float` | |
| `:max-divisions-per-axis` | `std::int32_t` | |

## `range-preview-style`

| Member | Type | Enum values |
| --- | --- | --- |
| `:alpha` | `float` | |

## `player-ship-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:boost-effect-colour-intensity` | `float` | |
| `:engine-colour` | `native_vector_3f` | |
| `:space-dust` | `SpaceDust` | |
| `:death-bomb` | `EnergyBomb` | |

## `laser-projectiles-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:min-cull-distance` | `float` | |
| `:max-cull-distance` | `float` | |
| `:bolt-scale` | `float` | |
| `:bolt-brightness` | `float` | |
| `:impact-sparks` | `SparkBurst` | |

## `fighters-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-bomb` | `EnergyBomb` | |

## `repair-craft-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-bomb` | `EnergyBomb` | |

## `energy-bomb`

| Member | Type | Enum values |
| --- | --- | --- |
| `:radius` | `float` | |
| `:duration` | `float` | |
| `:outer-wave-multiplier` | `float` | |
| `:glare-strength` | `float` | |
| `:inner-size-multiplier` | `float` | |
| `:inner-expansion-speed` | `float` | |
| `:colour` | `native_vector_3f` | |
| `:intensity` | `float` | |

## `beam-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:radius` | `float` | |
| `:brightness` | `float` | |

## `capital-ships-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:n-small-explosions` | `std::int32_t` | |
| `:time-between-explosions` | `float` | |
| `:large-explosion-delay` | `float` | |
| `:small-death-bomb` | `EnergyBomb` | |
| `:main-death-bomb` | `EnergyBomb` | |
| `:proxy-arrow-size` | `float` | |

## `turrets-presentation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:death-bomb` | `EnergyBomb` | |
| `:death-effect-offset` | `native_vector3d` | |
| `:debug-status-text-offset` | `native_vector3d` | |

## `entity-overlay`

| Member | Type | Enum values |
| --- | --- | --- |
| `:maximum-range` | `float` | |
| `:bar-size-pixels` | `settings_vector2d` | |
| `:screen-offset-pixels` | `settings_vector2d` | |
| `:minimum-bar-scale` | `float` | |
| `:maximum-bar-scale` | `float` | |
| `:inset-pixels` | `float` | |
| `:maximum-inset-height-ratio` | `float` | |
| `:background-colour` | `settings_rgba` | |
| `:fill-colour` | `settings_rgba` | |
| `:soft-target` | `SoftTarget` | |

## `radar`

| Member | Type | Enum values |
| --- | --- | --- |
| `:combat-range` | `float` | |
| `:tactical-range` | `float` | |
| `:maximum-range` | `float` | |
| `:combat-display-radius` | `float` | |
| `:grid-opacity` | `float` | |
| `:core-cell-radius` | `float` | |
| `:combat-cell-radius` | `float` | |
| `:tactical-cell-radius` | `float` | |
| `:strategic-cell-radius` | `float` | |
| `:glyph-size-scale` | `float` | |

## `generation`

| Member | Type | Enum values |
| --- | --- | --- |
| `:star-count` | `native_int32` | |
| `:random-seed` | `native_int32` | |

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
| `:particle-count` | `std::int32_t` | |
| `:random-seed` | `std::int32_t` | |
| `:volume-dimensions` | `native_vector3d` | |
| `:particle-size` | `float` | |
| `:brightness` | `float` | |
| `:colour` | `native_vector_3f` | |
| `:minimum-visible-speed` | `float` | |
| `:full-visible-speed` | `float` | |
| `:streak-seconds` | `float` | |
| `:minimum-motion-pixels` | `float` | |
| `:full-motion-pixels` | `float` | |
| `:maximum-streak-pixels` | `float` | |
| `:volume-edge-fade-fraction` | `float` | |

## `spark-burst`

| Member | Type | Enum values |
| --- | --- | --- |
| `:count` | `std::int32_t` | |
| `:speed` | `settings_vector2d` | |
| `:lifetime` | `settings_vector2d` | |
| `:size` | `settings_vector2d` | |
| `:intensity` | `float` | |
| `:spread-angle-degrees` | `float` | |
| `:streak-time` | `float` | |

## `soft-target`

| Member | Type | Enum values |
| --- | --- | --- |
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
