(export default-hud default-presentation default-starfield)

(import "Libraries/units.scm" q ms m km m/s^2 cm m/s s deg/s)

(define default-hud
  (hud
    :player-status-update-period (q 250 ms)
    :entity-count-update-period (q 250 ms)))

(define default-presentation
  (presentation
    :team-colours (team-colours
      :white (colour "#FFFFFF")
      :red (colour "#FF0000")
      :green (colour "#00FF00")
      :blue (colour "#0000FF")
      :magenta (colour "#FF00FF")
      :yellow (colour "#FFFF00"))
    :aiming-cursor (aiming-cursor :near-distance (q 30 m) :far-distance (q 60 m))
    :collision-visualization (collision-visualization
      :line-colour (colour "#00FFFF")
      :line-thickness 1)
    :gpu-sparks (gpu-sparks
      :capacity 100000
      :maximum-draw-distance (q 2 km)
      :acceleration (vector 0 0 (q -9.8 m/s^2))
      :minimum-thickness-pixels 0.75
      :maximum-thickness-pixels 12
      :maximum-length-pixels 128)
    :fighter-debug-targets #f
    :fighter-debug-locations #f
    :turret-debug-targets #f
    :turret-debug-entities #f
    :player-ship (player-ship-presentation
      :engine-colour (colour "#0000FF")
      :space-dust (space-dust
        :particle-count 96
        :random-seed 1337
        :volume-dimensions (vector (q 160 m) (q 120 m) (q 80 m))
        :particle-size (q 8 cm)
        :brightness 0.35
        :colour (colour "#EAF3FF")
        :minimum-visible-speed (q 1 m/s)
        :full-visible-speed (q 20 m/s)
        :streak-seconds (q 12.5 ms)
        :minimum-motion-pixels 0.75
        :full-motion-pixels 4
        :maximum-streak-pixels 24
        :volume-edge-fade-fraction 0.15)
      :boost-effect-colour-intensity 75
      :death-bomb (energy-bomb :radius (q 25 m) :duration (q 1.2 s) :colour #(0.18116424 0.65140564 1)
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
    :laser-projectiles (laser-projectiles-presentation
      :impact-sparks (impact-sparks
        :count 16
        :speed (spark-range :min (q 30 m/s) :max (q 100 m/s))
        :lifetime (spark-range :min (q 80 ms) :max (q 250 ms))
        :size (spark-range :min (q 4 cm) :max (q 12 cm))
        :intensity 20
        :spread-angle-degrees 90
        :streak-time (q 25 ms))
      :min-cull-distance 0
      :max-cull-distance (q 500 m))
    :turrets (turrets-presentation
      :debug-status-text-offset (vector 0 0 (q 5 m))
      :death-effect-offset (vector 0 0 (q 5 m))
      :death-bomb (energy-bomb :radius (q 20 m) :duration (q 1 s) :colour #(0.18116424 0.65140564 1)
                               :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
    :fighters (fighters-presentation
      :death-bomb (energy-bomb :radius (q 24 m) :duration (q 800 ms) :colour #(0.18116424 0.65140564 1)
                               :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
    :repair-craft (repair-craft-presentation
      :death-bomb (energy-bomb :radius (q 16 m) :duration (q 1 s) :colour #(0.18116424 0.65140564 1)
                               :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
    :mine-blast (energy-bomb :duration (q 600 ms) :colour #(1 0.23074005 0.046665086)
                             :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
    :player-missile-blast (energy-bomb :duration (q 1.2 s) :colour #(0.18116424 0.65140564 1)
                                    :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
    :missile-blast (energy-bomb :duration (q 800 ms) :colour #(1 0.37123768 0.078187422)
                               :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
    :attack-beam (beam-presentation :radius 60 :brightness 1)
    :repair-beam (beam-presentation :radius 120 :brightness 1)
    :power-beam (beam-presentation :radius (q 10 m) :brightness 1)
    :turret-supply-beam (beam-presentation :radius (q 10 cm) :brightness 0.15)
    :capital-ships (capital-ships-presentation
      :n-small-explosions 18
      :time-between-explosions (/ (q 500 ms) 17)
      :large-explosion-delay (q 150 ms)
      :small-death-bomb (energy-bomb :radius (q 16 m) :duration (q 450 ms) :colour #(0.18116424 0.65140564 1)
                                     :inner-size-multiplier 2 :inner-expansion-speed 1
                                     :intensity 20 :outer-wave-multiplier 2 :glare-strength 0.12)
      :main-death-bomb (energy-bomb :radius (q 240 m) :duration (q 10 s) :colour #(0.18116424 0.65140564 1)
                                    :inner-size-multiplier 2 :inner-expansion-speed 1
                                    :intensity 20 :outer-wave-multiplier 2 :glare-strength 1)
      :proxy-arrow-size 5)
    :asteroid-spin-degrees-per-second (q 12 deg/s)
    :entity-overlay (entity-overlay
      :background-colour (colour "#272727D9")
      :fill-colour (colour "#59ED7C")
      :maximum-range (q 10 km)
      :bar-size-pixels #(64 8)
      :screen-offset-pixels #(0 -24)
      :minimum-bar-scale 0.5
      :maximum-bar-scale 2
      :inset-pixels 1
      :maximum-inset-height-ratio 0.4
      :soft-target (soft-target
        :neutral-colour (colour "#B7B2A4")
        :in-range-colour (colour "#D6A73B")
        :acquisition-radius-pixels 72
        :retention-radius-pixels 96
        :centre-tie-radius-pixels 4
        :switch-improvement-ratio 0.75
        :range-transition-start-multiplier 4
        :minimum-radius-pixels 28
        :maximum-radius-pixels 96
        :bounds-padding-pixels 10
        :bracket-start-radius-multiplier 2.5
        :opacity 0.7
        :pulse-opacity-boost 0.08
        :pulse-duration (q 150 ms)
        :fade-out-duration (q 150 ms)))))

(define default-starfield
  (starfield
    :generation (generation
      :star-count 10000
      :random-seed 1337)
    :star (star
      :scale 1
      :size-multiplier 1
      :global-brightness 8
      :colour-variation-strength 0.35
      :parallax-strength 0.01)
    :galactic-band (galactic-band
      :strength 0.65
      :width-degrees 15)
    :stellar-cluster (stellar-cluster
      :strength 0.12
      :width-degrees 4)
    :dust-lane (dust-lane
      :strength 0.9
      :width-degrees 5
      :irregularity 0.7)
    :bright-star (bright-star
      :fraction 0.01
      :size-multiplier 1.75
      :brightness-multiplier 2
      :shape-strength 0.25)
    :twinkle (twinkle
      :strength 0.1
      :speed 0.35)
    :galactic-haze (galactic-haze
      :strength 0.15
      :width-degrees 18)
    :galactic-core (galactic-core
      :strength 0.65
      :width-degrees 32)
    :nebular-knot (nebular-knot
      :strength 0.18
      :size-degrees 9)))
