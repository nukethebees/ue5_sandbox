(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define km (module-ref units 'km))
(define minute (module-ref units 'minute))

(define logic-library (import-module "Libraries/logic.scm"))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))

(define scene (module-ref (import-module "defend_capital/editor-config.scm") 'scene))

(define level-definition
  (copy-with scene
    :settings (merge-settings
      (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
      (level-ref scene :settings)
      (settings
        :collision-grid (collision-grid
          :level-size (list (q 20 km) (q 20 km) (q 5 km)))))

    :logic (logic
      (win-race 'blue 'red
        (entity-destroyed 'capitalship-red2)
        (any-of
          (entity-destroyed 'capitalship-blue)
          (level-delay (q 1 minute)))))))
