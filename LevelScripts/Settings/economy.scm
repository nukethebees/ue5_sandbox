(export economy-settings)

(import "Libraries/units.scm" q cm m km s m/s)

(define economy-settings
  (economy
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
    :power-weapon-attack-weight 1))
