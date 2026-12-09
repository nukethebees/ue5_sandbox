(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(import "Libraries/units.scm" q s)

(import "Libraries/logic.scm" destroy-any level-delay win-race)
(define level-definition
  (level :settings game-settings
    :id 'dev-three-second-failure
    :title "Dev: Three-Second Failure"
    :description "Development-only level that guarantees a timeout after three seconds."

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (entity-kills-reached '(player) 1)
      (any-of
        (destroy-any '(player))
        (level-delay (q 3 s)))))

    :entities (list
      (entity :id 'player :archetype 'player-fighter :team 'blue
        :position #(0 0 0)))))
