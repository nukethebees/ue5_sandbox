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
    :generator-connection-range (q 2.5 km)
    :relay-connection-range (q 1 km)
    :link-radius (q 10 m)
    :turret-link-radius (q 10 cm)
    :link-damage-per-tick 250
    :power-link-check-interval-ticks 3
    :production-period (q 5 s)
    :factory-points 5
    :transport-speed (q 100 m/s)
    :transfer-range (q 15 m)
    :deposit-collection-radius (q 250 m)
    :pickup-points 1
    :delivery-points 3
    :hauler-capacity 10
    :hauler-mining-rate 1 ; Units per simulation second at a deposit.
    :deposit-delivery-points 100 ; Per unit delivered.
    :building-guard-force 8
    :supplied-guard-force 2
    :power-income-attack-weight 0.1
    :power-weapon-attack-weight 1)))
