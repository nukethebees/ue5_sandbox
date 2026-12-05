(export turret-trial)

(define logic-library (import-module "Libraries/logic.scm"))
(define level-delay (module-ref logic-library 'level-delay))
(define win-race (module-ref logic-library 'win-race))
(define destroy-all (module-ref logic-library 'destroy-all))
(define power (import-module "Libraries/turret-power.scm"))
(define target-turrets (module-ref power 'target-turrets))
(define turret-ids (module-ref power 'turret-ids))
(define with-turret-power (module-ref power 'with-turret-power))

(define* (turret-trial number description player-position turret-positions
                      (time-limit #f) (par-time #f))
  (define (trial-id index)
    (string->symbol (format #f "turret-trial-~A" index)))
  (define turrets (target-turrets 'red '(0 -90 0) turret-positions))

  (apply level
    (append
      (list :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
            :id (trial-id number)
            :title (format #f "Turret Trial ~A" number)
            :description description
            :player 'player
            :relationships (team-relationships (enemies '(blue red)))
            :logic (logic
    (win-race 'blue 'red
              (destroy-all (turret-ids turrets))
              (apply any-of
                (append
                  (list (entity-destroyed 'player))
                  (if time-limit (list (level-delay time-limit)) '())))))
            :entities (with-turret-power (cons
              (entity :id 'player :archetype 'player-fighter :team 'blue
                :position player-position :rotation '(0 90 0))
              turrets)))
      (if (> number 0)
          (list :unlock (list (level-completed (trial-id (- number 1)))))
          '())
      (if par-time (list :par-time par-time) '()))))
