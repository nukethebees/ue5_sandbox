(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define s (module-ref units 's))

(define logic-library (import-module "Libraries/logic.scm"))
(define destroy-any (module-ref logic-library 'destroy-any))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))
(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue red)))
    :id 'evaluation-lone-screen
    :title "Evaluation 03: Lone Screen"
    :description "Survive alone through repeated enemy fighter launches for two minutes."

    :unlock (list
      (level-completed 'evaluation-distributed-defence))

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (level-delay (q 120 s))
      (destroy-any '(player))))

    :entities (list
      (entity :id 'player :archetype 'player-fighter :team 'blue
        :position '(0 -120000 0)
        :rotation '(0 90 0))

      (entity :archetype 'capital-ship :team 'red
        :position '(0 130000 0)
        :rotation '(0 -90 0))

      (entity :archetype 'capital-ship :team 'red
        :position '(-85000 175000 6000)
        :rotation '(0 -90 0)
        :spawn-at (q 35 s))

      (entity :archetype 'capital-ship :team 'red
        :position '(85000 175000 -6000)
        :rotation '(0 -90 0)
        :spawn-at (q 75 s)))))
