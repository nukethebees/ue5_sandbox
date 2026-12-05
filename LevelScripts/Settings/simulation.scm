(export simulation-settings)

(define common (import-module "Libraries/common.scm"))
(define k (module-ref common 'k))
(define M (module-ref common 'M))

(define player-cruise 30000)
(define default-laser-speed (* 3 player-cruise))
(define player-boost (* player-cruise 2))

(define fighter-speed (* player-cruise 0.9))

(define simulation-settings
  (settings
    :tick (tick
      :tick-rate 60
      :time-scale 1)
    :player-ship (player-ship
      :health 1000
      :laser-mode 'double
      :laser-trigger-mode 'full-auto
      :thrust-energy-max 1
      :cruise-speed player-cruise
      :boost-speed player-boost
      :brake-speed 1000
      :brake-deceleration 14000
      :emergency-brake-deceleration 32000
      :turn-rate 60
      :roll-level-delay 1
      :roll-level-rate 10
      :response-settling-time 3
      :response-damping-ratio 0.5
      :boost-energy-drain 0.25
      :brake-energy-drain 1/6
      :energy-recharge 1/7
      :pitch-angle-max 30
      :pitch-speed 3
      :yaw-angle-max 30
      :yaw-speed 3
      :turn-bank-angle-max 30
      :turn-bank-speed 2
      :laser (laser
        :damage 50
        :projectile-speed default-laser-speed
        :max-distance (k 40)
        :rounds-per-minute 400))
    :laser-projectiles (laser-projectiles
      :n-preallocated-instances 50000)
    :capital-ships (capital-ships
      :spawn-delay 5
      :max-health 5000)
    :fighters (fighters
      :max-live-auto-spawned-fighters 2000
      :fire-dot-product-threshold 0.95
      :speed fighter-speed
      :turn-speed-unitless 2
      :avoidance-clear-update-frequency 2
      :avoidance-update-frequency 5
      :avoidance-active-update-frequency 12
      :avoidance-immediate-update-frequency 30
      :avoidance-lookahead-time 1
      :avoidance-clearance-buffer 100
      :separation-radius 2000
      :separation-strength 1
      :steering-memory-duration 0.75
      :dense-traffic-neighbour-threshold 4
      :health 50
      :attack-retry-cooldown 0.15
      :los-check-buffer 100
      :laser (laser
        :damage 10
        :projectile-speed default-laser-speed
        :max-distance 40000
        :rounds-per-minute 181.81818))
    :repair-craft (repair-craft
      :health 100
      :speed 20000
      :repair-range 10000
      :repair-per-tick 5)
    :turrets (turrets
      :beam (beam-weapon :damage-per-second 60 :max-distance 40000)
      :detection-radius 50000
      :target-refresh-frequency 5
      :beam-burst-seconds 3
      :beam-cooldown-seconds 2
      :max-health 20
      :laser (laser
        :damage 5
        :projectile-speed default-laser-speed
        :max-distance 40000
        :rounds-per-minute 181.81818))
    :tube-spinners (tube-spinners
      :yaw-rotation-speed-degrees 66
      :laser (laser
        :damage 2
        :projectile-speed 10000
        :max-distance 10000
        :rounds-per-minute 200))
    :collision-grid (collision-grid
      :level-size '(2000000 2000000 100000)
      :cell-size '(5000 5000 20000)
      :damage-per-overlap-detection 50)))
