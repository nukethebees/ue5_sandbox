(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define s (module-ref units 's))

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define logic-library (import-module "Libraries/logic.scm"))
(define destroy-all (module-ref logic-library 'destroy-all))
(define destroy-any (module-ref logic-library 'destroy-any))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))
(define formations (import-module "Libraries/formations.scm"))
(define entities-at (module-ref formations 'entities-at))
(define named-capitals (module-ref formations 'named-capitals))

(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue red)))
    :id 'evaluation-break-the-spear
    :title "Evaluation 01: Break the Spear"
    :description "Destroy the enemy flagship while keeping the task group alive for 150 seconds."

    :unlock (list
      (level-completed 'counteroffensive-fleet-termination))

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (all-of
        (level-delay (q 150 s))
        (destroy-all '(red-flagship)))
      (any-of
        (destroy-any
          '(player blue-capital-0 blue-capital-1))
        (level-delay (q 150 s)))))

    :entities (with-turret-power (append
      (list
        (entity :id 'player :archetype 'player-fighter :team 'blue
          :position '(0 -95000 8000)
          :rotation '(0 90 0)))

      (named-capitals 'blue '(0 90 0)
        '((blue-capital-0 (-35000 -50000 -4000))
          (blue-capital-1 (35000 -50000 4000))))

      (entities-at 'static-turret 'blue '(0 90 0)
        '((-85000 -20000 0)
          (85000 -20000 0)))

      (list
        (entity :id 'red-flagship :archetype 'capital-ship :team 'red
          :position '(0 115000 5000)
          :rotation '(0 -90 0)))

      (entities-at 'capital-ship 'red '(0 -90 0)
        '((-70000 95000 -5000)
          (70000 95000 -5000)))

      (list
        (entity :archetype 'capital-ship :team 'red
          :position '(0 165000 -5000)
          :rotation '(0 -90 0)
          :spawn-at (q 75 s)))))))
