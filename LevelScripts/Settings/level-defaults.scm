(import "Libraries/constructors.scm" settings)
(export game-settings)

(import "Settings/simulation.scm"
  default-entity-limits default-mines default-missiles
  default-tick default-player-ship default-laser-projectiles default-capital-ships default-fighters default-turrets default-collision-grid)
(import "Settings/presentation.scm"
  default-hud default-presentation default-starfield)
(import "Settings/entity-definitions.scm" shared-entity-definitions)
(import "Settings/entity-geometry.scm" (entity-geometry default-geometry))

(define game-settings
  (settings
    :entity-definitions shared-entity-definitions
    :entity-geometry default-geometry
    :entity-limits default-entity-limits
    :tick default-tick
    :player-ship default-player-ship
    :laser-projectiles default-laser-projectiles
    :mines default-mines
    :missiles default-missiles
    :capital-ships default-capital-ships
    :fighters default-fighters
    :turrets default-turrets
    :collision-grid default-collision-grid
    :hud default-hud
    :presentation default-presentation
    :starfield default-starfield))
