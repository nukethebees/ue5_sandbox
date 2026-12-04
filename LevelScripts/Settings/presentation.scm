(export presentation-settings)

(define presentation-settings
  (settings
    :hud (hud
      :player-status-update-period 0.25
      :entity-count-update-period 0.25)

    :presentation (presentation
      :player-ship (player-ship-presentation
        :boost-effect-colour-intensity 75
        :death-bomb (energy-bomb :radius 2500 :duration 1.2 :colour '(0.18 0.65 1)
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :fighters (fighters-presentation
        :death-bomb (energy-bomb :radius 2400 :duration 0.8 :colour '(0.18 0.65 1)
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :repair-craft (repair-craft-presentation
        :death-bomb (energy-bomb :radius 1600 :duration 1 :colour '(0.18 0.65 1)
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :laser-projectiles (laser-projectiles-presentation
        :min-cull-distance 0
        :max-cull-distance 50000
        :bolt-scale 1
        :bolt-brightness 1
        :turret-beam-radius 15
        :turret-beam-brightness 1
        :repair-beam-radius 30
        :repair-beam-brightness 1
        :team-colours (laser-team-colours
          :white '(1 1 1)
          :red '(1 0 0)
          :green '(0 1 0)
          :blue '(0 0 1)
          :orange '(0.4375 0.225416005 0)
          :yellow '(1 1 0)))
      :capital-ships (capital-ships-presentation
        :n-small-explosions 18
        :time-between-explosions (/ 0.5 17)
        :large-explosion-delay 0.15
        :small-death-bomb (energy-bomb :radius 1600 :duration 0.45 :colour '(0.18 0.65 1)
                                       :inner-size-multiplier 2 :inner-expansion-speed 1
                                       :intensity 20 :outer-wave-multiplier 2 :glare-strength 0.12)
        :main-death-bomb (energy-bomb :radius 24000 :duration 10 :colour '(0.18 0.65 1)
                                      :inner-size-multiplier 2 :inner-expansion-speed 1
                                      :intensity 20 :outer-wave-multiplier 2 :glare-strength 1)
        :proxy-arrow-size 5)
      :turrets (turrets-presentation
        :death-bomb (energy-bomb :radius 2000 :duration 1 :colour '(0.18 0.65 1)
                                 :intensity 20 :outer-wave-multiplier 1 :glare-strength 0.2))
      :entity-overlay (entity-overlay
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
