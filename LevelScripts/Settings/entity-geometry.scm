(export entity-geometry)
(define entity-geometry (entity-geometry
  :player-ship (mesh-bounds
    :centre (float-vector
      -96.9977035522461
      -5.340576171875e-05
      -5.7220458984375e-06)
    :half-extents (float-vector
      173.01498413085938
      185.37841796875
      55.37841033935547))
  :capital-ship (mesh-bounds
    :centre (float-vector
      4786.3125
      0.000244140625
      -1687.3070068359375)
    :half-extents (float-vector
      8918.416015625
      5000.00048828125
      5077.6611328125))
  :fighter (mesh-bounds
    :centre (float-vector
      0.0
      0.0
      0.0)
    :half-extents (float-vector
      1720.65966796875
      1021.2993774414062
      438.31573486328125))
  :turret (mesh-bounds
    :centre (float-vector
      0.0
      0.0
      567.5825805664062)
    :half-extents (float-vector
      335.64892578125
      335.64892578125
      684.3348388671875))
  :repair-craft (mesh-bounds
    :centre #(6987.6875 -161.57012939453125 2564.281494140625)
    :half-extents #(156.35122680664062 51.987674713134766 50.661643981933594))
  :mine (mesh-bounds
    :centre #(0.0 0.0 0.0)
    :half-extents #(263.3394470214844 228.07208251953125 263.3394470214844))
  :resource-deposit (mesh-bounds
    :centre #(2.63037109375 -27.7822265625 750.0)
    :half-extents #(7880.9873046875 7522.51171875 4112.79541015625))
  :asteroid (mesh-bounds
    :centre #(0.0 0.0 0.0)
    :half-extents #(14265.96875 15000.099609375 15000.099609375))
  :generator (mesh-bounds
    :centre #(0.0 0.0 10000.0)
    :half-extents #(5000.10009765625 5000.04150390625 10000.041015625))
  :relay (mesh-bounds
    :centre #(0.0 0.0 5000.0)
    :half-extents #(866.1254272460938 1000.0999755859375 5000.10009765625))
  :points-factory (mesh-bounds
    :centre #(0.0 0.0 2500.0)
    :half-extents #(5000.10107421875 5000.04052734375 2500.04150390625))
  :resource-building (mesh-bounds
    :centre #(-1147.12890625 0.0 9250.111328125)
    :half-extents #(12147.228515625 9526.380859375 10116.236328125))
  :resource-producer (mesh-bounds
    :centre #(-1147.12890625 0.0 9250.111328125)
    :half-extents #(12147.228515625 9526.380859375 10116.236328125))
  :transport (mesh-bounds
    :centre #(-435.09423828125 -12.481414794921875 27.946701049804688)
    :half-extents #(1178.77685546875 506.4679260253906 486.5535888671875))
  :missile-platform (mesh-bounds
    :centre #(0.0 0.0 5000.0)
    :half-extents #(1000.1001586914062 1000.041259765625 5000.04150390625))
  :missile (mesh-bounds
    :centre #(0.0 0.0 0.0)
    :half-extents #(50.0 50.0 50.0))
  :missile-platform-fire-socket (attachment-transform
    :location #(0.0 0.0 15376.693725585938)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :missile-platform-power-socket (attachment-transform
    :location #(0.0 0.0 12161.194610595703)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :turret-power-socket (attachment-transform
    :location #(0.0 -0.0 1966.5281295776367)
    :rotation #(3.075042275982495e-15 -3.7748949774459267e-08 8.146033980693786e-08 0.9999999999999958)
    :scale #(0.9999999776482588 0.9999999776482588 0.9999999776482583))
  :generator-power-in-socket (attachment-transform
    :location #(0.0 0.0 35304.449462890625)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :generator-power-out-socket (attachment-transform
    :location #(0.0 0.0 41397.900390625)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :relay-power-in-socket (attachment-transform
    :location #(0.0 0.0 5000.0)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :relay-power-out-socket (attachment-transform
    :location #(0.0 0.0 12000.0)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :points-factory-power-socket (attachment-transform
    :location #(0.0 0.0 12161.19384765625)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :resource-building-power-socket (attachment-transform
    :location #(0.0 0.0 21245.481872558594)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :resource-building-dock-socket (attachment-transform
    :location #(-19657.601928710683 -0.0032026298658046127 14000.137329101562)
    :rotation #(3.0750422794220998e-15 -3.7748949743843234e-08 8.146033980693785e-08 0.9999999999999958)
    :scale #(0.9999999776482583 0.9999999776482587 0.9999999776482585))
  :fighter-launch-points (list)
  :fighter-fire-point-distance 1807.2945556640625
  :player-body (attachment-transform
    :location (float-vector
      0.0
      0.0
      0.0)
    :rotation (float-vector
      0.0
      0.0
      0.0
      1.0)
    :scale (float-vector
      1.0
      1.0
      1.0))
  :player-left-socket (attachment-transform
    :location (float-vector
      200.0
      -129.9999999999983
      0.0)
    :rotation (float-vector
      3.0750422794220998e-15
      -3.7748949743843234e-08
      8.146033980693785e-08
      0.9999999999999958)
    :scale (float-vector
      0.9999999776482583
      0.9999999776482587
      0.9999999776482585))
  :player-middle-socket (attachment-transform
    :location (float-vector
      200.0
      0.0
      0.0)
    :rotation (float-vector
      3.0750422794220998e-15
      -3.7748949743843234e-08
      8.146033980693785e-08
      0.9999999999999958)
    :scale (float-vector
      0.9999999776482583
      0.9999999776482587
      0.9999999776482585))
  :player-right-socket (attachment-transform
    :location (float-vector
      200.0
      139.99999999999815
      0.0)
    :rotation (float-vector
      3.0750422794220998e-15
      -3.7748949743843234e-08
      8.146033980693785e-08
      0.9999999999999958)
    :scale (float-vector
      0.9999999776482583
      0.9999999776482587
      0.9999999776482585))))
