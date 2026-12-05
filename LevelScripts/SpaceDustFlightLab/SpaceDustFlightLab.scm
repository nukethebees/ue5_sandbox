(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define hour (module-ref units 'hour))

(define logic-library (import-module "Libraries/logic.scm"))
(define destroy-any (module-ref logic-library 'destroy-any))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))
(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :id 'space-dust-flight-lab
    :title "Space Dust Flight Lab"
    :description "A quiet player-flight lab for tuning velocity-driven space dust. A friendly capital ship provides an optional depth-occlusion reference."

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (level-delay (q 1 hour))
      (destroy-any '(player))))

    :entities (list
      (entity :id 'player :archetype 'player-fighter :team 'blue
        :position '(0 0 0))

      (entity :id 'occlusion-reference :archetype 'capital-ship :team 'blue
        :position '(50000 0 0)
        :rotation '(0 180 0)))))
