(export presentation-settings)

(define colour (module-ref (import-module "Libraries/common.scm") 'colour))

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define cm (module-ref units 'cm))
(define m (module-ref units 'm))
(define km (module-ref units 'km))
(define ms (module-ref units 'ms))
(define s (module-ref units 's))
(define m/s (module-ref units 'm/s))
(define deg/s (module-ref units 'deg/s))

(define presentation-settings
  (settings
    :hud (hud
      :player-status-update-period (q 250 ms)
      :entity-count-update-period (q 250 ms))

    :presentation (presentation
      :team-colours (team-colours
        :white (colour "#FFFFFF")
        :red (colour "#FF0000")
        :green (colour "#00FF00")
        :blue (colour "#0000FF")
        :magenta (colour "#FF00FF")
        :yellow (colour "#A855F7"))
      :sparks (spark-renderer
        :capacity 100000
        :maximum-draw-distance (q 2 km)
        :acceleration '(0 0 -980)
        :minimum-thickness-pixels 2
        :maximum-thickness-pixels 24
        :maximum-length-pixels 128)
      :debug (presentation-debug
        :fighter-debug-targets #f
        :fighter-debug-locations #f
        :turret-debug-targets #f
        :turret-debug-entities #f
        :show-deposit-collection-zones #t)
      :collision-grid (collision-grid-style
        :line-colour (colour "#00FFFF")
        :line-thickness 1
        :max-divisions-per-axis 32)
      :range-preview (range-preview-style :alpha 0.12)
      :player-ship (player-ship-presentation
        :boost-effect-colour-intensity 75
        :engine-colour (colour "#0000FF")
        :space-dust (space-dust
          :enabled #t
          :particle-count 96
          :random-seed 1337
          :volume-dimensions (list (q 160 m) (q 120 m) (q 80 m))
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
        :death-bomb (energy-bomb :radius (q 25 m) :duration (q 1.2 s) :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :fighters (fighters-presentation
        :death-bomb (energy-bomb :radius (q 24 m) :duration (q 800 ms) :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :repair-craft (repair-craft-presentation
        :death-bomb (energy-bomb :radius (q 16 m) :duration (q 1 s) :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :mine-blast (energy-bomb :duration (q 600 ms) :colour (colour "#FF843D")
                               :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
      :player-missile-blast (energy-bomb :duration (q 1.2 s) :colour (colour "#76D3FF")
                                      :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
      :missile-blast (energy-bomb :duration (q 800 ms) :colour (colour "#FFA44F")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
      :asteroid-spin-degrees-per-second (q 12 deg/s)
      :attack-beam (beam-presentation :radius 60 :brightness 1)
      :repair-beam (beam-presentation :radius 120 :brightness 1)
      :power-beam (beam-presentation :radius (q 10 m) :brightness 1)
      :turret-supply-beam (beam-presentation :radius (q 10 cm) :brightness 0.15)
      :laser-projectiles (laser-projectiles-presentation
        :min-cull-distance 0
        :max-cull-distance (q 500 m)
        :bolt-scale 1
        :bolt-brightness 1
        :impact-sparks (spark-burst
          :count 128
          :speed (list (q 30 m/s) (q 100 m/s))
          :lifetime (list (q 80 ms) (q 250 ms))
          :size '(4 12)
          :intensity 20
          :spread-angle-degrees 90
          :streak-time (q 25 ms)))
      :capital-ships (capital-ships-presentation
        :n-small-explosions 18
        :time-between-explosions (/ (q 500 ms) 17)
        :large-explosion-delay (q 150 ms)
        :small-death-bomb (energy-bomb :radius (q 16 m) :duration (q 450 ms) :colour (colour "#76D3FF")
                                       :inner-size-multiplier 2 :inner-expansion-speed 1
                                       :intensity 20 :outer-wave-multiplier 2 :glare-strength 0.12)
        :main-death-bomb (energy-bomb :radius (q 240 m) :duration (q 10 s) :colour (colour "#76D3FF")
                                      :inner-size-multiplier 2 :inner-expansion-speed 1
                                      :intensity 20 :outer-wave-multiplier 2 :glare-strength 1)
        :proxy-arrow-size 5)
      :turrets (turrets-presentation
        :death-effect-offset (list 0 0 (q 5 m))
        :debug-status-text-offset (list 0 0 (q 5 m))
        :death-bomb (energy-bomb :radius (q 20 m) :duration (q 1 s) :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :entity-overlay (entity-overlay
        :background-colour (colour "#171914EB")
        :fill-colour (colour "#7E9E62FF")
        :maximum-range (q 10 km)
        :bar-size-pixels '(64 8)
        :screen-offset-pixels '(0 -24)
        :minimum-bar-scale 0.5
        :maximum-bar-scale 2
        :inset-pixels 1
        :maximum-inset-height-ratio 0.4
        :soft-target (soft-target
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
          :fade-out-duration (q 150 ms)))
      :radar (radar
        :combat-range (q 1 km)
        :tactical-range (q 4 km)
        :maximum-range (q 20 km)
        :combat-display-radius 0.45
        :grid-opacity 0.55
        :core-cell-radius 0.18
        :combat-cell-radius 0.075
        :tactical-cell-radius 0.045
        :strategic-cell-radius 0.025
        :glyph-size-scale 1))

    :starfield (starfield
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
        :size-degrees 9))))
