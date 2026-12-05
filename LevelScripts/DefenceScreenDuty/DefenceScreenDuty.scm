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
    :id 'defence-screen-duty
    :title "Defence 01: Screen Duty"
    :description "Keep the assigned capital ship operational until the enemy attack window closes."

    :unlock (list
      (level-completed 'strike-reserve-breakthrough))

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (level-delay (q 75 s))
      (destroy-any '(player blue-capital))))

    :entities (list
      (entity :id 'player :archetype 'player-fighter :team 'blue
        :position '(0 -95000 8000)
        :rotation '(0 90 0))

      (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
        :position '(0 -50000 0)
        :rotation '(0 90 0))

      (entity :id 'red-capital :archetype 'capital-ship :team 'red
        :position '(0 70000 0)
        :rotation '(0 -90 0)))))
