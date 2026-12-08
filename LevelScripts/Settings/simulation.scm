(export simulation-settings)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define Hz (module-ref units 'Hz))
(define m/s (module-ref units 'm/s))
(define m/s^2 (module-ref units 'm/s^2))
(define deg/s (module-ref units 'deg/s))
(define s (module-ref units 's))
(define deg (module-ref units 'deg))
(define km (module-ref units 'km))
(define ms (module-ref units 'ms))
(define m (module-ref units 'm))

(define simulation-settings
  (settings
    :tick (tick
      :tick-rate (q 60 Hz)
      :time-scale 1)
    :player-ship (player-ship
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
        :fire-cooldown (q 150 ms)))
    :laser-projectiles (laser-projectiles
      :n-preallocated-instances 50000)
    :capital-ships (capital-ships
      :spawn-delay (q 5 s)
      :max-health 5000)
    :fighters (fighters
      :max-live-auto-spawned-fighters 2000
      :fire-dot-product-threshold 0.95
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
        :fire-cooldown (q 330 ms)))
    :turrets (turrets
      :detection-radius (q 500 m)
      :target-refresh-frequency (q 5 Hz)
      :max-health 20
      :laser (laser
        :damage 5
        :projectile-speed (q 150 m/s)
        :max-distance (q 400 m)
        :fire-cooldown (q 330 ms)))
    :collision-grid (collision-grid
      :level-size (list (q 20 km) (q 20 km) (q 1 km))
      :cell-size (list (q 50 m) (q 50 m) (q 200 m))
      :damage-per-overlap-detection 50)))
