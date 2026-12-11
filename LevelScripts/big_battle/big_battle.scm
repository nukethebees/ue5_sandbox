(export level-definition)

(import "Libraries/units.scm" q km m)

(import "big_battle/editor-config.scm" scene)
(import "big_battle/economy.scm" battle-economy)
(import "Settings/level-defaults.scm" experimental-balance)

(define battle-extent (vector (q 100 km) (q 100 km) (q 100 km)))

(define level-definition
  (copy-with scene
    (:description "Four fleets fight over the flagships. A shared Royal Jelly deposit supplies the four factions' trade outposts.")
    (:relationships (team-relationships
      (enemies '(blue red) '(blue green) '(blue magenta) '(blue white) '(blue yellow)
               '(red green) '(red magenta) '(red white) '(red yellow)
               '(green magenta) '(green white) '(green yellow)
               '(magenta white) '(magenta yellow) '(white yellow))))
    (:entities (append (record-ref scene :entities) battle-economy))
    (:settings (copy-with experimental-balance
      (:collision-grid (:level-size battle-extent)
        (:cell-size (vector (q 50 m) (q 50 m) (q 50 m))))
      (:influence-grid (:level-size battle-extent)
        (:cell-size (vector (q 1 km) (q 1 km) (q 2 km))))))
    (:logic (logic
      (define blue-flagship-destroyed
        (entity-destroyed 'capitalship-blue-0))
      (define magenta-flagship-destroyed
        (entity-destroyed 'capitalship-magenta-0))
      (define green-flagship-destroyed
        (entity-destroyed 'capitalship-green-0))
      (define red-flagship-destroyed
        (entity-destroyed 'capitalship-red-0))

      (on :when blue-flagship-destroyed
          :do (list (change-points 'magenta 100)
                    (change-points 'green 100)
                    (change-points 'red 100)))
      (on :when magenta-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'green 100)
                    (change-points 'red 100)))
      (on :when green-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'magenta 100)
                    (change-points 'red 100)))
      (on :when red-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'magenta 100)
                    (change-points 'green 100)))))))
