(export entity-geometry)
(define entity-geometry (entity-geometry
  :player-ship (mesh-bounds
    :centre '(-96.9977035522461 -5.340576171875e-05 -5.7220458984375e-06)
    :half-extents '(173.01498413085938 185.37841796875 55.37841033935547))
  :capital-ship (mesh-bounds
    :centre '(4786.3125 0.000244140625 -1687.3070068359375)
    :half-extents '(8918.416015625 5000.00048828125 5077.6611328125))
  :fighter (mesh-bounds
    :centre '(0.0 0.0 0.0)
    :half-extents '(1720.65966796875 1021.2993774414062 438.31573486328125))
  :repair-craft (mesh-bounds
    :centre '(6987.6875 -161.57012939453125 2564.281494140625)
    :half-extents '(156.35122680664062 51.987674713134766 50.661643981933594))
  :turret (mesh-bounds
    :centre '(0.0 0.0 877.58251953125)
    :half-extents '(335.7489318847656 335.7489318847656 880.86474609375))
  :tube-spinner (mesh-bounds
    :centre '(0.0 0.0 250.0)
    :half-extents '(50.0 50.0 250.0))
  :mine (mesh-bounds
    :centre '(-0.3958282470703125 19.644203186035156 47.78485107421875)
    :half-extents '(132.768310546875 132.76895141601562 57.88019943237305))
  :resource-deposit (mesh-bounds
    :centre '(2.63037109375 -27.7822265625 750.0)
    :half-extents '(7880.9873046875 7522.51171875 4112.79541015625))
  :asteroid (mesh-bounds
    :centre '(-1.52740478515625 -19.99968147277832 -9.252437591552734)
    :half-extents '(50.270896911621094 48.844200134277344 42.9238395690918))
  :generator (mesh-bounds
    :centre '(0.0 0.0 10000.0)
    :half-extents '(5000.10009765625 5000.04150390625 10000.041015625))
  :relay (mesh-bounds
    :centre '(0.0 1.1368683772161603e-13 5000.0)
    :half-extents '(1000.0999755859375 1000.0414428710938 5000.04150390625))
  :points-factory (mesh-bounds
    :centre '(0.0 0.0 2500.0)
    :half-extents '(5000.10009765625 5000.04150390625 2500.04150390625))
  :resource-building (mesh-bounds
    :centre '(-1147.12890625 0.0 9250.111328125)
    :half-extents '(12147.228515625 9526.380859375 10116.236328125))
  :resource-producer (mesh-bounds
    :centre '(-1147.12890625 0.0 9250.111328125)
    :half-extents '(12147.228515625 9526.380859375 10116.236328125))
  :transport (mesh-bounds
    :centre '(6.103515625e-05 -184.51312255859375 53.54083251953125)
    :half-extents '(500.10015869140625 1190.6881103515625 486.6535949707031))
  :missile-platform (mesh-bounds
    :centre '(0.0 1.1368683772161603e-13 5000.0)
    :half-extents '(1000.0999755859375 1000.0414428710938 5000.04150390625))
  :missile (mesh-bounds
    :centre '(0.0 0.0 0.0)
    :half-extents '(50.0 50.0 50.0))
  :missile-platform-fire-socket (attachment-transform
    :location '(0.0 0.0 15376.693725585938)
    :rotation '(4.3297802811774677e-17 0.7071067811865476 0.7071067811865475 4.329780281177467e-17)
    :scale '(-1.0 1.0 1.0))
  :missile-platform-power-socket (attachment-transform
    :location '(0.0 0.0 12161.194610595703)
    :rotation '(4.3297802811774677e-17 0.7071067811865476 0.7071067811865475 4.329780281177467e-17)
    :scale '(-1.0 1.0 1.0))
  :turret-power-socket (attachment-transform
    :location '(0.0 -0.0 1966.5281295776367)
    :rotation '(3.075042275982495e-15 -3.7748949774459267e-08 8.146033980693786e-08 0.9999999999999958)
    :scale '(0.9999999776482588 0.9999999776482588 0.9999999776482583))
  :generator-power-in-socket (attachment-transform
    :location '(5000.0 0.0 10000.0)
    :rotation '(0.0 -0.0 0.0 1.0)
    :scale '(1.0 1.0 1.0))
  :generator-power-out-socket (attachment-transform
    :location '(0.0 0.0 24322.389221191406)
    :rotation '(4.3297802811774677e-17 0.7071067811865476 0.7071067811865474 4.329780281177466e-17)
    :scale '(-5.0 5.0 2.0))
  :relay-power-in-socket (attachment-transform
    :location '(1000.0 0.0 5000.0)
    :rotation '(0.0 -0.0 0.0 1.0)
    :scale '(1.0 1.0 1.0))
  :relay-power-out-socket (attachment-transform
    :location '(0.0 0.0 12161.194610595703)
    :rotation '(4.3297802811774677e-17 0.7071067811865476 0.7071067811865475 4.329780281177467e-17)
    :scale '(-1.0 1.0 1.0))
  :points-factory-power-socket (attachment-transform
    :location '(0.0 0.0 6080.597305297852)
    :rotation '(4.329780281177469e-17 0.7071067811865478 0.7071067811865471 4.3297802811774646e-17)
    :scale '(-5.0 5.0 0.5))
  :resource-building-power-socket (attachment-transform
    :location '(0.0 -24658.737182617188 12161.194610595703)
    :rotation '(4.329780281177472e-17 0.7071067811865483 0.7071067811865466 4.3297802811774615e-17)
    :scale '(-0.5 25.0 1.0))
  :resource-building-dock-socket (attachment-transform
    :location '(0.0 -32627.246379852295 4459.151077270508)
    :rotation '(4.3297802811774677e-17 0.7071067811865476 0.7071067811865475 4.329780281177467e-17)
    :scale '(-1.0 0.9999999776482582 1.0))
  :fighter-launch-slots (list
    (attachment-transform
      :location '(-300.0 7000.0 -2900.0)
      :rotation '(0.0 -0.0 0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(3300.0 7000.0 -2900.0)
      :rotation '(0.0 -0.0 0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(6900.0 7000.0 -2900.0)
      :rotation '(0.0 -0.0 0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(-300.0 7000.0 700.0)
      :rotation '(0.0 -0.0 0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(3300.0 7000.0 700.0)
      :rotation '(0.0 -0.0 0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(6900.0 7000.0 700.0)
      :rotation '(0.0 -0.0 0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0)))
  :fighter-fire-point-distance 1807.2945556640625
  :turret-fire-point '(0.0 -0.0 1968.8907470703125)
  :spinner-fire-points (list
    (attachment-transform
      :location '(100.0 0.0 0.0)
      :rotation '(0.0 0.0 0.0 1.0)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(50.0 70.0 150.0)
      :rotation '(0.0 -0.0 0.45758158085794043 0.8891676427196099)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(-50.0 80.0 240.0)
      :rotation '(0.0 -0.0 0.8746424812468178 0.4847685323929451)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(-100.0 0.0 330.0)
      :rotation '(0.0 -0.0 0.9999999999999999 6.123233995736766e-17)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(-70.0 -80.0 420.0)
      :rotation '(-0.0 0.0 -0.9106329139308873 0.41321628243057046)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(0.0 -80.0 480.0)
      :rotation '(-0.0 0.0 -0.7071067811865476 0.7071067811865477)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(80.0 -80.0 420.0)
      :rotation '(-0.0 0.0 -0.3826834323650898 0.9238795325112866)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(100.0 -50.0 340.0)
      :rotation '(-0.0 0.0 -0.2297529205473611 0.9732489894677303)
      :scale '(1.0 1.0 1.0))
    (attachment-transform
      :location '(110.0 40.0 290.0)
      :rotation '(0.0 -0.0 0.17350299206578973 0.9848333421164306)
      :scale '(1.0 1.0 1.0)))
  :player-body (attachment-transform
    :location '(0.0 0.0 0.0)
    :rotation '(0.0 0.0 0.0 1.0)
    :scale '(1.0 1.0 1.0))
  :player-left-socket (attachment-transform
    :location '(200.0 -129.9999999999983 0.0)
    :rotation '(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale '(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :player-middle-socket (attachment-transform
    :location '(200.0 0.0 0.0)
    :rotation '(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale '(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :player-right-socket (attachment-transform
    :location '(200.0 139.99999999999815 0.0)
    :rotation '(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale '(0.9999999776482583 0.9999999776482587 0.9999999776482585))))
