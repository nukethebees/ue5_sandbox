(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define km (module-ref units 'km))
(define s (module-ref units 's))

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define logic-library (import-module "Libraries/logic.scm"))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))

(define scene (module-ref (import-module "defend_capital/editor-config.scm") 'scene))

(define level-definition
  (copy-with scene
    :relationships (team-relationships (enemies '(blue red)))
    :entities (with-turret-power (level-ref scene :entities))
    :settings (merge-settings
      (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
      (level-ref scene :settings)
      (settings
        ;; Commit the carrier's first wing to the flagship objective.
        :economy (economy :building-guard-force 0 :supplied-guard-force 0)
        :collision-grid (collision-grid
          :level-size (list (q 20 km) (q 20 km) (q 5 km)))))

    :logic (logic
      (win-race 'blue 'red
        (entity-destroyed 'capitalship-red2)
        (any-of
          (entity-destroyed 'capitalship-blue)
          (level-delay (q 60 s)))))))
