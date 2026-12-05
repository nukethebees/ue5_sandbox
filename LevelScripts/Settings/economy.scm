(export economy-settings)

(define economy-settings
  (settings :economy (economy
    :connection-range 100000
    :supply-range 40000
    :link-radius 1000
    :turret-link-radius 10
    :link-damage-per-tick 250
    :production-period 5
    :factory-points 5
    :transport-speed 10000
    :transfer-range 1500
    :pickup-points 1
    :delivery-points 3
    :building-guard-force 8
    :supplied-guard-force 2)))
