(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(import "Libraries/units.scm" q km minute)

(import "Libraries/logic.scm" level-delay win-race)

(import "defend_capital/editor-config.scm" scene)

(define level-definition
  (copy-with scene
    (:settings (copy-with game-settings
      (:collision-grid
        (:level-size (vector (q 20 km) (q 20 km) (q 5 km))))))
    (:logic (logic
      (win-race 'blue 'red
        (entity-destroyed 'capitalship-red2)
        (any-of
          (entity-destroyed 'capitalship-blue)
          (level-delay (q 1 minute))))))))
