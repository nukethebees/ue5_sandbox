(import "Libraries/constructors.scm" level entity)
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(define level-definition
  (level :settings game-settings
    :id 'startup-smoke-test
    :title "Startup Smoke Test"
    :player 'player
    :entities (list
      (entity :id 'player :archetype 'player-fighter :team 'blue
        :position #(0 0 0)))))
