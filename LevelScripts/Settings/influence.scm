(export influence-settings)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define km (module-ref units 'km))
(define s (module-ref units 's))
(define m/s (module-ref units 'm/s))

(define influence-settings
  (settings :influence-grid (influence-grid
    :level-size (list (q 20 km) (q 20 km) (q 6 km))
    :cell-size (list (q 500 m) (q 500 m) (q 250 m))
    :capital-minimum-spacing (q 500 m)
    :capital-maximum-spacing (q 1 km)
    :capital-speed (q 50 m/s)
    :fighter-protection-ratio 0.5
    :loss-half-life-seconds (q 30 s)
    :flank-loss-threshold 3
    :flank-minimum-exposure-reduction 0.25
    :flank-maximum-extra-distance 0.5)))
