(import "Libraries/constructors.scm" entity-limits mines explosion missiles tick player-ship laser
  laser-sim-config capital-ship-sim-config fighters attack-distance-band-value turrets overlap-response-config)
(export default-entity-limits default-tick default-player-ship default-laser-projectiles default-capital-ships default-fighters default-turrets default-collision-grid default-mines default-missiles)

(import "Libraries/units.scm" q Hz m/s m/s^2 deg/s s deg km ms m)

(define default-entity-limits
  (entity-limits
    :turrets 200000
    :capital-ships 200000
    :fighters 200000
    :mines 200000
    :missiles 200000))

(define default-mines
  (mines :explosion (explosion :damage 250 :radius (q 50 m))))

(define default-missiles
  (missiles
    :explosion (explosion :damage 250 :radius (q 30 m))
    :projectile-speed (q 500 m/s)
    :lifetime (q 120 s)
    :fire-cooldown (q 1 s)))

(define default-tick
  (tick
    :tick-rate (q 60 Hz)
    :time-scale 1))

(define default-player-ship
  (player-ship
    :health 1000
    :laser-mode 'single
    :laser-trigger-mode 'full-auto
    :thrust-energy-max 1
    :cruise-speed (q 150 m/s)
    :boost-speed (q 300 m/s)
    :brake-speed (q 10 m/s)
    :brake-deceleration (q 140 m/s^2)
    :emergency-brake-deceleration (q 320 m/s^2)
    :turn-rate (q 60 deg/s)
    :roll-level-delay (q 1 s)
    :roll-level-rate (q 10 deg/s)
    :response-settling-time (q 3 s)
    :response-damping-ratio 0.5
    :boost-energy-drain 0.25
    :brake-energy-drain 1/6
    :energy-recharge 1/7
    :pitch-angle-max (q 30 deg)
    :pitch-speed 3
    :yaw-angle-max (q 30 deg)
    :yaw-speed 3
    :turn-bank-angle-max (q 30 deg)
    :turn-bank-speed 2
    :laser (laser
      :damage 50
      :projectile-speed (q 400 m/s)
      :max-distance (q 1 km)
      :fire-cooldown (q 150 ms))))

(define default-laser-projectiles
  (laser-sim-config
    :n-preallocated-instances 50000))

(define default-capital-ships
  (capital-ship-sim-config
    :spawn-delay (q 5 s)
    :max-health 5000))

(define default-fighters
  (fighters
    :max-live-auto-spawned-fighters 2000
    :fire-dot-product-threshold 0.95
    :attack-distance-band (attack-distance-band-value
      :minimum-ratio 0.4 :desired-ratio 0.5 :maximum-ratio 0.6)
    :speed (q 45 m/s)
    :turn-speed-unitless 1
    :avoidance-clear-update-frequency (q 2 Hz)
    :avoidance-update-frequency (q 5 Hz)
    :avoidance-active-update-frequency (q 12 Hz)
    :avoidance-immediate-update-frequency (q 30 Hz)
    :avoidance-lookahead-time (q 1 s)
    :avoidance-clearance-buffer (q 1 m)
    :separation-radius (q 20 m)
    :separation-strength 1
    :steering-memory-duration (q 750 ms)
    :dense-traffic-neighbour-threshold 4
    :health 50
    :attack-retry-cooldown (q 150 ms)
    :los-check-buffer (q 1 m)
    :laser (laser
      :damage 10
      :projectile-speed (q 100 m/s)
      :max-distance (q 400 m)
      :fire-cooldown (q 330 ms))))

(define default-turrets
  (turrets
    :detection-radius (q 500 m)
    :target-refresh-frequency (q 5 Hz)
    :max-health 20
    :laser (laser
      :damage 5
      :projectile-speed (q 150 m/s)
      :max-distance (q 400 m)
      :fire-cooldown (q 330 ms))))

(define default-collision-grid
  (overlap-response-config
    :level-size (vector (q 20 km) (q 20 km) (q 1 km))
    :cell-size (vector (q 50 m) (q 50 m) (q 200 m))
    :damage-per-overlap-detection 50))
