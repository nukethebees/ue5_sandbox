(export influence-settings)

(define influence-settings
  (settings :influence-grid (influence-grid
    :level-size '(2000000 2000000 600000)
    :cell-size '(50000 50000 25000)
    :capital-minimum-spacing 50000
    :capital-maximum-spacing 100000
    :capital-speed 5000
    :fighter-protection-ratio 0.5)))
