(export ordnance-settings)

(define ordnance-settings
  (settings :ordnance (ordnance
    :bomb-speed 30000
    :bomb-fuse 2
    :bomb-radius 15000
    :bomb-damage 300
    :mine-radius 8000
    :mine-damage 150
    :missile-health 5
    :missile-speed 50000
    :missile-lifetime 8
    :missile-damage 300
    :missile-radius 10000
    :platform-cooldown 30
    :platform-start-stagger 5
    :platform-turn-degrees-per-second 60
    :platform-aim-tolerance-degrees 5
    :platform-range 200000)))
