(export influence-settings)

(import "Libraries/units.scm" q m km s m/s)

(define influence-settings
  (influence-grid
    :level-size (vector (q 20 km) (q 20 km) (q 6 km))
    :cell-size (vector (q 500 m) (q 500 m) (q 250 m))
    :capital-minimum-spacing (q 500 m)
    :capital-maximum-spacing (q 1 km)
    :capital-speed (q 50 m/s)
    :fighter-protection-ratio 0.5
    :loss-half-life-seconds (q 30 s)
    :flank-loss-threshold 3
    :flank-minimum-exposure-reduction 0.25
    :flank-maximum-extra-distance 0.5))
