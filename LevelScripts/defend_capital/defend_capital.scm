(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(import "Libraries/units.scm" q km minute)

(import "Libraries/logic.scm" level-delay win-race)
(import "Libraries/turret-power.scm" with-turret-power)

(import "defend_capital/editor-config.scm" scene)

(define level-definition
  (copy-with scene
    (:relationships (team-relationships (enemies '(blue red))))
    (:entities (with-turret-power (record-ref scene :entities)))
    (:settings (copy-with game-settings
      (:economy (:building-guard-force 0) (:supplied-guard-force 0))
      (:collision-grid
        (:level-size (vector (q 20 km) (q 20 km) (q 5 km))))))
    (:logic (logic
      (win-race 'blue 'red
        (entity-destroyed 'capitalship-red2)
        (any-of
          (entity-destroyed 'capitalship-blue)
          (level-delay (q 1 minute))))))))
