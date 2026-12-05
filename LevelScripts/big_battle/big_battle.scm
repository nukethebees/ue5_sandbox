(export level-definition)

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define editor-config-module 
  (import-module "big_battle/editor-config.scm"))
(define level-defaults-module 
  (import-module "Settings/level-defaults.scm"))

(define scene 
  (module-ref editor-config-module 'scene))

(define game-settings 
  (module-ref level-defaults-module 'game-settings))

(define common (import-module "Libraries/common.scm"))
(define k (module-ref common 'k))
(define M (module-ref common 'M))
(define battle-extent (list (M 10) (M 10) (M 10)))

(define level-definition
  (copy-with scene
    :relationships (team-relationships
      (enemies '(blue red) '(blue green) '(blue orange) '(blue white) '(blue yellow)
               '(red green) '(red orange) '(red white) '(red yellow)
               '(green orange) '(green white) '(green yellow)
               '(orange white) '(orange yellow) '(white yellow)))
    :entities (with-turret-power (level-ref scene :entities))
    :settings (merge-settings
      game-settings
      (level-ref scene :settings)
      (settings
        :tick (tick :time-scale 3)
        :collision-grid (collision-grid
          :level-size battle-extent)
        :influence-grid (influence-grid
          :level-size battle-extent
          :cell-size (list (k 100) (k 100) (k 200)))))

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
