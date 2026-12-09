(export level-definition)

(import "Libraries/units.scm" q km)

(import "big_battle/editor-config.scm" scene)
(import "Settings/level-defaults.scm" game-settings)

(define level-definition
  (copy-with scene
    (:settings (copy-with game-settings
      (:collision-grid
        (:level-size (vector (q 50 km) (q 50 km) (q 5 km))))))
    (:logic (logic
      (define blue-flagship-destroyed
        (entity-destroyed 'capitalship-blue-0))
      (define magenta-flagship-destroyed
        (entity-destroyed 'capitalship-magenta-0))
      (define green-flagship-destroyed
        (entity-destroyed 'capitalship-green-0))
      (define red-flagship-destroyed
        (entity-destroyed 'capitalship-red-0))

      (on :when blue-flagship-destroyed
          :do (list (change-points 'magenta 100)
                    (change-points 'green 100)
                    (change-points 'red 100)))
      (on :when magenta-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'green 100)
                    (change-points 'red 100)))
      (on :when green-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'magenta 100)
                    (change-points 'red 100)))
      (on :when red-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'magenta 100)
                    (change-points 'green 100)))))))
