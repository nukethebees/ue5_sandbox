(export ordnance-settings)

(import "Libraries/units.scm" q m km s m/s deg deg/s)

(define ordnance-settings
  (ordnance
    :player-missile-speed (q 300 m/s)
    :player-missile-lifetime (q 2 s)
    :player-missile-radius (q 150 m)
    :player-missile-damage 300
    :mine-radius (q 80 m)
    :mine-damage 150
    :missile-health 5
    :missile-speed (q 500 m/s)
    :missile-lifetime (q 8 s)
    :missile-damage 300
    :missile-radius (q 100 m)
    :platform-cooldown (q 30 s)
    :platform-start-stagger (q 5 s)
    :platform-turn-degrees-per-second (q 60 deg/s)
    :platform-aim-tolerance-degrees (q 5 deg)
    :platform-range (q 2 km)))
