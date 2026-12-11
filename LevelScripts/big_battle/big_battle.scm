(export level-definition)

(define battle-economy
  (module-ref (import-module "big_battle/economy.scm") 'battle-economy))

(define editor-config-module 
  (import-module "big_battle/editor-config.scm"))
(define level-defaults-module 
  (import-module "Settings/level-defaults.scm"))

(define scene 
  (module-ref editor-config-module 'scene))

(define game-settings 
  (module-ref level-defaults-module 'game-settings))

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define km (module-ref units 'km))
(define battle-extent (list (q 100 km) (q 100 km) (q 100 km)))

(define level-definition
  (copy-with scene
    :description "Four fleets fight over the flagships. A shared Royal Jelly deposit supplies the four factions' trade outposts."
    :relationships (team-relationships
      (enemies 
        '(blue red) 
        '(blue green) 
        '(blue magenta) 
        '(blue white) 
        '(blue yellow)
        '(red green) 
        '(red magenta) 
        '(red white) 
        '(red yellow)
        '(green magenta) 
        '(green white) 
        '(green yellow)
        '(magenta white) 
        '(magenta yellow) 
        '(white yellow)))
    :entities (append (level-ref scene :entities) battle-economy)
    :settings (merge-settings
      game-settings
      (level-ref scene :settings)
      (settings
        :tick (tick :time-scale 1)
        :collision-grid (collision-grid
          :cell-size (list (q 50 m) (q 50 m) (q 50 m))
          :level-size battle-extent)
        :influence-grid (influence-grid
          :level-size battle-extent
          :cell-size (list (q 1 km) (q 1 km) (q 2 km)))))

    :logic (logic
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
                    (change-points 'green 100))))))
