(export economy-settings)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define cm (module-ref units 'cm))
(define m (module-ref units 'm))
(define km (module-ref units 'km))
(define s (module-ref units 's))
(define m/s (module-ref units 'm/s))

(define economy-settings
  (settings :economy (economy
    :connection-range (q 1 km)
    :generator-supply-range (q 2.5 km)
    :relay-supply-range (q 1 km)
    :link-radius (q 10 m)
    :turret-link-radius (q 10 cm)
    :link-damage-per-tick 250
    :production-period (q 5 s)
    :factory-points 5
    :transport-speed (q 100 m/s)
    :transfer-range (q 15 m)
    :pickup-points 1
    :delivery-points 3
    :building-guard-force 8
    :supplied-guard-force 2)))
