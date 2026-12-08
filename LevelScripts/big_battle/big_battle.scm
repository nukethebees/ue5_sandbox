(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define km (module-ref units 'km))

(define editor-config-module
  (import-module "big_battle/editor-config.scm"))
(define level-defaults-module
  (import-module "Settings/level-defaults.scm"))

(define scene
  (module-ref editor-config-module 'scene))

(define game-settings
  (module-ref level-defaults-module 'game-settings))

(define level-definition
  (copy-with scene
    :settings (merge-settings
      game-settings
      (level-ref scene :settings)
      (settings
        :collision-grid (collision-grid
          :level-size (list (q 50 km) (q 50 km) (q 5 km)))))

    :logic (logic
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
                    (change-points 'green 100))))))
