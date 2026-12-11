(export game-settings experimental-balance)

(import "Settings/simulation.scm"
  default-tick default-player-ship default-laser-projectiles default-capital-ships default-fighters default-turrets default-collision-grid)
(import "Settings/presentation.scm"
  default-hud default-presentation default-starfield)
(import "Settings/entity-definitions.scm" shared-entity-definitions)
(import "Settings/entity-geometry.scm" (entity-geometry default-geometry))

(import "Settings/economy.scm" (economy-settings default-economy))
(import "Settings/ordnance.scm" (ordnance-settings default-ordnance))
(import "Settings/influence.scm" (influence-settings default-influence))
(import "Settings/debug-window.scm" (debug-window-settings default-debug-window))
(import "Libraries/units.scm" q m km m/s s dps)

(define game-settings
  (settings
    :entity-definitions shared-entity-definitions
    :entity-geometry default-geometry
    :tick default-tick
    :aggression (aggression)
    :economy default-economy
    :ordnance default-ordnance
    :influence-grid default-influence
    :debug-window default-debug-window
    :repair-craft (repair-craft)
    :player-ship default-player-ship
    :laser-projectiles default-laser-projectiles
    :capital-ships default-capital-ships
    :fighters default-fighters
    :turrets default-turrets
    :collision-grid default-collision-grid
    :hud default-hud
    :presentation default-presentation
    :starfield default-starfield))


(define experimental-balance
  (copy-with game-settings
    (:player-ship
      (:laser-mode 'double)
      (:cruise-speed (q 300 m/s))
      (:boost-speed (q 600 m/s))
      (:laser (:projectile-speed (q 900 m/s)) (:max-distance (q 4 km))))
    (:fighters
      (:speed (q 270 m/s))
      (:turn-speed-unitless 2)
      (:laser (:projectile-speed (q 900 m/s))))
    (:turrets
      (:detection-radius (q 1200 m))
      (:beam (beam-weapon :damage-per-second (q 60 dps) :max-distance (q 1 km)))
      (:beam-burst-seconds (q 3 s))
      (:beam-cooldown-seconds (q 2 s))
      (:laser (:projectile-speed (q 900 m/s))))))
