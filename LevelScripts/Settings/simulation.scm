(export simulation-settings)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define km (module-ref units 'km))
(define s (module-ref units 's))
(define ms (module-ref units 'ms))
(define m/s (module-ref units 'm/s))
(define m/s^2 (module-ref units 'm/s^2))
(define deg (module-ref units 'deg))
(define deg/s (module-ref units 'deg/s))
(define Hz (module-ref units 'Hz))
(define dps (module-ref units 'dps))
(define k (module-ref units 'k))

(define player-cruise (q 300 m/s))
(define default-laser-speed (* 3 player-cruise))
(define player-boost (* player-cruise 2))

(define fighter-speed (* player-cruise 0.9))

(define default-laser-damage 50)
(define player-laser-damage (* 10 default-laser-damage))
(define fighter-laser-damage (* 0.1 default-laser-damage))

(define turret-laser-damage (* 0.05 default-laser-damage))
(define turret-rpm 200)

(define simulation-settings
  (settings
    :tick (tick
      :tick-rate (q 60 Hz)
      :time-scale 1)
    :aggression (aggression
      :half-life-seconds (q 60 s)
      :half-saturation 800)
    :player-ship (player-ship
      :health 1000
      :laser-mode 'double
      :laser-trigger-mode 'full-auto
      :thrust-energy-max 1
      :cruise-speed player-cruise
      :boost-speed player-boost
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
        :projectile-speed default-laser-speed
        :max-distance (q 4 km)
        :rounds-per-minute 400))
    :laser-projectiles (laser-projectiles
      :n-preallocated-instances (q 50 k))
    :capital-ships (capital-ships
      :spawn-delay (q 5 s)
      :max-health 5000)
    :fighters (fighters
      :max-live-auto-spawned-fighters (q 2 k)
      :fire-dot-product-threshold 0.95
      :speed fighter-speed
      :turn-speed-unitless 2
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
        :projectile-speed default-laser-speed
        :max-distance (q 400 m)
        :rounds-per-minute 181.81818))
    :repair-craft (repair-craft
      :health 100
      :speed (q 200 m/s)
      :repair-range (q 100 m)
      :repair-per-tick 5)
    :turrets (turrets
      :beam (beam-weapon :damage-per-second (q 60 dps) :max-distance (q 1 km))
      :detection-radius (q 1200 m)
      :target-refresh-frequency (q 5 Hz)
      :beam-burst-seconds (q 3 s)
      :beam-cooldown-seconds (q 2 s)
      :max-health 20
      :laser (laser
        :damage 5
        :projectile-speed default-laser-speed
        :max-distance (q 400 m)
        :rounds-per-minute 181.81818))
    :tube-spinners (tube-spinners
      :yaw-rotation-speed-degrees (q 66 deg/s)
      :laser (laser
        :damage 2
        :projectile-speed (q 100 m/s)
        :max-distance (q 100 m)
        :rounds-per-minute turret-rpm))
    :collision-grid (collision-grid
      :level-size (list (q 20 km) (q 20 km) (q 1 km))
      :cell-size (list (q 50 m) (q 50 m) (q 200 m))
      :damage-per-overlap-detection 50)))
