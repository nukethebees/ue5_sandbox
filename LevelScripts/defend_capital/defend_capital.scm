(export level-definition)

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
          :level-size '(2000000 2000000 500000))))

    :logic (logic
      (win-race 'blue 'red
        (entity-destroyed 'capitalship-red2)
        (any-of
          (entity-destroyed 'capitalship-blue)
          (level-delay 60))))))
