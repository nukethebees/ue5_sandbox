(export level-definition)

(import "econ-o-me/editor-config.scm" scene)
(import "Libraries/units.scm" q m km)
(import "Settings/level-defaults.scm" experimental-balance)

(define level-definition
  (copy-with scene
    (:settings (copy-with experimental-balance
      (:collision-grid
        (:cell-size (make-vector 3 (q 50 m)))
        (:level-size (make-vector 3 (q 100 km))))))))
