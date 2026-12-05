(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define s (module-ref units 's))

(define logic-library (import-module "Libraries/logic.scm"))
(define destroy-all (module-ref logic-library 'destroy-all))
(define destroy-any (module-ref logic-library 'destroy-any))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))
(define named-capitals (module-ref (import-module "Libraries/formations.scm") 'named-capitals))

(define level-definition
  (let ((first-reserve-id 'red-capital-4)
        (first-reserve-time (q 75 s))
        (second-reserve-id 'red-capital-5)
        (second-reserve-time (q 150 s)))
    (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
      :relationships (team-relationships (enemies '(blue red)))
      :id 'counteroffensive-fleet-termination
      :title "Counteroffensive 04: Fleet Termination"
      :description "Destroy the enemy fleet and both reserve carriers before the operation expires."

      :unlock (list
        (level-completed 'counteroffensive-three-axes))

      :player 'player

      :logic (logic
      (win-race 'blue 'red
        (all-of
          (entity-kills-reached
            '(player blue-capital-0 blue-capital-1 blue-capital-2 blue-capital-3)
            6)
          (destroy-all
            (append
              '(red-capital-0 red-capital-1 red-capital-2 red-capital-3)
              (list first-reserve-id)
              (list second-reserve-id))))
        (any-of
          (destroy-any '(player))
          (level-delay (q 330 s)))))

      :entities (append
        (list
          (entity :id 'player :archetype 'player-fighter :team 'blue
            :position '(0 -95000 8000)
            :rotation '(0 90 0)))

        (named-capitals 'blue '(0 90 0)
          '((blue-capital-0 (-60000 -55000 -6000))
            (blue-capital-1 (-20000 -55000 2000))
            (blue-capital-2 (20000 -55000 -2000))
            (blue-capital-3 (60000 -55000 6000))))

        (named-capitals 'red '(0 -90 0)
          '((red-capital-0 (-75000 75000 8000))
            (red-capital-1 (-25000 75000 -3000))
            (red-capital-2 (25000 75000 3000))
            (red-capital-3 (75000 75000 -8000))))

        (list
          (entity :id first-reserve-id :archetype 'capital-ship :team 'red
            :position '(-35000 160000 8000)
            :rotation '(0 -90 0)
            :spawn-at first-reserve-time))

        (list
          (entity :id second-reserve-id :archetype 'capital-ship :team 'red
            :position '(35000 180000 -8000)
            :rotation '(0 -90 0)
            :spawn-at second-reserve-time))))))
