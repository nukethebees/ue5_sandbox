(import "FighterSwarmBenchmark/swarm.scm" grid-wing)
(import "Libraries/constructors.scm" camera entity level)
(import "Libraries/logic.scm" logic on entity-destroyed change-points)
(import "Libraries/records.scm" copy-with)
(import "Libraries/units.scm" q km m minute)
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(define wing-size #(40 10 5))
(define fighters
  (append (grid-wing 'blue #(0 90 0) (vector 0 (q -825 m) 0) wing-size)
          (grid-wing 'red #(0 -90 0) (vector 0 (q 825 m) 0) wing-size)))

(define capitals
  (list (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
                :position (vector 0 (q -1800 m) 0) :rotation #(0 90 0)
                :initial-spawn-delay (q 1 minute))
        (entity :id 'red-capital :archetype 'capital-ship :team 'red
                :position (vector 0 (q 1800 m) 0) :rotation #(0 -90 0)
                :initial-spawn-delay (q 1 minute))))

(define level-definition
  (level :id 'fighter-attack-benchmark :title "4,000 Fighter Capital Attack"
    :settings (copy-with game-settings
                (:fighters (:max-live-auto-spawned-fighters (length fighters))
                           (:health 1073741823)))
    :camera (camera :target-entity-ids '(blue-capital red-capital)
                    :distance (q 6 km) :offset-direction #(-1 -1 0.7))
    :entities (append capitals fighters)
    :logic (logic
      (on :when (entity-destroyed 'red-capital) :do (list (change-points 'blue 100)))
      (on :when (entity-destroyed 'blue-capital) :do (list (change-points 'red 100))))))
