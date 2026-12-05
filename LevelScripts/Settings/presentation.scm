(export presentation-settings)

(define colour (module-ref (import-module "Libraries/common.scm") 'colour))

(define presentation-settings
  (settings
    :hud (hud
      :player-status-update-period 0.25
      :entity-count-update-period 0.25)

    :presentation (presentation
      :team-colours (team-colours
        :white (colour "#FFFFFF")
        :red (colour "#FF0000")
        :green (colour "#00FF00")
        :blue (colour "#0000FF")
        :orange (colour "#B18300")
        :yellow (colour "#A855F7"))
      :sparks (spark-renderer
        :capacity 100000
        :maximum-draw-distance 200000
        :acceleration '(0 0 -980)
        :minimum-thickness-pixels 2
        :maximum-thickness-pixels 24
        :maximum-length-pixels 128)
      :debug (presentation-debug
        :fighter-debug-targets #f
        :fighter-debug-locations #f
        :turret-debug-targets #f
        :turret-debug-entities #f)
      :collision-grid (collision-grid-style
        :line-colour (colour "#00FFFF")
        :line-thickness 1
        :max-divisions-per-axis 32)
      :player-ship (player-ship-presentation
        :boost-effect-colour-intensity 75
        :engine-colour (colour "#0000FF")
        :space-dust (space-dust
          :enabled #t
          :particle-count 96
          :random-seed 1337
          :volume-dimensions '(16000 12000 8000)
          :particle-size 8
          :brightness 0.35
          :colour (colour "#EAF3FF")
          :minimum-visible-speed 100
          :full-visible-speed 2000
          :streak-seconds 0.0125
          :minimum-motion-pixels 0.75
          :full-motion-pixels 4
          :maximum-streak-pixels 24
          :volume-edge-fade-fraction 0.15)
        :death-bomb (energy-bomb :radius 2500 :duration 1.2 :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :fighters (fighters-presentation
        :death-bomb (energy-bomb :radius 2400 :duration 0.8 :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :repair-craft (repair-craft-presentation
        :death-bomb (energy-bomb :radius 1600 :duration 1 :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :mine-blast (energy-bomb :duration 0.6 :colour (colour "#FF843D")
                               :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
      :player-bomb-blast (energy-bomb :duration 1.2 :colour (colour "#76D3FF")
                                      :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
      :missile-blast (energy-bomb :duration 0.8 :colour (colour "#FFA44F")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2)
      :asteroid-spin-degrees-per-second 12
      :attack-beam (beam-presentation :radius 15 :brightness 1)
      :repair-beam (beam-presentation :radius 30 :brightness 1)
      :power-beam (beam-presentation :radius 1000 :brightness 1)
      :turret-supply-beam (beam-presentation :radius 10 :brightness 0.15)
      :laser-projectiles (laser-projectiles-presentation
        :min-cull-distance 0
        :max-cull-distance 50000
        :bolt-scale 1
        :bolt-brightness 1
        :impact-sparks (spark-burst
          :count 16
          :speed '(3000 10000)
          :lifetime '(0.08 0.25)
          :size '(4 12)
          :intensity 20
          :spread-angle-degrees 90
          :streak-time 0.025))
      :capital-ships (capital-ships-presentation
        :n-small-explosions 18
        :time-between-explosions (/ 0.5 17)
        :large-explosion-delay 0.15
        :small-death-bomb (energy-bomb :radius 1600 :duration 0.45 :colour (colour "#76D3FF")
                                       :inner-size-multiplier 2 :inner-expansion-speed 1
                                       :intensity 20 :outer-wave-multiplier 2 :glare-strength 0.12)
        :main-death-bomb (energy-bomb :radius 24000 :duration 10 :colour (colour "#76D3FF")
                                      :inner-size-multiplier 2 :inner-expansion-speed 1
                                      :intensity 20 :outer-wave-multiplier 2 :glare-strength 1)
        :proxy-arrow-size 5)
      :turrets (turrets-presentation
        :death-effect-offset '(0 0 500)
        :debug-status-text-offset '(0 0 500)
        :show-collision #f
        :death-bomb (energy-bomb :radius 2000 :duration 1 :colour (colour "#76D3FF")
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :entity-overlay (entity-overlay
        :background-colour (colour "#171914EB")
        :fill-colour (colour "#7E9E62FF")
        :maximum-range 1000000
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
          :pulse-duration 0.15
          :fade-out-duration 0.15))
      :radar (radar
        :combat-range 100000
        :tactical-range 400000
        :maximum-range 2000000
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
