(export level-definition)

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))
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
(define km (module-ref units 'km))
(define battle-extent (list (q 100 km) (q 100 km) (q 100 km)))

(define level-definition
  (copy-with scene
    :description "Four fleets contest the flagships while haulers earn points. Look for honey and pollen near each fleet, and wax and royal jelly at its outer outpost."
    :relationships (team-relationships
      (enemies '(blue red) '(blue green) '(blue orange) '(blue white) '(blue yellow)
               '(red green) '(red orange) '(red white) '(red yellow)
               '(green orange) '(green white) '(green yellow)
               '(orange white) '(orange yellow) '(white yellow)))
    :entities (append (with-turret-power (level-ref scene :entities)) battle-economy)
    :settings (merge-settings
      game-settings
      (level-ref scene :settings)
      (settings
        :tick (tick :time-scale 5)
        :collision-grid (collision-grid
          :level-size battle-extent)
        :influence-grid (influence-grid
          :level-size battle-extent
          :cell-size (list (q 1 km) (q 1 km) (q 2 km)))))

    :logic (logic
      (define blue-flagship-destroyed 
        (entity-destroyed 'capitalship-blue-0))
      (define orange-flagship-destroyed 
        (entity-destroyed 'capitalship-orange-0))
      (define green-flagship-destroyed 
        (entity-destroyed 'capitalship-green-0))
      (define red-flagship-destroyed 
        (entity-destroyed 'capitalship-red-0))

      (on :when blue-flagship-destroyed
          :do (list (change-points 'orange 100)
                    (change-points 'green 100)
                    (change-points 'red 100)))
      (on :when orange-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'green 100)
                    (change-points 'red 100)))
      (on :when green-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'orange 100)
                    (change-points 'red 100)))
      (on :when red-flagship-destroyed
          :do (list (change-points 'blue 100)
                    (change-points 'orange 100)
                    (change-points 'green 100))))))
