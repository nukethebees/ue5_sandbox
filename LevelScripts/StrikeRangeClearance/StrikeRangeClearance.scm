(export level-definition)

(define power (import-module "Libraries/turret-power.scm"))
(define with-turret-power (module-ref power 'with-turret-power))
(define target-turrets (module-ref power 'target-turrets))
(define turret-ids (module-ref power 'turret-ids))

(define logic-library (import-module "Libraries/logic.scm"))
(define destroy-any (module-ref logic-library 'destroy-any))
(define win-race (module-ref logic-library 'win-race))
(define destroy-all (module-ref logic-library 'destroy-all))

(define turrets
  (target-turrets 'red '(0 -90 0)
    '((-6000 15000 -1500)
      (0 15000 1500)
      (6000 15000 -1500))))

(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue red)))
    :id 'strike-range-clearance
    :title "Strike 01: Range Clearance"
    :description "Eliminate an isolated three-turret battery and return to operational control."

    :player 'player

    :logic (logic
      (win-race 'blue 'red
      (destroy-all (turret-ids turrets))
      (destroy-any '(player))))

    :entities (with-turret-power (cons
      (entity :id 'player :archetype 'player-fighter :team 'blue
        :position '(0 -75000 1000)
        :rotation '(0 90 0))

      turrets))))
