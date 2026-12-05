(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define s (module-ref units 's))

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
    :id 'defence-last-anchorage
    :title "Defence 04: Last Anchorage"
    :description "Hold the fleet anchorage against three carriers and a delayed reserve formation."

    :unlock (list
      (level-completed 'defence-dual-custody))

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (level-delay (q 150 s))
      (destroy-any
        '(player blue-capital-0 blue-capital-1))))

    :entities (with-turret-power (append
      (list
        (entity :id 'player :archetype 'player-fighter :team 'blue
          :position '(0 -95000 8000)
          :rotation '(0 90 0)))

      (named-capitals 'blue '(0 90 0)
        '((blue-capital-0 (-30000 -50000 -4000))
          (blue-capital-1 (30000 -50000 4000))))

      (entities-at 'static-turret 'blue '(0 90 0)
        '((-45000 -38000 -2500)
          (-30000 -36000 2500)
          (-15000 -38000 -2500)
          (15000 -38000 2500)
          (30000 -36000 -2500)
          (45000 -38000 2500)))

      (entities-at 'capital-ship 'red '(0 -90 0)
        '((-55000 70000 6000)
          (0 70000 0)
          (55000 70000 -6000)))

      (list
        (entity :archetype 'capital-ship :team 'red
          :position '(-25000 150000 8000)
          :rotation '(0 -90 0)
          :spawn-at (q 75 s)))))))
