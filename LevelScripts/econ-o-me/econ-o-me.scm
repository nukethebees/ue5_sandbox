(export level-definition)
(define scene (module-ref (import-module "econ-o-me/editor-config.scm") 'scene))

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define km (module-ref units 'km))
(define battle-extent (list (q 100 km) (q 100 km) (q 100 km)))

(define game-settings
  (module-ref 
    (import-module "Settings/level-defaults.scm") 
    'game-settings))

(define level-definition
  (copy-with scene 
    :settings (merge-settings
      game-settings
      (level-ref scene :settings)
      (settings
        :collision-grid (collision-grid
          :cell-size (list (q 50 m) (q 50 m) (q 50 m))
          :level-size battle-extent)))))
