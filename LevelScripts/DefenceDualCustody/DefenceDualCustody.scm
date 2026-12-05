(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define minute (module-ref units 'minute))

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define logic-library (import-module "Libraries/logic.scm"))
(define destroy-any (module-ref logic-library 'destroy-any))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))
(define formations (import-module "Libraries/formations.scm"))
(define entities-at (module-ref formations 'entities-at))
(define named-capitals (module-ref formations 'named-capitals))

(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue red)))
    :id 'defence-dual-custody
    :title "Defence 03: Dual Custody"
    :description "Maintain two capital ships through the initial assault and a reserve carrier arrival."

    :unlock (list
      (level-completed 'defence-pincer-watch))

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (level-delay (q 2 minute))
      (destroy-any
        '(player blue-capital-0 blue-capital-1))))

    :entities (with-turret-power (append
      (list
        (entity :id 'player :archetype 'player-fighter :team 'blue
          :position '(0 -95000 8000)
          :rotation '(0 90 0)))

      (named-capitals 'blue '(0 90 0)
        '((blue-capital-0 (-25000 -50000 -4000))
          (blue-capital-1 (25000 -50000 4000))))

      (entities-at 'static-turret 'blue '(0 90 0)
        '((-32000 -38000 -2000)
          (-18000 -38000 2000)
          (18000 -38000 -2000)
          (32000 -38000 2000)))

      (entities-at 'capital-ship 'red '(0 -90 0)
        '((-30000 70000 4000)
          (30000 70000 -4000)))

      (list
        (entity :archetype 'capital-ship :team 'red
          :position '(0 150000 8000)
          :rotation '(0 -90 0)
          :spawn-at (q 1 minute)))))))
