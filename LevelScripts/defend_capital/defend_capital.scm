(import "Libraries/records.scm" copy-with)
(import "Libraries/logic.scm" logic win-race entity-destroyed any-of level-delay)
(export level-definition)

(import "Libraries/units.scm" q km minute)


(import "defend_capital/editor-config.scm" scene)

(define level-definition
  (copy-with scene
    (:settings
      (:collision-grid
        (:level-size (vector (q 20 km) (q 20 km) (q 5 km)))))
    (:logic (logic
      (win-race 'blue 'red
        (entity-destroyed 'capitalship-red2)
        (any-of
          (entity-destroyed 'capitalship-blue)
          (level-delay (q 1 minute))))))))
